#include "WinHost.h"
#include "WinShaderTranslate.hpp"
#include "NativeGraphics.h"
#include "EngineHost.h"
#include <d3d11.h>
#include <dxgi1_2.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <atomic>
#include <mutex>
#include <vector>
#include <string>
#include <unordered_map>
#include <cstdio>
#include <cstring>
#include <algorithm>

using Microsoft::WRL::ComPtr;

extern "C" uint32_t PGGraphicsNotify(uint64_t);
extern "C" uint32_t PGGraphicsWait(uint64_t address, uint32_t expected, int64_t timeoutNs);

namespace {

static const uint32_t RING_DATA = 64;
enum Op : uint32_t {
    NOP = 0, WRAP = 1, INIT = 2, CREATE_TEXTURE = 3, DESTROY_OBJECT = 4, CLEAR_RT = 5, CLEAR_DS = 6, PRESENT = 7, FENCE = 8,
    SCREENSHOT = 9, LOG = 10, CREATE_BUFFER = 11, UPLOAD_BUFFER = 12, UPLOAD_TEXTURE = 13, CREATE_SHADER = 14, CREATE_LAYOUT = 15,
    CREATE_STATE = 16, CREATE_SRV = 17, SET_SHADER = 18, SET_INPUT_LAYOUT = 19, SET_TOPOLOGY = 20, SET_VERTEX_BUFFERS = 21,
    SET_INDEX_BUFFER = 22, SET_CBUFFERS = 23, SET_SRVS = 24, SET_SAMPLERS = 25, SET_RENDER_TARGETS = 26, SET_BLEND = 27,
    SET_DEPTH_STENCIL = 28, SET_RASTER = 29, SET_VIEWPORTS = 30, SET_SCISSORS = 31, DRAW = 32, CLEAR_STATE = 33,
    COPY_REGION = 34, COPY_RESOURCE = 35, RESOLVE = 36, CREATE_UAV = 37, SET_UAVS = 38, DISPATCH = 39, CLEAR_UAV = 40,
    GENERATE_MIPS = 41, READBACK = 42, COPY_COUNTER = 43, CREATE_QUERY = 44, BEGIN_QUERY = 45, END_QUERY = 46,
    UPLOAD_BUFFER_NO_OVERWRITE = 47,
};
static const uint32_t BIND_VB = 1, BIND_IB = 2, BIND_CB = 4, BIND_SRV = 8, BIND_RT = 0x20, BIND_DS = 0x40, BIND_UAV = 0x80;

enum ObjKind { OTexture, OBuffer, OShader, OLayout, OState, OSrv, OUav, OQuery };
struct Obj { ObjKind kind; uint32_t id; explicit Obj(ObjKind k, uint32_t i) : kind(k), id(i) {} virtual ~Obj() = default; };

struct TextureObj : Obj {
    TextureObj(uint32_t i) : Obj(OTexture, i) {}
    ComPtr<ID3D11Resource> res;
    ComPtr<ID3D11Texture2D> tex2d;
    DXGI_FORMAT fmt = DXGI_FORMAT_UNKNOWN;
    uint32_t dim = 2, w = 1, h = 1, d = 1, mips = 1, arraySize = 1, samples = 1, bind = 0;
    std::unordered_map<uint64_t, ComPtr<ID3D11RenderTargetView>> rtvs;
    std::unordered_map<uint64_t, ComPtr<ID3D11DepthStencilView>> dsvs;
};

struct BufferObj : Obj {
    BufferObj(uint32_t i) : Obj(OBuffer, i) {}
    ComPtr<ID3D11Buffer> buf;
    uint32_t size = 0, bind = 0, misc = 0, stride = 0;
    std::vector<uint8_t> cbShadow;
    bool cbDirty = false;
};

struct ShaderObj : Obj {
    ShaderObj(uint32_t i) : Obj(OShader, i) {}
    uint32_t stage = 0;
    std::string hash;
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> ps;
    ComPtr<ID3D11ComputeShader> cs;
    std::vector<uint8_t> vsBytecode;
};

struct LayoutEl { uint32_t sem, idx, fmt, slot, offset, cls, rate; };
struct LayoutObj : Obj {
    LayoutObj(uint32_t i) : Obj(OLayout, i) {}
    std::vector<LayoutEl> els;
    std::unordered_map<uint32_t, ComPtr<ID3D11InputLayout>> cache;
};

struct StateObj : Obj {
    StateObj(uint32_t i) : Obj(OState, i) {}
    uint32_t skind = 0;
    ComPtr<ID3D11BlendState> blend;
    ComPtr<ID3D11DepthStencilState> dss;
    ComPtr<ID3D11RasterizerState> rs;
    ComPtr<ID3D11SamplerState> smp;
};

struct ViewObj : Obj {
    ViewObj(ObjKind k, uint32_t i) : Obj(k, i) {}
    ComPtr<ID3D11ShaderResourceView> srv;
    ComPtr<ID3D11UnorderedAccessView> uav;
    uint32_t resId = 0;
};

struct QueryObj : Obj {
    QueryObj(uint32_t i) : Obj(OQuery, i) {}
    ComPtr<ID3D11Query> query;
    uint32_t type = 0;
    uint64_t addr = 0;
};

struct ShaderPackEntry {
    int pack = 0;
    uint32_t offset = 0, wgslBytes = 0, constsBytes = 0;
};

struct D3D11State {
    HWND hwnd = nullptr;
    int width = 1280, height = 720;
    ComPtr<ID3D11Device> dev;
    ComPtr<ID3D11DeviceContext> ctx;
    ComPtr<IDXGISwapChain1> swap;
    ComPtr<ID3D11RenderTargetView> backRtv;

    // Helper fullscreen blit
    ComPtr<ID3D11VertexShader> blitVS;
    ComPtr<ID3D11PixelShader> blitPS;
    ComPtr<ID3D11SamplerState> blitSmp;
    ComPtr<ID3D11RasterizerState> blitRS;
    ComPtr<ID3D11DepthStencilState> blitDSS;

    // Ring memory
    uint8_t *mem = nullptr;
    uint64_t memSize = 0, ringOff = 0;
    uint32_t ringSize = 0;
    std::atomic<bool> engineRunning{false};

    // Object table
    std::unordered_map<uint32_t, std::unique_ptr<Obj>> objs;

