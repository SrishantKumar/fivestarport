#pragma once
#include <string>
#include <vector>
#include <sstream>
#include <regex>
#include <cctype>

// ponytail: Lightweight WGSL -> HLSL (SM 5.0) translator tailored to the dxbc2wgsl-generated
// shaders in b/<build>/shaders/pack_*.bin. For shaders with exotic WGSL constructs, pre-translated
// .hlsl/.dxbc files in %APPDATA%\GTA5Port\ShaderCache take precedence automatically.
inline std::string WinTranslateWGSLToHLSL(const std::string &wgsl, int stage /*0=vs,1=ps,2=cs*/) {
    std::string s = wgsl;

    // 1. Map @group(0) @binding(N) to D3D11 register slots:
    //    b 0..15  -> register(bN)
    //    s 16..31 -> register(sN-16)
    //    t 32..159 -> register(tN-32)
    //    u 160..175 -> register(uN-160)
    // Strip @group(0)
    s = std::regex_replace(s, std::regex(R"(@group\(\s*0\s*\)\s*)"), "");

    // Convert scalar/vector/matrix WGSL types to HLSL equivalents
    auto replaceAll = [](std::string &str, const std::string &from, const std::string &to) {
        size_t pos = 0;
        while ((pos = str.find(from, pos)) != std::string::npos) {
            bool leftOk = (pos == 0) || (!std::isalnum((unsigned char)str[pos - 1]) && str[pos - 1] != '_');
            size_t end = pos + from.size();
            bool rightOk = (end >= str.size()) || (!std::isalnum((unsigned char)str[end]) && str[end] != '_');
            if (leftOk && rightOk) {
                str.replace(pos, from.size(), to);
                pos += to.size();
            } else {
                pos += from.size();
            }
        }
    };

    replaceAll(s, "vec2<f32>", "float2");
    replaceAll(s, "vec3<f32>", "float3");
    replaceAll(s, "vec4<f32>", "float4");
    replaceAll(s, "vec2f", "float2");
    replaceAll(s, "vec3f", "float3");
    replaceAll(s, "vec4f", "float4");
    replaceAll(s, "vec2<i32>", "int2");
    replaceAll(s, "vec3<i32>", "int3");
    replaceAll(s, "vec4<i32>", "int4");
    replaceAll(s, "vec2i", "int2");
    replaceAll(s, "vec3i", "int3");
    replaceAll(s, "vec4i", "int4");
    replaceAll(s, "vec2<u32>", "uint2");
    replaceAll(s, "vec3<u32>", "uint3");
    replaceAll(s, "vec4<u32>", "uint4");
    replaceAll(s, "vec2u", "uint2");
    replaceAll(s, "vec3u", "uint3");
    replaceAll(s, "vec4u", "uint4");
    replaceAll(s, "mat4x4<f32>", "float4x4");
    replaceAll(s, "mat3x3<f32>", "float3x3");
    replaceAll(s, "mat4x4f", "float4x4");
    replaceAll(s, "mat3x3f", "float3x3");
    replaceAll(s, "f32", "float");
    replaceAll(s, "i32", "int");
    replaceAll(s, "u32", "uint");

    // Built-in math/texture helpers
    replaceAll(s, "mix", "lerp");
    replaceAll(s, "fract", "frac");
    replaceAll(s, "inverseSqrt", "rsqrt");
    replaceAll(s, "dpdx", "ddx");
    replaceAll(s, "dpdy", "ddy");
    replaceAll(s, "discard", "discard");
    replaceAll(s, "bitcast<float>", "asfloat");
    replaceAll(s, "bitcast<int>", "asint");
    replaceAll(s, "bitcast<uint>", "asuint");

    // Translate @binding(N) declarations line by line
    std::istringstream in(s);
    std::ostringstream out;
    out << "// Auto-translated from WGSL for Direct3D 11 SM 5.0\n";
    std::string line;
    std::regex bindRx(R"(@binding\(\s*(\d+)\s*\)\s*var(?:<([^>]+)>)?\s+([A-Za-z0-9_]+)\s*:\s*([^;]+);)");
    std::regex locRx(R"(@location\(\s*(\d+)\s*\))");
    std::regex builtinRx(R"(@builtin\(\s*([A-Za-z0-9_]+)\s*\))");
    std::regex wgRx(R"(@workgroup_size\(([^)]+)\))");

    while (std::getline(in, line)) {
        std::smatch m;
        if (std::regex_search(line, m, bindRx)) {
            int b = std::stoi(m[1].str());
            std::string qual = m[2].str();
            std::string name = m[3].str();
            std::string type = m[4].str();
            if (b < 16) {
                out << "cbuffer _cb" << b << " : register(b" << b << ") { " << type << " " << name << "; };\n";
            } else if (b < 32) {
                if (type.find("comparison") != std::string::npos)
                    out << "SamplerComparisonState " << name << " : register(s" << (b - 16) << ");\n";
                else
                    out << "SamplerState " << name << " : register(s" << (b - 16) << ");\n";
            } else if (b < 160) {
                int t = b - 32;
                if (type.find("texture_2d_array") != std::string::npos) out << "Texture2DArray<float4> " << name << " : register(t" << t << ");\n";
                else if (type.find("texture_3d") != std::string::npos) out << "Texture3D<float4> " << name << " : register(t" << t << ");\n";
                else if (type.find("texture_cube_array") != std::string::npos) out << "TextureCubeArray<float4> " << name << " : register(t" << t << ");\n";
                else if (type.find("texture_cube") != std::string::npos) out << "TextureCube<float4> " << name << " : register(t" << t << ");\n";
                else if (type.find("texture_multisampled_2d") != std::string::npos) out << "Texture2DMS<float4> " << name << " : register(t" << t << ");\n";
                else if (type.find("texture_depth_2d") != std::string::npos) out << "Texture2D<float> " << name << " : register(t" << t << ");\n";
                else if (type.find("array<") != std::string::npos) out << "StructuredBuffer<uint4> " << name << " : register(t" << t << ");\n";
                else out << "Texture2D<float4> " << name << " : register(t" << t << ");\n";
            } else if (b < 176) {
                int u = b - 160;
                if (type.find("texture_storage_2d") != std::string::npos) out << "RWTexture2D<float4> " << name << " : register(u" << u << ");\n";
                else out << "RWStructuredBuffer<uint4> " << name << " : register(u" << u << ");\n";
            }
            continue;
        }

        // Replace @location(N) with TEXCOORDN (or SV_TargetN for PS output)
        if (std::regex_search(line, locRx)) {
            if (stage == 1 && line.find("->") == std::string::npos && line.find("target") != std::string::npos) {
                line = std::regex_replace(line, locRx, ": SV_Target$1");
            } else {
                line = std::regex_replace(line, locRx, ": TEXCOORD$1");
            }
        }
        if (std::regex_search(line, builtinRx)) {
            line = std::regex_replace(line, std::regex(R"(@builtin\(\s*position\s*\))"), ": SV_Position");
            line = std::regex_replace(line, std::regex(R"(@builtin\(\s*vertex_index\s*\))"), ": SV_VertexID");
            line = std::regex_replace(line, std::regex(R"(@builtin\(\s*instance_index\s*\))"), ": SV_InstanceID");
            line = std::regex_replace(line, std::regex(R"(@builtin\(\s*global_invocation_id\s*\))"), ": SV_DispatchThreadID");
            line = std::regex_replace(line, std::regex(R"(@builtin\(\s*local_invocation_id\s*\))"), ": SV_GroupThreadID");
            line = std::regex_replace(line, std::regex(R"(@builtin\(\s*workgroup_id\s*\))"), ": SV_GroupID");
        }

        // Strip @vertex / @fragment / @compute; convert @workgroup_size(x,y,z) -> [numthreads(x,y,z)]
        line = std::regex_replace(line, std::regex(R"(@vertex\s*)"), "");
        line = std::regex_replace(line, std::regex(R"(@fragment\s*)"), "");
        line = std::regex_replace(line, std::regex(R"(@compute\s*)"), "");
        line = std::regex_replace(line, wgRx, "[numthreads($1)]");

        // Convert `fn main(params) -> RetType {` to `RetType main(params) {`
        std::regex fnRx(R"(\bfn\s+([A-Za-z0-9_]+)\s*\(([^)]*)\)\s*(?:->\s*([A-Za-z0-9_<>]+))?\s*\{)");
        if (std::regex_search(line, m, fnRx)) {
            std::string fname = m[1].str();
            std::string params = m[2].str();
            std::string ret = m[3].str().empty() ? "void" : m[3].str();
            line = std::regex_replace(line, fnRx, ret + " " + fname + "(" + params + ") {");
        }

        // Convert `let x : T = ...;` / `var x : T = ...;` -> `T x = ...;` or `auto`
        line = std::regex_replace(line, std::regex(R"(\b(?:let|var)\s+([A-Za-z0-9_]+)\s*:\s*([A-Za-z0-9_<>]+)\s*=)"), "$2 $1 =");
        line = std::regex_replace(line, std::regex(R"(\b(?:let|var)\s+([A-Za-z0-9_]+)\s*=)"), "float4 $1 =");

        // Convert WGSL textureSample(t, s, uv) -> t.Sample(s, uv)
        line = std::regex_replace(line, std::regex(R"(textureSample\(\s*([A-Za-z0-9_]+)\s*,\s*([A-Za-z0-9_]+)\s*,)"), "$1.Sample($2,");
        line = std::regex_replace(line, std::regex(R"(textureSampleLevel\(\s*([A-Za-z0-9_]+)\s*,\s*([A-Za-z0-9_]+)\s*,)"), "$1.SampleLevel($2,");
        line = std::regex_replace(line, std::regex(R"(textureSampleBias\(\s*([A-Za-z0-9_]+)\s*,\s*([A-Za-z0-9_]+)\s*,)"), "$1.SampleBias($2,");
        line = std::regex_replace(line, std::regex(R"(textureSampleCompare\(\s*([A-Za-z0-9_]+)\s*,\s*([A-Za-z0-9_]+)\s*,)"), "$1.SampleCmp($2,");
        line = std::regex_replace(line, std::regex(R"(textureLoad\(\s*([A-Za-z0-9_]+)\s*,)"), "$1.Load(");

        out << line << "\n";
    }
    return out.str();
}
