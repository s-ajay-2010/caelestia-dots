#include "pipewire.hpp"

#include <qcoreapplication.h>
#include <qfileinfo.h>
#include <qloggingcategory.h>
#include <qpointer.h>
#include <qtimer.h>

#include <initguid.h>
#include <windows.h>
#include <audiopolicy.h>
#include <endpointvolume.h>
#include <mmdeviceapi.h>
#include <propsys.h>
#include <functiondiscoverykeys_devpkey.h>
#include <wrl/client.h>

#include "desktopentry.hpp"

Q_LOGGING_CATEGORY(lcAudio, "caelestia.audio", QtInfoMsg)

using Microsoft::WRL::ComPtr;
using Qt::StringLiterals::operator""_s;

namespace {

/// Marks our own changes, so that they are not reported back to us mid-drag.
constexpr GUID k_context = { 0x6b1f0c52, 0x90c5, 0x4f0e, { 0x9c, 0x11, 0x5d, 0x0e, 0x5e, 0x3c, 0x8a, 0x21 } };

/// The interface behind "set as default device". It is not documented, but has not changed since Windows 7.
struct IPolicyConfig : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetMixFormat(PCWSTR, WAVEFORMATEX**) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetDeviceFormat(PCWSTR, INT, WAVEFORMATEX**) = 0;
    virtual HRESULT STDMETHODCALLTYPE ResetDeviceFormat(PCWSTR) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetDeviceFormat(PCWSTR, WAVEFORMATEX*, WAVEFORMATEX*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetProcessingPeriod(PCWSTR, INT, PINT64, PINT64) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetProcessingPeriod(PCWSTR, PINT64) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetShareMode(PCWSTR, void*) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetShareMode(PCWSTR, void*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetPropertyValue(PCWSTR, const PROPERTYKEY&, PROPVARIANT*) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetPropertyValue(PCWSTR, const PROPERTYKEY&, PROPVARIANT*) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetDefaultEndpoint(PCWSTR, ERole) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetEndpointVisibility(PCWSTR, INT) = 0;
};
constexpr GUID k_policyConfigIid = { 0xf8679f50, 0x850a, 0x41cf, { 0x9c, 0x72, 0x43, 0x0f, 0x29, 0x02, 0x90, 0xc8 } };
constexpr GUID k_policyConfigClass = { 0x870af99c, 0x171d, 0x4f9e, { 0xaf, 0x0d, 0xe6, 0x3d, 0xf4, 0x0c, 0x2b, 0xc9 } };

template <typename Interface> class Callback : public Interface {
public:
    virtual ~Callback() = default;
    ULONG STDMETHODCALLTYPE AddRef() override { return static_cast<ULONG>(InterlockedIncrement(&m_refs)); }
    ULONG STDMETHODCALLTYPE Release() override {
        const auto refs = InterlockedDecrement(&m_refs);
        if (refs == 0)
            delete this;
        return static_cast<ULONG>(refs);
    }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** out) override {
        if (iid != __uuidof(IUnknown) && iid != __uuidof(Interface)) {
            *out = nullptr;
            return E_NOINTERFACE;
        }
        *out = static_cast<Interface*>(this);
        AddRef();
        return S_OK;
    }

private:
    LONG m_refs = 1;
};

/// Callbacks come from threads of the audio service.
template <typename T, typename F> void post(const QPointer<T>& target, F&& work) {
    QMetaObject::invokeMethod(
        qApp,
        [target, work = std::forward<F>(work)] {
            if (target)
                work(target.data());
        },
        Qt::QueuedConnection);
}

QString takeString(LPWSTR text) {
    const auto out = QString::fromWCharArray(text);
    CoTaskMemFree(text);
    return out;
}

QString deviceId(IMMDevice* device) {
    LPWSTR id = nullptr;
    return device && SUCCEEDED(device->GetId(&id)) ? takeString(id) : QString();
}

} // namespace

