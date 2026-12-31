#pragma once

#include <qqmlintegration.h>
#include <qvariant.h>

#include <memory>

#include "model.hpp"
#include "value.hpp"

namespace qs::service::pipewire {

/// What a node's volume controls: a device or the sound of one app.
class VolumeControl {
public:
    virtual ~VolumeControl() = default;
    virtual void setVolume(float volume) = 0;
    virtual void setMuted(bool muted) = 0;
};

class PwNodeAudio : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("PwNodeAudio cannot be created directly")
    Q_PROPERTY(bool muted READ muted WRITE setMuted NOTIFY mutedChanged)
    Q_PROPERTY(float volume READ volume WRITE setVolume NOTIFY volumesChanged)

public:
    using QObject::QObject;

    [[nodiscard]] bool muted() const { return m_muted; }
    void setMuted(bool muted);
    [[nodiscard]] float volume() const { return m_volume; }
    void setVolume(float volume);

    /// From Windows.
    void update(float volume, bool muted);

    std::unique_ptr<VolumeControl> control;

signals:
    void mutedChanged();
    void volumesChanged();

private:
    bool m_muted = false;
    float m_volume = 0;
};

class PwNode : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("PwNodes cannot be created directly")
    Q_PROPERTY(quint32 id MEMBER id CONSTANT)
    Q_PROPERTY(QString name MEMBER name CONSTANT)
    Q_PROPERTY(QString description MEMBER description CONSTANT)
    Q_PROPERTY(QString nickname MEMBER description CONSTANT)
    Q_PROPERTY(bool isSink MEMBER isSink CONSTANT)
    Q_PROPERTY(bool isStream MEMBER isStream CONSTANT)
    Q_PROPERTY(QVariantMap properties MEMBER properties CONSTANT)
    Q_PROPERTY(qs::service::pipewire::PwNodeAudio* audio READ audio CONSTANT)
    Q_PROPERTY(bool ready READ ready CONSTANT)

public:
    explicit PwNode(QObject* parent);
    [[nodiscard]] PwNodeAudio* audio() const { return m_audio; }
    [[nodiscard]] bool ready() const { return true; }

    quint32 id = 0;
    /// The endpoint or session id.
    QString name;
    QString description;
    bool isSink = false;
    bool isStream = false;
    QVariantMap properties;

private:
    PwNodeAudio* m_audio;
};

class AudioBackend;

/// Audio devices and apps, from Windows Core Audio.
class Pipewire : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(UntypedObjectModel* nodes READ nodes CONSTANT)
    Q_PROPERTY(bool ready READ ready CONSTANT)
    Q_PROPERTY(qs::service::pipewire::PwNode* defaultAudioSink READ sink NOTIFY defaultAudioSinkChanged)
    Q_PROPERTY(qs::service::pipewire::PwNode* defaultAudioSource READ source NOTIFY defaultAudioSourceChanged)
    Q_PROPERTY(qs::service::pipewire::PwNode* preferredDefaultAudioSink READ sink WRITE setDefault NOTIFY
            defaultAudioSinkChanged)
    Q_PROPERTY(qs::service::pipewire::PwNode* preferredDefaultAudioSource READ source WRITE setDefault NOTIFY
            defaultAudioSourceChanged)

public:
    explicit Pipewire(QObject* parent = nullptr);
    ~Pipewire() override;

    [[nodiscard]] UntypedObjectModel* nodes() { return &m_nodes; }
    [[nodiscard]] bool ready() const { return true; }
    [[nodiscard]] PwNode* sink() const { return m_sink; }
    [[nodiscard]] PwNode* source() const { return m_source; }
    void setDefault(PwNode* node);

signals:
    void defaultAudioSinkChanged();
    void defaultAudioSourceChanged();

private:
    friend class AudioBackend;
    void refresh();

    std::unique_ptr<AudioBackend> m_backend;
    ObjectModel<PwNode> m_nodes{ this };
    PwNode* m_sink = nullptr;
    PwNode* m_source = nullptr;
};

/// Nodes always have their volume here, so there is nothing to track.
class PwObjectTracker : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QList<QObject*> objects MEMBER m_objects NOTIFY objectsChanged)

public:
    using QObject::QObject;

signals:
    void objectsChanged();

private:
    QList<QObject*> m_objects;
};

} // namespace qs::service::pipewire