    // Pipeline state
    uint32_t shader[3]{};
    uint32_t layout = 0;
    uint32_t topo = 4;
    struct { uint32_t buf, stride, offset; } vb[16]{};
    struct { uint32_t buf, fmt, offset; } ib{};
    struct { uint32_t buf, first, count; } cb[3][16]{};
    uint32_t srv[3][128]{};
    uint32_t smp[3][16]{};
    uint32_t uav[3][8]{};
    struct { uint32_t tex, fmt, mip, slice; } rt[8]{};
    struct { uint32_t tex, fmt, mip, slice, flags; } ds{};
    uint32_t blendId = 0, blendMask = 0xffffffff, dssId = 0, dssRef = 0, rsId = 0;
    float blendFactor[4]{1, 1, 1, 1};

    // Shaders index
    std::string shadersDir;
    std::unordered_map<std::string, ShaderPackEntry> shaderIndex;
    std::unordered_map<int, std::string> packFiles;

    // Stats & overlay
    std::atomic<double> fps{0.0};
    std::atomic<uint64_t> frames{0};
    std::atomic<int> presentInterval{0};
    void (*overlayCb)() = nullptr;
    std::mutex presentLock;
};

static D3D11State G;

static const char *kSemanticNames[] = {
    "POSITION", "NORMAL", "TANGENT", "BINORMAL", "COLOR", "TEXCOORD",
    "BLENDINDICES", "BLENDWEIGHT", "SV_Position", "PSIZE"
};

static const char *SemanticFromId(uint32_t sem) {
    if (sem < sizeof(kSemanticNames) / sizeof(*kSemanticNames)) return kSemanticNames[sem];
    return "TEXCOORD";
}

static bool CreateBackbufferRTV() {
    G.backRtv.Reset();
    ComPtr<ID3D11Texture2D> bb;
    if (FAILED(G.swap->GetBuffer(0, IID_PPV_ARGS(&bb)))) return false;
    return SUCCEEDED(G.dev->CreateRenderTargetView(bb.Get(), nullptr, &G.backRtv));
}

static void LoadShaderIndex() {
    std::string dir = G.shadersDir;
    if (dir.empty()) return;
    FILE *f = fopen((dir + "\\index.json").c_str(), "rb");
    if (!f) return;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= 0 || sz > 32 * 1024 * 1024) { fclose(f); return; }
    std::string text((size_t)sz, '\0');
    fread(text.data(), 1, (size_t)sz, f);
    fclose(f);

    // Parse pack filenames from "_packs"
    size_t packsPos = text.find("\"_packs\"");
    if (packsPos != std::string::npos) {
        size_t p = packsPos;
        int idx = 0;
        while ((p = text.find("\"file\"", p)) != std::string::npos) {
            size_t q1 = text.find('"', p + 6);
            size_t q2 = (q1 != std::string::npos) ? text.find('"', q1 + 1) : std::string::npos;
            if (q2 == std::string::npos) break;
            G.packFiles[idx++] = text.substr(q1 + 1, q2 - q1 - 1);
            p = q2 + 1;
        }
    }

    // Parse shader entries: "<hash>": { ... "p": [num, off, wgsl, consts] ... }
    size_t pos = 0;
    while ((pos = text.find("\"p\"", pos)) != std::string::npos) {
        size_t keyEnd = text.rfind('"', pos);
        size_t keyStart = (keyEnd != std::string::npos && keyEnd > 0) ? text.rfind('"', keyEnd - 1) : std::string::npos;
        // Walk backwards to find the enclosing "<hash>" key
        size_t brace = text.rfind('{', pos);
        if (brace != std::string::npos) {
            size_t ke = text.rfind('"', brace);
            size_t ks = (ke != std::string::npos && ke > 0) ? text.rfind('"', ke - 1) : std::string::npos;
            if (ks != std::string::npos && ke - ks - 1 == 16) {
                std::string hash = text.substr(ks + 1, 16);
                size_t arr = text.find('[', pos);
                if (arr != std::string::npos) {
                    ShaderPackEntry e{};
                    if (sscanf(text.c_str() + arr + 1, "%d , %u , %u , %u", &e.pack, &e.offset, &e.wgslBytes, &e.constsBytes) == 4) {
                        G.shaderIndex[hash] = e;
                    }
                }
            }
        }
        pos += 3;
    }
}

static bool CompileOrLoadDXBC(const std::string &hash, int stage, std::vector<uint8_t> &dxbcOut) {
    std::string cachePath = WinGetShaderCacheDir() + "\\" + hash + ".dxbc";
    if (FILE *cf = fopen(cachePath.c_str(), "rb")) {
        fseek(cf, 0, SEEK_END);
        long sz = ftell(cf);
        fseek(cf, 0, SEEK_SET);
        if (sz > 0) {
            dxbcOut.resize((size_t)sz);
            fread(dxbcOut.data(), 1, (size_t)sz, cf);
            fclose(cf);
            return true;
        }
        fclose(cf);
    }

    auto it = G.shaderIndex.find(hash);
    if (it == G.shaderIndex.end()) return false;
    auto pit = G.packFiles.find(it->second.pack);
    if (pit == G.packFiles.end()) return false;

    std::string packPath = G.shadersDir + "\\" + pit->second;
    FILE *pf = fopen(packPath.c_str(), "rb");
    if (!pf) return false;
    fseek(pf, (long)it->second.offset, SEEK_SET);
    std::string wgsl(it->second.wgslBytes, '\0');
    fread(wgsl.data(), 1, it->second.wgslBytes, pf);
    fclose(pf);

    std::string hlsl = WinTranslateWGSLToHLSL(wgsl, stage);
    const char *target = (stage == 0) ? "vs_5_0" : (stage == 1) ? "ps_5_0" : "cs_5_0";
    ComPtr<ID3DBlob> code, errs;
    HRESULT hr = D3DCompile(hlsl.data(), hlsl.size(), hash.c_str(), nullptr, nullptr, "main", target,
                            D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &errs);
    if (FAILED(hr) || !code) return false;

    dxbcOut.assign((const uint8_t *)code->GetBufferPointer(),
                   (const uint8_t *)code->GetBufferPointer() + code->GetBufferSize());
    if (FILE *wf = fopen(cachePath.c_str(), "wb")) {
        fwrite(dxbcOut.data(), 1, dxbcOut.size(), wf);
        fclose(wf);
    }
    return true;
}

