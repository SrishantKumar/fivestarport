#include "WinHost.h"
#include "EngineHost.h"
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <avrt.h>
#include <atomic>
#include <vector>

static std::atomic<bool> g_audioRunning{false};
static HANDLE g_audioThread = nullptr;

static DWORD WINAPI AudioThreadMain(LPVOID) {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    DWORD taskIdx = 0;
    HANDLE avrt = AvSetMmThreadCharacteristicsA("Pro Audio", &taskIdx);

    IMMDeviceEnumerator *enumerator = nullptr;
    IMMDevice *device = nullptr;
    IAudioClient *client = nullptr;
    IAudioRenderClient *render = nullptr;
    UINT32 bufferFrames = 0;

    HRESULT hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&enumerator));
    if (FAILED(hr) || !enumerator) goto cleanup;

    hr = enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &device);
    if (FAILED(hr) || !device) goto cleanup;

    hr = device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, reinterpret_cast<void **>(&client));
    if (FAILED(hr) || !client) goto cleanup;

    {
        WAVEFORMATEXTENSIBLE wf{};
        wf.Format.wFormatTag = WAVE_FORMAT_EXTENSIBLE;
        wf.Format.nChannels = 2;
        wf.Format.nSamplesPerSec = 48000;
        wf.Format.wBitsPerSample = 32;
        wf.Format.nBlockAlign = 8;
        wf.Format.nAvgBytesPerSec = 48000 * 8;
        wf.Format.cbSize = sizeof(WAVEFORMATEXTENSIBLE) - sizeof(WAVEFORMATEX);
        wf.Samples.wValidBitsPerSample = 32;
        wf.dwChannelMask = SPEAKER_FRONT_LEFT | SPEAKER_FRONT_RIGHT;
        wf.SubFormat = KSDATAFORMAT_SUBTYPE_IEEE_FLOAT;

        REFERENCE_TIME duration = 200000; // 20 ms
        hr = client->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY,
                                duration, 0, &wf.Format, nullptr);
        if (FAILED(hr)) goto cleanup;
    }

    hr = client->GetBufferSize(&bufferFrames);
    hr = client->GetService(IID_PPV_ARGS(&render));
    if (FAILED(hr) || !render) goto cleanup;

    client->Start();

    {
        std::vector<float> left(bufferFrames), right(bufferFrames);
        while (g_audioRunning.load(std::memory_order_relaxed)) {
            UINT32 padding = 0;
            if (FAILED(client->GetCurrentPadding(&padding))) break;
            UINT32 avail = bufferFrames - padding;
            if (avail > 0) {
                BYTE *data = nullptr;
                if (SUCCEEDED(render->GetBuffer(avail, &data)) && data) {
                    PGFillAudio(left.data(), right.data(), avail);
                    float *out = reinterpret_cast<float *>(data);
                    for (UINT32 i = 0; i < avail; ++i) {
                        out[i * 2 + 0] = left[i];
                        out[i * 2 + 1] = right[i];
                    }
                    render->ReleaseBuffer(avail, 0);
                }
            }
            Sleep(4);
        }
        client->Stop();
    }

cleanup:
    if (render) render->Release();
    if (client) client->Release();
    if (device) device->Release();
    if (enumerator) enumerator->Release();
    if (avrt) AvRevertMmThreadCharacteristics(avrt);
    CoUninitialize();
    return 0;
}

bool WinAudioStart() {
    if (g_audioRunning.exchange(true)) return true;
    g_audioThread = CreateThread(nullptr, 0, AudioThreadMain, nullptr, 0, nullptr);
    return g_audioThread != nullptr;
}

void WinAudioStop() {
    if (!g_audioRunning.exchange(false)) return;
    if (g_audioThread) {
        WaitForSingleObject(g_audioThread, 2000);
        CloseHandle(g_audioThread);
        g_audioThread = nullptr;
    }
}
