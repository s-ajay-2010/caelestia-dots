#include "audiocollector.hpp"

#include <qloggingcategory.h>

#include <windows.h>
#include <audioclient.h>
#include <mmdeviceapi.h>
#include <wrl/client.h>

#include <algorithm>
#include <mutex>
#include <span>
#include <stop_token>
#include <utility>
#include <vector>

#include "service.hpp"

namespace {

Q_LOGGING_CATEGORY(lcAcWorker, "caelestia.services.ac.worker", QtInfoMsg)

} // namespace

namespace caelestia::shell::services {

namespace {

using Microsoft::WRL::ComPtr;

// Bumps a counter when the default output changes, so the loop below reopens it
class DeviceWatcher final : public IMMNotificationClient {
public:
    std::atomic<int> generation = 0;

    ULONG STDMETHODCALLTYPE AddRef() override { return 1; }
    ULONG STDMETHODCALLTYPE Release() override { return 1; }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** out) override {
        if (iid == __uuidof(IUnknown) || iid == __uuidof(IMMNotificationClient)) {
            *out = this;
            return S_OK;
        }
        *out = nullptr;
        return E_NOINTERFACE;
    }
    HRESULT STDMETHODCALLTYPE OnDefaultDeviceChanged(EDataFlow flow, ERole role, LPCWSTR) override {
        if (flow == eRender && role == eConsole)
            ++generation;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnDeviceStateChanged(LPCWSTR, DWORD) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnDeviceAdded(LPCWSTR) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnDeviceRemoved(LPCWSTR) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnPropertyValueChanged(LPCWSTR, const PROPERTYKEY) override { return S_OK; }
};

void pump(IMMDeviceEnumerator* enumerator, const DeviceWatcher& watcher, const std::stop_token& token,
    AudioCollector* collector) {
    const int generation = watcher.generation;
    ComPtr<IMMDevice> device;
    ComPtr<IAudioClient> client;
    ComPtr<IAudioCaptureClient> capture;
    if (FAILED(enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &device)) ||
        FAILED(device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, &client)))
        return;

    WAVEFORMATEX format{};
    format.wFormatTag = WAVE_FORMAT_PCM;
    format.nChannels = 1;
    format.nSamplesPerSec = ac::k_sampleRate;
    format.wBitsPerSample = 16;
    format.nBlockAlign = 2;
    format.nAvgBytesPerSec = ac::k_sampleRate * 2;
    if (const auto hr = client->Initialize(AUDCLNT_SHAREMODE_SHARED,
            AUDCLNT_STREAMFLAGS_LOOPBACK | AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY,
            1000000, 0, &format, nullptr);
        FAILED(hr)) {
        qCWarning(lcAcWorker) << "Unable to open the output for loopback:" << Qt::hex << static_cast<quint32>(hr);
        return;
    }
    if (FAILED(client->GetService(__uuidof(IAudioCaptureClient), &capture)) || FAILED(client->Start()))
        return;

    int idleMs = 0;
    std::vector<qint16> silence;
    while (!token.stop_requested() && watcher.generation == generation) {
        UINT32 frames = 0;
        if (FAILED(capture->GetNextPacketSize(&frames)))
            break;
        if (frames == 0) {
            // No packets at all while nothing plays
            Sleep(5);
            idleMs += 5;
            if (idleMs == 50)
                collector->clearBuffer();
            continue;
        }
        idleMs = 0;
        BYTE* data = nullptr;
        DWORD flags = 0;
        if (FAILED(capture->GetBuffer(&data, &frames, &flags, nullptr, nullptr)))
            break;
        if (flags & AUDCLNT_BUFFERFLAGS_SILENT) {
            silence.assign(frames, 0);
            collector->loadChunk(silence.data(), frames);
        } else {
            collector->loadChunk(reinterpret_cast<const qint16*>(data), frames);
        }
        capture->ReleaseBuffer(frames);
    }
    client->Stop();
}

} // namespace

void captureLoopback(const std::stop_token& token, AudioCollector* collector) {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    {
        ComPtr<IMMDeviceEnumerator> enumerator;
        DeviceWatcher watcher;
        if (SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&enumerator)))) {
            enumerator->RegisterEndpointNotificationCallback(&watcher);
            while (!token.stop_requested()) {
                pump(enumerator.Get(), watcher, token, collector);
                for (int i = 0; i < 20 && !token.stop_requested(); ++i)
                    Sleep(25);
            }
            enumerator->UnregisterEndpointNotificationCallback(&watcher);
        }
    }
    CoUninitialize();
}

AudioCollector& AudioCollector::instance() {
    static AudioCollector s_instance;
    return s_instance;
}

void AudioCollector::clearBuffer() {
    const std::scoped_lock lock(m_samplesLock);
    m_samples.clear();
    m_discardPending.store(true, std::memory_order_release);
}

void AudioCollector::loadChunk(const qint16* samples, quint32 count) {
    if (m_discardPending.exchange(false, std::memory_order_acquire)) {
        m_pending.clear();
    }

    const auto toFloat = [](qint16 sample) {
        return static_cast<float>(sample) / 32768.0f;
    };

    // Called on the RT thread, so stash the chunk until the next callback rather than wait on a reader
    const std::unique_lock lock(m_samplesLock, std::try_to_lock);
    if (!lock.owns_lock()) {
        m_pending.push(std::span(samples, count), toFloat);
        return;
    }

    m_pending.pushTo(m_samples);
    m_pending.clear();
    m_samples.push(std::span(samples, count), toFloat);
}

template <typename T> quint32 AudioCollector::readLatest(T* out, quint32 count) {
    if (count == 0 || count > ac::k_chunkSize) {
        count = ac::k_chunkSize;
    }

    const std::span dest(out, count);
    const std::scoped_lock lock(m_samplesLock);

    // Pad the front with silence until the window has filled after a clear
    const auto available = static_cast<size_t>(std::min(m_samples.count(), static_cast<qsizetype>(count)));
    std::ranges::fill(dest.first(count - available), T(0));
    m_samples.copyLatest(dest.last(available), [](float sample) {
        return static_cast<T>(sample);
    });

    return count;
}

quint32 AudioCollector::readChunk(float* out, quint32 count) {
    return readLatest(out, count);
}

quint32 AudioCollector::readChunk(double* out, quint32 count) {
    return readLatest(out, count);
}

AudioCollector::AudioCollector(QObject* parent)
    : Service(parent)
    , m_samples(ac::k_chunkSize)
    , m_pending(ac::k_chunkSize)
    , m_discardPending(false) {}

AudioCollector::~AudioCollector() {
    AudioCollector::stop();
    if (m_stopping.joinable())
        m_stopping.join();
}

void AudioCollector::start() {
    if (m_thread.joinable()) {
        return;
    }

    clearBuffer();

    // Only one thread may write at a time, so the one before has to end first
    m_thread = std::jthread([this, before = std::move(m_stopping)](std::stop_token token) mutable {
        if (before.joinable())
            before.join();
        captureLoopback(token, this);
    });
}

void AudioCollector::stop() {
    if (m_thread.joinable()) {
        // Not waited for: opening the output takes a while, and the interface would stand still
        m_thread.request_stop();
        m_stopping = std::move(m_thread);
    }
}

} // namespace caelestia::shell::services