static inline void StoreWord(uint64_t addr, uint32_t val) {
    if (addr + 4 <= G.memSize) {
        auto *p = reinterpret_cast<std::atomic<uint32_t> *>(G.mem + addr);
        p->store(val, std::memory_order_release);
    }
}

static TextureObj *GetTex(uint32_t id) {
    auto it = G.objs.find(id);
    return (it != G.objs.end() && it->second->kind == OTexture) ? static_cast<TextureObj *>(it->second.get()) : nullptr;
}
static BufferObj *GetBuf(uint32_t id) {
    auto it = G.objs.find(id);
    return (it != G.objs.end() && it->second->kind == OBuffer) ? static_cast<BufferObj *>(it->second.get()) : nullptr;
}
static ViewObj *GetView(uint32_t id, ObjKind k) {
    auto it = G.objs.find(id);
    return (it != G.objs.end() && it->second->kind == k) ? static_cast<ViewObj *>(it->second.get()) : nullptr;
}

static void CreateTextureCmd(const uint32_t *p) {
    uint32_t id = p[0], dim = p[1], w = std::max(1u, p[2]), h = std::max(1u, p[3]), d = std::max(1u, p[4]), mips = std::max(1u, p[5]);
    uint32_t arraySize = std::max(1u, p[6]), dxgi = p[7], bind = p[8], samples = std::max(1u, p[9]);

    auto t = std::make_unique<TextureObj>(id);
    t->dim = dim; t->w = w; t->h = (dim == 1 ? 1 : h); t->d = d; t->mips = mips; t->arraySize = arraySize;
    t->samples = samples; t->bind = bind; t->fmt = (DXGI_FORMAT)dxgi;

    UINT d3dBind = 0;
    if (bind & BIND_SRV) d3dBind |= D3D11_BIND_SHADER_RESOURCE;
    if (bind & BIND_RT)  d3dBind |= D3D11_BIND_RENDER_TARGET;
    if (bind & BIND_DS)  d3dBind |= D3D11_BIND_DEPTH_STENCIL;
    if (bind & BIND_UAV) d3dBind |= D3D11_BIND_UNORDERED_ACCESS;
    if (!d3dBind) d3dBind = D3D11_BIND_SHADER_RESOURCE;

    if (dim == 3) {
        D3D11_TEXTURE3D_DESC desc{};
        desc.Width = w; desc.Height = h; desc.Depth = d; desc.MipLevels = mips;
        desc.Format = t->fmt; desc.Usage = D3D11_USAGE_DEFAULT; desc.BindFlags = d3dBind;
        ComPtr<ID3D11Texture3D> t3;
        if (SUCCEEDED(G.dev->CreateTexture3D(&desc, nullptr, &t3))) t->res = t3;
    } else {
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = w; desc.Height = t->h; desc.MipLevels = mips; desc.ArraySize = arraySize;
        desc.Format = t->fmt; desc.SampleDesc.Count = samples;
        desc.Usage = D3D11_USAGE_DEFAULT; desc.BindFlags = d3dBind;
        if (arraySize >= 6 && (bind & BIND_SRV)) desc.MiscFlags |= D3D11_RESOURCE_MISC_TEXTURECUBE;
        if (SUCCEEDED(G.dev->CreateTexture2D(&desc, nullptr, &t->tex2d))) t->res = t->tex2d;
    }
    G.objs[id] = std::move(t);
}

static void CreateBufferCmd(const uint32_t *p) {
    auto b = std::make_unique<BufferObj>(p[0]);
    b->size = p[1]; b->bind = p[2]; b->misc = p[3]; b->stride = p[4];
    if (b->bind & BIND_CB) b->cbShadow.assign((b->size + 15) & ~15u, 0);

    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = std::max(16u, (b->size + 15) & ~15u);
    desc.Usage = D3D11_USAGE_DEFAULT;
    if (b->bind & BIND_VB)  desc.BindFlags |= D3D11_BIND_VERTEX_BUFFER;
    if (b->bind & BIND_IB)  desc.BindFlags |= D3D11_BIND_INDEX_BUFFER;
    if (b->bind & BIND_CB)  desc.BindFlags |= D3D11_BIND_CONSTANT_BUFFER;
    if (b->bind & BIND_SRV) desc.BindFlags |= D3D11_BIND_SHADER_RESOURCE;
    if (b->bind & BIND_UAV) desc.BindFlags |= D3D11_BIND_UNORDERED_ACCESS;
    if (!desc.BindFlags) desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    desc.StructureByteStride = b->stride;
    if (b->misc & 0x40) desc.MiscFlags |= D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
    if (b->misc & 0x10) desc.MiscFlags |= D3D11_RESOURCE_MISC_DRAWINDIRECT_ARGS;
    if (b->misc & 0x20) desc.MiscFlags |= D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS;
    G.dev->CreateBuffer(&desc, nullptr, &b->buf);
    G.objs[p[0]] = std::move(b);
}

static void UploadBufferCmd(const uint32_t *p) {
    BufferObj *b = GetBuf(p[0]);
    if (!b || !b->buf) return;
    uint32_t offset = p[1], size = p[2];
    const uint8_t *data = reinterpret_cast<const uint8_t *>(p + 3);
    if (b->bind & BIND_CB) {
        if (offset < b->cbShadow.size()) {
            memcpy(b->cbShadow.data() + offset, data, std::min<size_t>(size, b->cbShadow.size() - offset));
            G.ctx->UpdateSubresource(b->buf.Get(), 0, nullptr, b->cbShadow.data(), 0, 0);
        }
        return;
    }
    D3D11_BOX box{offset, 0, 0, std::min(offset + size, b->size), 1, 1};
    if (box.right > box.left) G.ctx->UpdateSubresource(b->buf.Get(), 0, &box, data, 0, 0);
}

static void UploadTextureCmd(const uint32_t *p) {
    TextureObj *t = GetTex(p[0]);
    if (!t || !t->res) return;
    uint32_t mip = p[1], slice = p[2], x = p[3], y = p[4], z = p[5], w = p[6], h = p[7], d = std::max(1u, p[8]);
    uint32_t bpr = p[9], rpi = p[10];
    const uint8_t *data = reinterpret_cast<const uint8_t *>(p + 12);
    UINT sub = D3D11CalcSubresource(mip, slice, t->mips);
    D3D11_BOX box{x, y, z, x + w, y + h, z + d};
    G.ctx->UpdateSubresource(t->res.Get(), sub, &box, data, bpr, rpi ? rpi : bpr * h);
}