namespace qs::service::pipewire {

namespace {

class EndpointEvents : public Callback<IAudioEndpointVolumeCallback> {
public:
    explicit EndpointEvents(PwNodeAudio* audio)
        : m_audio(audio) {}
    HRESULT STDMETHODCALLTYPE OnNotify(PAUDIO_VOLUME_NOTIFICATION_DATA data) override {
        post(m_audio, [volume = data->fMasterVolume, muted = data->bMuted != FALSE](
                          PwNodeAudio* audio) { audio->update(volume, muted); });
        return S_OK;
    }

private:
    QPointer<PwNodeAudio> m_audio;
};

class EndpointControl : public VolumeControl {
public:
    EndpointControl(ComPtr<IAudioEndpointVolume> volume, PwNodeAudio* audio)
        : m_volume(std::move(volume)) {
        m_events.Attach(new EndpointEvents(audio));
        m_volume->RegisterControlChangeNotify(m_events.Get());
        float level = 0;
        BOOL muted = FALSE;
        m_volume->GetMasterVolumeLevelScalar(&level);
        m_volume->GetMute(&muted);
        audio->update(level, muted);
    }
    ~EndpointControl() override { m_volume->UnregisterControlChangeNotify(m_events.Get()); }
    void setVolume(float volume) override { m_volume->SetMasterVolumeLevelScalar(volume, &k_context); }
    void setMuted(bool muted) override { m_volume->SetMute(muted, &k_context); }

private:
    ComPtr<IAudioEndpointVolume> m_volume;
    ComPtr<EndpointEvents> m_events;
};

class SessionEvents : public Callback<IAudioSessionEvents> {
public:
    SessionEvents(PwNodeAudio* audio, std::function<void()> changed)
        : m_audio(audio)
        , m_changed(std::move(changed)) {}
    HRESULT STDMETHODCALLTYPE OnSimpleVolumeChanged(float volume, BOOL muted, LPCGUID) override {
        post(m_audio, [volume, muted = muted != FALSE](PwNodeAudio* audio) { audio->update(volume, muted); });
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnStateChanged(AudioSessionState) override {
        m_changed();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnSessionDisconnected(AudioSessionDisconnectReason) override {
        m_changed();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnDisplayNameChanged(LPCWSTR, LPCGUID) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnIconPathChanged(LPCWSTR, LPCGUID) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnChannelVolumeChanged(DWORD, float*, DWORD, LPCGUID) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnGroupingParamChanged(LPCGUID, LPCGUID) override { return S_OK; }

private:
    QPointer<PwNodeAudio> m_audio;
    std::function<void()> m_changed;
};

class SessionControl : public VolumeControl {
public:
    SessionControl(ComPtr<IAudioSessionControl2> session, PwNodeAudio* audio, std::function<void()> changed)
        : m_session(std::move(session)) {
        m_session.As(&m_volume);
        m_events.Attach(new SessionEvents(audio, std::move(changed)));
        m_session->RegisterAudioSessionNotification(m_events.Get());
        float level = 0;
        BOOL muted = FALSE;
        if (m_volume) {
            m_volume->GetMasterVolume(&level);
            m_volume->GetMute(&muted);
        }
        audio->update(level, muted);
    }
    ~SessionControl() override { m_session->UnregisterAudioSessionNotification(m_events.Get()); }
    void setVolume(float volume) override {
        if (m_volume)
            m_volume->SetMasterVolume(volume, &k_context);
    }
    void setMuted(bool muted) override {
        if (m_volume)
            m_volume->SetMute(muted, &k_context);
    }

private:
    ComPtr<IAudioSessionControl2> m_session;
    ComPtr<ISimpleAudioVolume> m_volume;
    ComPtr<SessionEvents> m_events;
};

} // namespace

/// The parts of Pipewire that need Windows' headers.
class AudioBackend {
public:
    explicit AudioBackend(Pipewire* service);
    ~AudioBackend();

    [[nodiscard]] QList<PwNode*> collect(const QList<PwNode*>& current);
    [[nodiscard]] QString defaultId(EDataFlow flow) const;
    void setDefault(const QString& id);

private:
    void addDevices(EDataFlow flow, const QList<PwNode*>& current, QList<PwNode*>& out);
    void addSessions(const QList<PwNode*>& current, QList<PwNode*>& out);
    [[nodiscard]] std::function<void()> refresher() const;

    class DeviceEvents : public Callback<IMMNotificationClient> {
    public:
        explicit DeviceEvents(std::function<void()> changed)
            : m_changed(std::move(changed)) {}
        HRESULT STDMETHODCALLTYPE OnDeviceStateChanged(LPCWSTR, DWORD) override { return changed(); }
        HRESULT STDMETHODCALLTYPE OnDeviceAdded(LPCWSTR) override { return changed(); }
        HRESULT STDMETHODCALLTYPE OnDeviceRemoved(LPCWSTR) override { return changed(); }
        HRESULT STDMETHODCALLTYPE OnDefaultDeviceChanged(EDataFlow, ERole, LPCWSTR) override { return changed(); }
        HRESULT STDMETHODCALLTYPE OnPropertyValueChanged(LPCWSTR, const PROPERTYKEY) override { return S_OK; }

    private:
        HRESULT changed() {
            m_changed();
            return S_OK;
        }
        std::function<void()> m_changed;
    };

    class NewSessions : public Callback<IAudioSessionNotification> {
    public:
        explicit NewSessions(std::function<void()> changed)
            : m_changed(std::move(changed)) {}
        HRESULT STDMETHODCALLTYPE OnSessionCreated(IAudioSessionControl*) override {
            m_changed();
            return S_OK;
        }

    private:
        std::function<void()> m_changed;
    };

    Pipewire* m_service;
    QTimer m_refresh;
    quint32 m_nextId = 1;
    ComPtr<IMMDeviceEnumerator> m_enumerator;
    ComPtr<DeviceEvents> m_events;
    ComPtr<IAudioSessionManager2> m_sessions;
    ComPtr<NewSessions> m_newSessions;
    QString m_sessionDevice;
};

AudioBackend::AudioBackend(Pipewire* service)
    : m_service(service) {
    // Several events arrive for one change
    m_refresh.setSingleShot(true);
    m_refresh.setInterval(60);
    QObject::connect(&m_refresh, &QTimer::timeout, service, &Pipewire::refresh);

    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&m_enumerator)))) {
        qCWarning(lcAudio) << "Core Audio is not available";
        return;
    }
    m_events.Attach(new DeviceEvents(refresher()));
    m_enumerator->RegisterEndpointNotificationCallback(m_events.Get());
}