static void CreateShaderCmd(const uint32_t *p) {
    auto s = std::make_unique<ShaderObj>(p[0]);
    s->stage = p[1];
    char hash[17];
    snprintf(hash, sizeof hash, "%08x%08x", p[3], p[2]);
    s->hash = hash;
    std::vector<uint8_t> dxbc;
    if (CompileOrLoadDXBC(s->hash, (int)s->stage, dxbc)) {
        if (s->stage == 0) {
            if (SUCCEEDED(G.dev->CreateVertexShader(dxbc.data(), dxbc.size(), nullptr, &s->vs)))
                s->vsBytecode = std::move(dxbc);
        } else if (s->stage == 1) {
            G.dev->CreatePixelShader(dxbc.data(), dxbc.size(), nullptr, &s->ps);
        } else if (s->stage == 2) {
            G.dev->CreateComputeShader(dxbc.data(), dxbc.size(), nullptr, &s->cs);
        }
    }
    G.objs[p[0]] = std::move(s);
}

static void CreateLayoutCmd(const uint32_t *p) {
    auto l = std::make_unique<LayoutObj>(p[0]);
    uint32_t n = p[1];
    for (uint32_t i = 0; i < n && i < 32; i++) {
        const uint32_t *q = p + 2 + i * 7;
        l->els.push_back({q[0], q[1], q[2], q[3], q[4], q[5], q[6]});
    }
    G.objs[p[0]] = std::move(l);
}

static void CreateStateCmd(const uint32_t *p, uint32_t n) {
    auto s = std::make_unique<StateObj>(p[0]);
    s->skind = p[1];
    const uint32_t *w = p + 2;
    uint32_t wc = n > 2 ? n - 2 : 0;
    if (s->skind == 3 && wc >= 13) {
        D3D11_SAMPLER_DESC sd{};
        sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        sd.AddressU = (D3D11_TEXTURE_ADDRESS_MODE)std::clamp(w[1], 1u, 5u);
        sd.AddressV = (D3D11_TEXTURE_ADDRESS_MODE)std::clamp(w[2], 1u, 5u);
        sd.AddressW = (D3D11_TEXTURE_ADDRESS_MODE)std::clamp(w[3], 1u, 5u);
        sd.MaxAnisotropy = std::clamp(w[5], 1u, 16u);
        sd.ComparisonFunc = w[6] >= 1 && w[6] <= 8 ? (D3D11_COMPARISON_FUNC)w[6] : D3D11_COMPARISON_ALWAYS;
        sd.MaxLOD = D3D11_FLOAT32_MAX;
        G.dev->CreateSamplerState(&sd, &s->smp);
    } else if (s->skind == 0) {
        D3D11_BLEND_DESC bd{};
        bd.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
        G.dev->CreateBlendState(&bd, &s->blend);
    } else if (s->skind == 1) {
        D3D11_DEPTH_STENCIL_DESC dd{};
        dd.DepthEnable = TRUE;
        dd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
        dd.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
        G.dev->CreateDepthStencilState(&dd, &s->dss);
    } else if (s->skind == 2) {
        D3D11_RASTERIZER_DESC rd{};
        rd.FillMode = D3D11_FILL_SOLID;
        rd.CullMode = D3D11_CULL_BACK;
        rd.DepthClipEnable = TRUE;
        G.dev->CreateRasterizerState(&rd, &s->rs);
    }
    G.objs[p[0]] = std::move(s);
}

static void CreateViewCmd(const uint32_t *p, ObjKind k) {
    auto v = std::make_unique<ViewObj>(k, p[0]);
    bool isBuf = p[1] != 0;
    uint32_t resId = p[2];
    v->resId = resId;
    if (isBuf) {
        BufferObj *b = GetBuf(resId);
        if (b && b->buf) {
            if (k == OSrv) G.dev->CreateShaderResourceView(b->buf.Get(), nullptr, &v->srv);
            else G.dev->CreateUnorderedAccessView(b->buf.Get(), nullptr, &v->uav);
        }
    } else {
        TextureObj *t = GetTex(resId);
        if (t && t->res) {
            if (k == OSrv) G.dev->CreateShaderResourceView(t->res.Get(), nullptr, &v->srv);
            else G.dev->CreateUnorderedAccessView(t->res.Get(), nullptr, &v->uav);
        }
    }
    G.objs[p[0]] = std::move(v);
}

static ID3D11RenderTargetView *GetOrCreateRTV(TextureObj *t, uint32_t mip, uint32_t slice) {
    uint64_t key = ((uint64_t)mip << 32) | slice;
    auto it = t->rtvs.find(key);
    if (it != t->rtvs.end()) return it->second.Get();
    D3D11_RENDER_TARGET_VIEW_DESC desc{};
    desc.Format = t->fmt;
    desc.ViewDimension = (t->samples > 1) ? D3D11_RTV_DIMENSION_TEXTURE2DMS : D3D11_RTV_DIMENSION_TEXTURE2D;
    desc.Texture2D.MipSlice = mip;
    ComPtr<ID3D11RenderTargetView> rtv;
    G.dev->CreateRenderTargetView(t->res.Get(), &desc, &rtv);
    t->rtvs[key] = rtv;
    return rtv.Get();
}

static ID3D11DepthStencilView *GetOrCreateDSV(TextureObj *t, uint32_t mip, uint32_t slice) {
    uint64_t key = ((uint64_t)mip << 32) | slice;
    auto it = t->dsvs.find(key);
    if (it != t->dsvs.end()) return it->second.Get();
    D3D11_DEPTH_STENCIL_VIEW_DESC desc{};
    desc.Format = t->fmt;
    desc.ViewDimension = (t->samples > 1) ? D3D11_DSV_DIMENSION_TEXTURE2DMS : D3D11_DSV_DIMENSION_TEXTURE2D;
    desc.Texture2D.MipSlice = mip;
    ComPtr<ID3D11DepthStencilView> dsv;
    G.dev->CreateDepthStencilView(t->res.Get(), &desc, &dsv);
    t->dsvs[key] = dsv;
    return dsv.Get();
}

static void BindRenderTargets() {
    ID3D11RenderTargetView *rtvs[8]{};
    UINT count = 0;
    for (int i = 0; i < 8; i++) {
        if (G.rt[i].tex) {
            if (TextureObj *t = GetTex(G.rt[i].tex)) {
                rtvs[i] = GetOrCreateRTV(t, G.rt[i].mip, G.rt[i].slice);
                count = i + 1;
            }
        }
    }
    ID3D11DepthStencilView *dsv = nullptr;
    if (G.ds.tex) {
        if (TextureObj *t = GetTex(G.ds.tex)) dsv = GetOrCreateDSV(t, G.ds.mip, G.ds.slice);
    }
    G.ctx->OMSetRenderTargets(count, rtvs, dsv);
}

static void PresentCmd(uint32_t texId) {
    std::lock_guard<std::mutex> lock(G.presentLock);
    G.ctx->OMSetRenderTargets(1, G.backRtv.GetAddressOf(), nullptr);
    D3D11_VIEWPORT vp{0, 0, (float)G.width, (float)G.height, 0.0f, 1.0f};
    G.ctx->RSSetViewports(1, &vp);
    const float black[4] = {0.03f, 0.03f, 0.04f, 1.0f};
    G.ctx->ClearRenderTargetView(G.backRtv.Get(), black);

    if (TextureObj *t = GetTex(texId)) {
        if (t->res && G.blitVS && G.blitPS) {
            ComPtr<ID3D11ShaderResourceView> srv;
            if (SUCCEEDED(G.dev->CreateShaderResourceView(t->res.Get(), nullptr, &srv))) {
                G.ctx->IASetInputLayout(nullptr);
                G.ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
                G.ctx->VSSetShader(G.blitVS.Get(), nullptr, 0);
                G.ctx->PSSetShader(G.blitPS.Get(), nullptr, 0);
                G.ctx->PSSetShaderResources(0, 1, srv.GetAddressOf());
                G.ctx->PSSetSamplers(0, 1, G.blitSmp.GetAddressOf());
                G.ctx->RSSetState(G.blitRS.Get());
                G.ctx->OMSetDepthStencilState(G.blitDSS.Get(), 0);
                G.ctx->Draw(3, 0);
                ID3D11ShaderResourceView *nullSrv = nullptr;
                G.ctx->PSSetShaderResources(0, 1, &nullSrv);
            }
        }
    }

    if (G.overlayCb) G.overlayCb();
    G.swap->Present(G.presentInterval.load(std::memory_order_relaxed), 0);
    G.frames.fetch_add(1, std::memory_order_relaxed);
}