AudioBackend::~AudioBackend() {
    if (m_enumerator)
        m_enumerator->UnregisterEndpointNotificationCallback(m_events.Get());
    if (m_sessions)
        m_sessions->UnregisterSessionNotification(m_newSessions.Get());
}

std::function<void()> AudioBackend::refresher() const {
    return [timer = QPointer<QTimer>(const_cast<QTimer*>(&m_refresh))] {
        post(timer, [](QTimer* refresh) { refresh->start(); });
    };
}

QString AudioBackend::defaultId(EDataFlow flow) const {
    ComPtr<IMMDevice> device;
    return m_enumerator && SUCCEEDED(m_enumerator->GetDefaultAudioEndpoint(flow, eMultimedia, &device))
               ? deviceId(device.Get())
               : QString();
}

void AudioBackend::setDefault(const QString& id) {
    ComPtr<IPolicyConfig> policy;
    if (FAILED(CoCreateInstance(k_policyConfigClass, nullptr, CLSCTX_ALL, k_policyConfigIid,
            reinterpret_cast<void**>(policy.GetAddressOf())))) {
        qCWarning(lcAudio) << "Could not change the default device";
        return;
    }
    for (const auto role : { eConsole, eMultimedia, eCommunications })
        policy->SetDefaultEndpoint(reinterpret_cast<PCWSTR>(id.utf16()), role);
}

QList<PwNode*> AudioBackend::collect(const QList<PwNode*>& current) {
    QList<PwNode*> out;
    if (!m_enumerator)
        return out;
    addDevices(eRender, current, out);
    addDevices(eCapture, current, out);
    addSessions(current, out);
    return out;
}

void AudioBackend::addDevices(EDataFlow flow, const QList<PwNode*>& current, QList<PwNode*>& out) {
    ComPtr<IMMDeviceCollection> devices;
    UINT count = 0;
    if (FAILED(m_enumerator->EnumAudioEndpoints(flow, DEVICE_STATE_ACTIVE, &devices)) ||
        FAILED(devices->GetCount(&count)))
        return;
    for (UINT i = 0; i < count; ++i) {
        ComPtr<IMMDevice> device;
        if (FAILED(devices->Item(i, &device)))
            continue;
        const auto id = deviceId(device.Get());
        if (const auto it = std::ranges::find_if(current, [&](auto* node) { return !node->isStream && node->name == id; });
            it != current.end()) {
            out << *it;
            continue;
        }

        ComPtr<IAudioEndpointVolume> volume;
        if (FAILED(device->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr,
                reinterpret_cast<void**>(volume.GetAddressOf()))))
            continue;
        auto* const node = owned(new PwNode(m_service));
        node->id = m_nextId++;
        node->name = id;
        node->isSink = flow == eRender;
        ComPtr<IPropertyStore> properties;
        PROPVARIANT value;
        PropVariantInit(&value);
        if (SUCCEEDED(device->OpenPropertyStore(STGM_READ, &properties)) &&
            SUCCEEDED(properties->GetValue(PKEY_Device_FriendlyName, &value)) && value.vt == VT_LPWSTR)
            node->description = QString::fromWCharArray(value.pwszVal);
        PropVariantClear(&value);
        node->audio()->control = std::make_unique<EndpointControl>(std::move(volume), node->audio());
        out << node;
    }
}