static void ExecuteCmd(uint32_t op, const uint32_t *p, uint32_t n) {
    const float *pf = reinterpret_cast<const float *>(p);
    switch (op) {
    case NOP: case INIT: break;
    case CREATE_TEXTURE: CreateTextureCmd(p); break;
    case DESTROY_OBJECT: G.objs.erase(p[0]); break;
    case CLEAR_RT: {
        if (TextureObj *t = GetTex(p[0])) {
            if (auto *rtv = GetOrCreateRTV(t, p[1], p[2])) {
                float c[4] = {pf[3], pf[4], pf[5], pf[6]};
                G.ctx->ClearRenderTargetView(rtv, c);
            }
        }
        break;
    }
    case CLEAR_DS: {
        if (TextureObj *t = GetTex(p[0])) {
            if (auto *dsv = GetOrCreateDSV(t, p[1], p[2])) {
                UINT flags = (p[3] & 1 ? D3D11_CLEAR_DEPTH : 0) | (p[3] & 2 ? D3D11_CLEAR_STENCIL : 0);
                G.ctx->ClearDepthStencilView(dsv, flags, pf[4], (UINT8)p[5]);
            }
        }
        break;
    }
    case PRESENT: PresentCmd(p[0]); break;
    case FENCE: {
        G.ctx->Flush();
        uint64_t addr = p[0] + ((uint64_t)p[1] << 32);
        StoreWord(addr, p[2]);
        break;
    }
    case LOG: {
        std::string text(reinterpret_cast<const char *>(p + 1), std::min<uint32_t>(p[0], (n - 1) * 4));
        pg_log(text.c_str());
        break;
    }
    case CREATE_BUFFER: CreateBufferCmd(p); break;
    case UPLOAD_BUFFER: case UPLOAD_BUFFER_NO_OVERWRITE: UploadBufferCmd(p); break;
    case UPLOAD_TEXTURE: UploadTextureCmd(p); break;
    case CREATE_SHADER: CreateShaderCmd(p); break;
    case CREATE_LAYOUT: CreateLayoutCmd(p); break;
    case CREATE_STATE: CreateStateCmd(p, n); break;
    case CREATE_SRV: CreateViewCmd(p, OSrv); break;
    case CREATE_UAV: CreateViewCmd(p, OUav); break;
    case SET_SHADER: if (p[0] < 3) G.shader[p[0]] = p[1]; break;
    case SET_INPUT_LAYOUT: G.layout = p[0]; break;
    case SET_TOPOLOGY: G.topo = p[0]; break;
    case SET_VERTEX_BUFFERS: {
        uint32_t s = p[0], c = p[1];
        for (uint32_t i = 0; i < c && s + i < 16; i++) {
            G.vb[s + i] = {p[2 + i * 3], p[3 + i * 3], p[4 + i * 3]};
        }
        break;
    }
    case SET_INDEX_BUFFER: G.ib = {p[0], p[1], p[2]}; break;
    case SET_CBUFFERS: {
        uint32_t st = p[0], s = p[1], c = p[2];
        if (st <= 2) for (uint32_t i = 0; i < c && s + i < 16; i++) G.cb[st][s + i] = {p[3 + i * 3], p[4 + i * 3], p[5 + i * 3]};
        break;
    }
    case SET_SRVS: {
        uint32_t st = p[0], s = p[1], c = p[2];
        if (st <= 2) for (uint32_t i = 0; i < c && s + i < 128; i++) G.srv[st][s + i] = p[3 + i];
        break;
    }
    case SET_SAMPLERS: {
        uint32_t st = p[0], s = p[1], c = p[2];
        if (st <= 2) for (uint32_t i = 0; i < c && s + i < 16; i++) G.smp[st][s + i] = p[3 + i];
        break;
    }
    case SET_UAVS: {
        uint32_t st = p[0], s0 = p[1], c = p[2];
        if (st <= 2) for (uint32_t i = 0; i < c && s0 + i < 8; i++) G.uav[st][s0 + i] = p[3 + i];
        break;
    }
    case SET_RENDER_TARGETS: {
        for (int i = 0; i < 8; i++) G.rt[i] = {p[i * 4], p[1 + i * 4], p[2 + i * 4], p[3 + i * 4]};
        const uint32_t *q = p + 32;
        G.ds = {q[0], q[1], q[2], q[3], q[4]};
        BindRenderTargets();
        break;
    }
    case SET_BLEND: {
        G.blendId = p[0]; G.blendFactor[0] = pf[1]; G.blendFactor[1] = pf[2]; G.blendFactor[2] = pf[3]; G.blendFactor[3] = pf[4]; G.blendMask = p[5];
        auto it = G.objs.find(G.blendId);
        ID3D11BlendState *bs = (it != G.objs.end() && it->second->kind == OState) ? static_cast<StateObj *>(it->second.get())->blend.Get() : nullptr;
        G.ctx->OMSetBlendState(bs, G.blendFactor, G.blendMask);
        break;
    }
    case SET_DEPTH_STENCIL: {
        G.dssId = p[0]; G.dssRef = p[1];
        auto it = G.objs.find(G.dssId);
        ID3D11DepthStencilState *ds = (it != G.objs.end() && it->second->kind == OState) ? static_cast<StateObj *>(it->second.get())->dss.Get() : nullptr;
        G.ctx->OMSetDepthStencilState(ds, G.dssRef);
        break;
    }
    case SET_RASTER: {
        G.rsId = p[0];
        auto it = G.objs.find(G.rsId);
        ID3D11RasterizerState *rs = (it != G.objs.end() && it->second->kind == OState) ? static_cast<StateObj *>(it->second.get())->rs.Get() : nullptr;
        G.ctx->RSSetState(rs);
        break;
    }
    case SET_VIEWPORTS: {
        if (p[0] > 0) {
            D3D11_VIEWPORT vps[16]{};
            uint32_t c = std::min(p[0], 16u);
            for (uint32_t i = 0; i < c; i++) {
                const float *f = pf + 1 + i * 6;
                vps[i] = {f[0], f[1], f[2], f[3], f[4], f[5]};
            }
            G.ctx->RSSetViewports(c, vps);
        }
        break;
    }
    case SET_SCISSORS: {
        if (p[0] > 0) {
            D3D11_RECT rects[16]{};
            uint32_t c = std::min(p[0], 16u);
            for (uint32_t i = 0; i < c; i++) {
                const int32_t *r = reinterpret_cast<const int32_t *>(p + 1 + i * 4);
                rects[i] = {r[0], r[1], r[2], r[3]};
            }
            G.ctx->RSSetScissorRects(c, rects);
        }
        break;
    }
    case DRAW: {
        auto vsIt = G.objs.find(G.shader[0]);
        auto psIt = G.objs.find(G.shader[1]);
        ShaderObj *vs = (vsIt != G.objs.end() && vsIt->second->kind == OShader) ? static_cast<ShaderObj *>(vsIt->second.get()) : nullptr;
        ShaderObj *ps = (psIt != G.objs.end() && psIt->second->kind == OShader) ? static_cast<ShaderObj *>(psIt->second.get()) : nullptr;
        if (!vs || !vs->vs) break;

        G.ctx->VSSetShader(vs->vs.Get(), nullptr, 0);
        G.ctx->PSSetShader(ps && ps->ps ? ps->ps.Get() : nullptr, nullptr, 0);
        G.ctx->IASetPrimitiveTopology((D3D11_PRIMITIVE_TOPOLOGY)G.topo);

        auto layIt = G.objs.find(G.layout);
        if (layIt != G.objs.end() && layIt->second->kind == OLayout) {
            LayoutObj *lay = static_cast<LayoutObj *>(layIt->second.get());
            auto &il = lay->cache[G.shader[0]];
            if (!il && !vs->vsBytecode.empty() && !lay->els.empty()) {
                std::vector<D3D11_INPUT_ELEMENT_DESC> descs;
                for (const auto &e : lay->els) {
                    D3D11_INPUT_ELEMENT_DESC d{};
                    d.SemanticName = SemanticFromId(e.sem);
                    d.SemanticIndex = e.idx;
                    d.Format = (DXGI_FORMAT)e.fmt;
                    d.InputSlot = e.slot;
                    d.AlignedByteOffset = e.offset;
                    d.InputSlotClass = e.cls ? D3D11_INPUT_PER_INSTANCE_DATA : D3D11_INPUT_PER_VERTEX_DATA;
                    d.InstanceDataStepRate = e.rate;
                    descs.push_back(d);
                }
                G.dev->CreateInputLayout(descs.data(), (UINT)descs.size(), vs->vsBytecode.data(), vs->vsBytecode.size(), &il);
            }
            G.ctx->IASetInputLayout(il.Get());
        }

        ID3D11Buffer *vbs[16]{}; UINT strides[16]{}, offs[16]{};
        for (int i = 0; i < 16; i++) {
            if (BufferObj *b = GetBuf(G.vb[i].buf)) vbs[i] = b->buf.Get();
            strides[i] = G.vb[i].stride; offs[i] = G.vb[i].offset;
        }
        G.ctx->IASetVertexBuffers(0, 16, vbs, strides, offs);

        if (BufferObj *ib = GetBuf(G.ib.buf)) {
            G.ctx->IASetIndexBuffer(ib->buf.Get(), (DXGI_FORMAT)G.ib.fmt, G.ib.offset);
        }

        for (int st = 0; st < 2; st++) {
            ID3D11Buffer *cbs[14]{};
            for (int i = 0; i < 14; i++) if (BufferObj *b = GetBuf(G.cb[st][i].buf)) cbs[i] = b->buf.Get();
            if (st == 0) G.ctx->VSSetConstantBuffers(0, 14, cbs);
            else G.ctx->PSSetConstantBuffers(0, 14, cbs);

            ID3D11SamplerState *smps[16]{};
            for (int i = 0; i < 16; i++) {
                auto sit = G.objs.find(G.smp[st][i]);
                if (sit != G.objs.end() && sit->second->kind == OState) smps[i] = static_cast<StateObj *>(sit->second.get())->smp.Get();
            }
            if (st == 0) G.ctx->VSSetSamplers(0, 16, smps);
            else G.ctx->PSSetSamplers(0, 16, smps);

            ID3D11ShaderResourceView *srvs[32]{};
            for (int i = 0; i < 32; i++) if (ViewObj *v = GetView(G.srv[st][i], OSrv)) srvs[i] = v->srv.Get();
            if (st == 0) G.ctx->VSSetShaderResources(0, 32, srvs);
            else G.ctx->PSSetShaderResources(0, 32, srvs);
        }

        uint32_t kind = p[0], count = p[1], inst = p[2], start = p[3], startInst = p[5];
        int32_t baseVtx = (int32_t)p[4];
        if (kind == 0) G.ctx->Draw(count, start);
        else if (kind == 1) G.ctx->DrawIndexed(count, start, baseVtx);
        else if (kind == 2) G.ctx->DrawInstanced(count, inst, start, startInst);
        else if (kind == 3) G.ctx->DrawIndexedInstanced(count, inst, start, baseVtx, startInst);
        break;
    }
    case DISPATCH: {
        auto csIt = G.objs.find(G.shader[2]);
        ShaderObj *cs = (csIt != G.objs.end() && csIt->second->kind == OShader) ? static_cast<ShaderObj *>(csIt->second.get()) : nullptr;
        if (cs && cs->cs) {
            G.ctx->CSSetShader(cs->cs.Get(), nullptr, 0);
            G.ctx->Dispatch(p[0], p[1], p[2]);
        }
        break;
    }
    case CLEAR_STATE:
        G.ctx->ClearState();
        memset(G.shader, 0, sizeof(G.shader));
        G.layout = 0; G.topo = 4;
        memset(G.vb, 0, sizeof(G.vb));
        memset(&G.ib, 0, sizeof(G.ib));
        memset(G.cb, 0, sizeof(G.cb));
        memset(G.srv, 0, sizeof(G.srv));
        memset(G.smp, 0, sizeof(G.smp));
        memset(G.uav, 0, sizeof(G.uav));
        memset(G.rt, 0, sizeof(G.rt));
        memset(&G.ds, 0, sizeof(G.ds));
        break;
    case COPY_RESOURCE: {
        auto sIt = G.objs.find(p[1]), dIt = G.objs.find(p[0]);
        if (sIt != G.objs.end() && dIt != G.objs.end()) {
            ID3D11Resource *sr = (sIt->second->kind == OTexture) ? static_cast<TextureObj *>(sIt->second.get())->res.Get()
                               : (sIt->second->kind == OBuffer) ? static_cast<BufferObj *>(sIt->second.get())->buf.Get() : nullptr;
            ID3D11Resource *dr = (dIt->second->kind == OTexture) ? static_cast<TextureObj *>(dIt->second.get())->res.Get()
                               : (dIt->second->kind == OBuffer) ? static_cast<BufferObj *>(dIt->second.get())->buf.Get() : nullptr;
            if (sr && dr) G.ctx->CopyResource(dr, sr);
        }
        break;
    }
    case RESOLVE: {
        TextureObj *d = GetTex(p[0]), *s = GetTex(p[2]);
        if (d && s && d->res && s->res) G.ctx->ResolveSubresource(d->res.Get(), p[1], s->res.Get(), p[3], d->fmt);
        break;
    }
    case GENERATE_MIPS: {
        if (ViewObj *v = GetView(p[0], OSrv)) if (v->srv) G.ctx->GenerateMips(v->srv.Get());
        break;
    }
    case READBACK: {
        uint64_t flag = p[15] + ((uint64_t)p[16] << 32);
        if (flag) StoreWord(flag, 0);
        break;
    }
    default: break;
    }
}

static DWORD WINAPI RingThreadMain(LPVOID) {
    auto *hdr = reinterpret_cast<std::atomic<uint32_t> *>(G.mem + G.ringOff);
    uint32_t tail = RING_DATA;
    hdr[1].store(tail, std::memory_order_release);
    hdr[2].store(1, std::memory_order_release);
    uint32_t executed = 0, sinceYield = 0;

    for (;;) {
        uint32_t head = hdr[0].load(std::memory_order_acquire);
        if (head == tail) {
            hdr[5].store(1, std::memory_order_release);
            if (hdr[0].load(std::memory_order_acquire) == tail) {
                PGGraphicsWait(G.ringOff, tail, 50 * 1000000LL);
            }
            hdr[5].store(0, std::memory_order_release);
            continue;
        }
        while (tail != head) {
            if (tail > G.ringSize - 8) break;
            const uint32_t *base = reinterpret_cast<const uint32_t *>(G.mem + G.ringOff + tail);
            uint32_t op = base[0], n = base[1];
            if (op == WRAP) { tail = RING_DATA; continue; }
            if (n > (G.ringSize - tail - 8) / 4) break;
            ExecuteCmd(op, base + 2, n);
            tail += n * 4 + 8;
            executed++;
            if (++sinceYield >= 512) {
                sinceYield = 0;
                hdr[3].fetch_add(executed, std::memory_order_relaxed);
                executed = 0;
                hdr[1].store(tail, std::memory_order_release);
                PGGraphicsNotify(G.ringOff + 4);
            }
        }
        if (executed) {
            hdr[3].fetch_add(executed, std::memory_order_relaxed);
            executed = 0;
        }
        hdr[1].store(tail, std::memory_order_release);
        PGGraphicsNotify(G.ringOff + 4);
    }
    return 0;
}

} // namespace