void AudioBackend::addSessions(const QList<PwNode*>& current, QList<PwNode*>& out) {
    ComPtr<IMMDevice> device;
    if (FAILED(m_enumerator->GetDefaultAudioEndpoint(eRender, eMultimedia, &device)))
        return;
    if (const auto id = deviceId(device.Get()); id != m_sessionDevice) {
        if (m_sessions)
            m_sessions->UnregisterSessionNotification(m_newSessions.Get());
        m_sessions.Reset();
        m_sessionDevice = id;
        if (FAILED(device->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL, nullptr,
                reinterpret_cast<void**>(m_sessions.GetAddressOf()))))
            return;
        m_newSessions.Attach(new NewSessions(refresher()));
        m_sessions->RegisterSessionNotification(m_newSessions.Get());
    }
    // Getting the list is also what starts the notifications above
    ComPtr<IAudioSessionEnumerator> sessions;
    int count = 0;
    if (!m_sessions || FAILED(m_sessions->GetSessionEnumerator(&sessions)) || FAILED(sessions->GetCount(&count)))
        return;

    for (int i = 0; i < count; ++i) {
        ComPtr<IAudioSessionControl> control;
        ComPtr<IAudioSessionControl2> session;
        AudioSessionState state = AudioSessionStateExpired;
        if (FAILED(sessions->GetSession(i, &control)) || FAILED(control.As(&session)) ||
            FAILED(session->GetState(&state)) || state == AudioSessionStateExpired || session->IsSystemSoundsSession() == S_OK)
            continue;
        LPWSTR raw = nullptr;
        if (FAILED(session->GetSessionInstanceIdentifier(&raw)))
            continue;
        const auto id = takeString(raw);
        if (const auto it = std::ranges::find_if(current, [&](auto* node) { return node->isStream && node->name == id; });
            it != current.end()) {
            out << *it;
            continue;
        }

        DWORD pid = 0;
        session->GetProcessId(&pid);
        QString path;
        if (auto* const process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid)) {
            wchar_t buffer[MAX_PATH * 4];
            DWORD size = std::size(buffer);
            if (QueryFullProcessImageNameW(process, 0, buffer, &size))
                path = QString::fromWCharArray(buffer, static_cast<qsizetype>(size));
            CloseHandle(process);
        }
        const auto binary = QFileInfo(path).completeBaseName();
        const auto* const entry = binary.isEmpty() ? nullptr : DesktopEntries::heuristicLookup(binary);

        auto* const node = owned(new PwNode(m_service));
        node->id = m_nextId++;
        node->name = id;
        node->isStream = true;
        node->isSink = true;
        node->description = entry ? entry->property("name").toString() : binary;
        node->properties = {
            { u"application.name"_s, node->description },
            { u"application.process.binary"_s, binary },
            { u"application.process.id"_s, static_cast<uint>(pid) },
        };
        node->audio()->control = std::make_unique<SessionControl>(std::move(session), node->audio(), refresher());
        out << node;
    }
}

void PwNodeAudio::setMuted(bool muted) {
    if (muted == m_muted)
        return;
    update(m_volume, muted);
    if (control)
        control->setMuted(muted);
}

void PwNodeAudio::setVolume(float volume) {
    volume = std::clamp(volume, 0.0F, 1.0F);
    if (qFuzzyCompare(volume + 1, m_volume + 1))
        return;
    update(volume, m_muted);
    if (control)
        control->setVolume(volume);
}

void PwNodeAudio::update(float volume, bool muted) {
    // Windows rounds to what the device can do, which would make a dragged slider jitter
    if (std::abs(volume - m_volume) > 0.001F || (volume == 0) != (m_volume == 0)) {
        m_volume = volume;
        emit volumesChanged();
    }
    if (muted != m_muted) {
        m_muted = muted;
        emit mutedChanged();
    }
}

PwNode::PwNode(QObject* parent)
    : QObject(parent)
    , m_audio(owned(new PwNodeAudio(this))) {}

Pipewire::Pipewire(QObject* parent)
    : QObject(parent)
    , m_backend(std::make_unique<AudioBackend>(this)) {
    refresh();
}

Pipewire::~Pipewire() = default;

void Pipewire::refresh() {
    const auto old = m_nodes.valueList();
    const auto next = m_backend->collect(old);

    const auto byId = [&](const QString& id) -> PwNode* {
        for (auto* const node : next) {
            if (!node->isStream && node->name == id)
                return node;
        }
        return nullptr;
    };
    auto* const sink = byId(m_backend->defaultId(eRender));
    auto* const source = byId(m_backend->defaultId(eCapture));
    const bool sinkChanged = std::exchange(m_sink, sink) != sink;
    const bool sourceChanged = std::exchange(m_source, source) != source;

    m_nodes.diffUpdate(next);
    if (sinkChanged)
        emit defaultAudioSinkChanged();
    if (sourceChanged)
        emit defaultAudioSourceChanged();
    for (auto* const node : old) {
        if (!next.contains(node))
            node->deleteLater();
    }
}

void Pipewire::setDefault(PwNode* node) {
    if (node && !node->isStream)
        m_backend->setDefault(node->name);
}

} // namespace qs::service::pipewire