bool WinGraphicsInitWindow(HWND hwnd, int width, int height) {
    G.hwnd = hwnd;
    G.width = std::max(1, width);
    G.height = std::max(1, height);

    D3D_FEATURE_LEVEL fls[] = { D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0 };
    D3D_FEATURE_LEVEL flOut{};
    HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                                   fls, 2, D3D11_SDK_VERSION, &G.dev, &flOut, &G.ctx);
    if (FAILED(hr)) return false;

    ComPtr<IDXGIDevice> dxgiDev;
    ComPtr<IDXGIAdapter> adapter;
    ComPtr<IDXGIFactory2> factory;
    G.dev.As(&dxgiDev);
    dxgiDev->GetAdapter(&adapter);
    adapter->GetParent(IID_PPV_ARGS(&factory));

    DXGI_SWAP_CHAIN_DESC1 scd{};
    scd.Width = G.width;
    scd.Height = G.height;
    scd.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    scd.SampleDesc.Count = 1;
    scd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    scd.BufferCount = 2;
    scd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    hr = factory->CreateSwapChainForHwnd(G.dev.Get(), hwnd, &scd, nullptr, nullptr, &G.swap);
    if (FAILED(hr)) return false;
    if (!CreateBackbufferRTV()) return false;

    // Compile helper fullscreen blit shaders
    const char *kBlitHLSL = R"(
        Texture2D<float4> srcTex : register(t0);
        SamplerState srcSmp : register(s0);
        struct VSOut { float4 pos : SV_Position; float2 uv : TEXCOORD0; };
        VSOut vs_main(uint id : SV_VertexID) {
            VSOut o;
            float2 uv = float2((id << 1) & 2, id & 2);
            o.pos = float4(uv * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
            o.uv = uv;
            return o;
        }
        float4 ps_main(VSOut i) : SV_Target { return srcTex.Sample(srcSmp, i.uv); }
    )";
    ComPtr<ID3DBlob> vsb, psb;
    if (SUCCEEDED(D3DCompile(kBlitHLSL, strlen(kBlitHLSL), "blit", nullptr, nullptr, "vs_main", "vs_5_0", 0, 0, &vsb, nullptr)))
        G.dev->CreateVertexShader(vsb->GetBufferPointer(), vsb->GetBufferSize(), nullptr, &G.blitVS);
    if (SUCCEEDED(D3DCompile(kBlitHLSL, strlen(kBlitHLSL), "blit", nullptr, nullptr, "ps_main", "ps_5_0", 0, 0, &psb, nullptr)))
        G.dev->CreatePixelShader(psb->GetBufferPointer(), psb->GetBufferSize(), nullptr, &G.blitPS);

    D3D11_SAMPLER_DESC sd{}; sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    G.dev->CreateSamplerState(&sd, &G.blitSmp);

    D3D11_RASTERIZER_DESC rd{}; rd.FillMode = D3D11_FILL_SOLID; rd.CullMode = D3D11_CULL_NONE;
    G.dev->CreateRasterizerState(&rd, &G.blitRS);

    D3D11_DEPTH_STENCIL_DESC dd{}; dd.DepthEnable = FALSE;
    G.dev->CreateDepthStencilState(&dd, &G.blitDSS);
    return true;
}

void WinGraphicsResize(int width, int height) {
    if (!G.swap || width <= 0 || height <= 0) return;
    std::lock_guard<std::mutex> lock(G.presentLock);
    G.width = width; G.height = height;
    G.backRtv.Reset();
    G.swap->ResizeBuffers(0, (UINT)width, (UINT)height, DXGI_FORMAT_UNKNOWN, 0);
    CreateBackbufferRTV();
    if (G.engineRunning.load(std::memory_order_relaxed)) {
        PGSetBackBufferSize(width, height);
    }
}

void WinGraphicsSetOverlayCallback(void (*cb)()) { G.overlayCb = cb; }
void WinGraphicsShutdown() { G.objs.clear(); G.backRtv.Reset(); G.swap.Reset(); G.ctx.Reset(); G.dev.Reset(); }

void WinGraphicsRenderLauncherFrame() {
    std::lock_guard<std::mutex> lock(G.presentLock);
    if (!G.backRtv || !G.swap) return;
    G.ctx->OMSetRenderTargets(1, G.backRtv.GetAddressOf(), nullptr);
    D3D11_VIEWPORT vp{0, 0, (float)G.width, (float)G.height, 0.0f, 1.0f};
    G.ctx->RSSetViewports(1, &vp);
    const float bg[4] = {0.06f, 0.07f, 0.09f, 1.0f};
    G.ctx->ClearRenderTargetView(G.backRtv.Get(), bg);
    if (G.overlayCb) G.overlayCb();
    G.swap->Present(1, 0);
}

void WinGraphicsSetShadersDir(const std::string &dir) {
    G.shadersDir = dir;
    LoadShaderIndex();
}

ID3D11Device *WinGraphicsGetDevice() { return G.dev.Get(); }
ID3D11DeviceContext *WinGraphicsGetContext() { return G.ctx.Get(); }

extern "C" {

void PGStartGraphics(void *memory, uint64_t memorySize, uint64_t ring, uint64_t ringSize, uint64_t debug) {
    (void)debug;
    G.mem = static_cast<uint8_t *>(memory);
    G.memSize = memorySize;
    G.ringOff = ring;
    G.ringSize = (uint32_t)ringSize;
    G.engineRunning.store(true, std::memory_order_release);
    pg_log("Connecting game graphics commands to Direct3D 11.");
    HANDLE th = CreateThread(nullptr, 8 << 20, RingThreadMain, nullptr, 0, nullptr);
    if (th) {
        SetThreadPriority(th, THREAD_PRIORITY_ABOVE_NORMAL);
        CloseHandle(th);
    }
}

int PGGPUReadsBC(void) { return 1; }
int PGTextureRatioPercent(void) { return 100; }
void PGNoteTextureRatio(int64_t gpuBytes, int64_t gameBytes) { (void)gpuBytes; (void)gameBytes; }
double PGRenderedFramesPerSecond(void) { return G.fps.load(); }
uint64_t PGGPUTextureBytes(void) { return 0; }
uint64_t PGGPUBufferBytes(void) { return 0; }
uint64_t PGFrameRingBytes(void) { return 0; }
uint64_t PGConstantCopyBytes(void) { return 0; }
double PGGPUFrameMilliseconds(void) { return 0.0; }
void PGCaptureNativeFrame(const char *name) { (void)name; }
void PGQueueTestShot(const char *name, int stripLists, int nanClamp) { (void)name; (void)stripLists; (void)nanClamp; }
int PGTestShotsPending(void) { return 0; }
void PGRenderFixes(int *stripLists, int *nanClamp) { if (stripLists) *stripLists = 1; if (nanClamp) *nanClamp = 0; }
void PGSetSharperUpscaling(int on) { (void)on; }
void PGSetPresentInterval(double seconds) { G.presentInterval.store(seconds > 0.0 ? 1 : 0, std::memory_order_relaxed); }
void PGShownFrameStats(double *perSecond, double *fastGapMs, double *medianGapMs, uint32_t *notShown) {
    if (perSecond) *perSecond = G.fps.load();
    if (fastGapMs) *fastGapMs = 16.6;
    if (medianGapMs) *medianGapMs = 16.6;
    if (notShown) *notShown = 0;
}
void PGAttachMetalLayer(void *layer) { (void)layer; }

struct PGRendererMemoryNumbers { uint64_t data[32]; };
void PGRendererMemoryReport(struct PGRendererMemoryNumbers *out) {
    if (out) memset(out, 0, sizeof(*out));
}

} // extern "C"
