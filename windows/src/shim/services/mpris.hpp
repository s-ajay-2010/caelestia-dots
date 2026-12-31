#pragma once

#include <qdatetime.h>
#include <qqmlintegration.h>
#include <qvariant.h>

#include <memory>

#include "model.hpp"
#include "value.hpp"

namespace qs::service::mpris {

namespace MprisPlaybackState {
Q_NAMESPACE
QML_ELEMENT
enum Enum : quint8 { Stopped = 0, Playing = 1, Paused = 2 };
Q_ENUM_NS(Enum)
} // namespace MprisPlaybackState

namespace MprisLoopState {
Q_NAMESPACE
QML_ELEMENT
enum Enum : quint8 { None = 0, Track = 1, Playlist = 2 };
Q_ENUM_NS(Enum)
} // namespace MprisLoopState

struct Session;

/// What a session looks like at one moment, read off the main thread.
struct PlayerState {
    QString title;
    QString artist;
    QString album;
    QString albumArtist;
    QString artUrl;
    MprisPlaybackState::Enum playback = MprisPlaybackState::Stopped;
    MprisLoopState::Enum loop = MprisLoopState::None;
    bool shuffle = false;
    bool canPlay = false;
    bool canPause = false;
    bool canToggle = false;
    bool canNext = false;
    bool canPrevious = false;
    bool canSeek = false;
    bool canLoop = false;
    bool canShuffle = false;
    qreal length = 0;
    qreal position = 0;
    qreal rate = 1;
    qint64 positionTime = 0;
};

class MprisPlayer : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("MprisPlayers can only be acquired from Mpris")
    QS_VALUE(bool, canControl, true)
    QS_VALUE(bool, canPlay, false)
    QS_VALUE(bool, canPause, false)
    QS_VALUE(bool, canTogglePlaying, false)
    QS_VALUE(bool, canSeek, false)
    QS_VALUE(bool, canGoNext, false)
    QS_VALUE(bool, canGoPrevious, false)
    QS_VALUE(bool, canQuit, false)
    QS_VALUE(bool, canRaise, true)
    QS_VALUE(bool, positionSupported, false)
    QS_VALUE(bool, lengthSupported, false)
    QS_VALUE(qreal, length, 0)
    QS_VALUE(QVariantMap, metadata, {})
    QS_VALUE(quint32, uniqueId, 0)
    QS_VALUE(QString, trackTitle, {})
    QS_VALUE(QString, trackArtist, {})
    QS_VALUE(QString, trackAlbum, {})
    QS_VALUE(QString, trackAlbumArtist, {})
    QS_VALUE(QString, trackArtUrl, {})
    QS_VALUE(bool, loopSupported, false)
    QS_VALUE(bool, shuffleSupported, false)
    Q_PROPERTY(QString identity READ identity CONSTANT)
    Q_PROPERTY(QString desktopEntry READ desktopEntry CONSTANT)
    Q_PROPERTY(QString dbusName READ dbusName CONSTANT)
    Q_PROPERTY(qreal position READ position WRITE setPosition NOTIFY positionChanged)
    Q_PROPERTY(qs::service::mpris::MprisPlaybackState::Enum playbackState READ playbackState NOTIFY playbackStateChanged)
    Q_PROPERTY(bool isPlaying READ isPlaying WRITE setPlaying NOTIFY isPlayingChanged)
    Q_PROPERTY(qs::service::mpris::MprisLoopState::Enum loopState READ loopState WRITE setLoopState NOTIFY loopStateChanged)
    Q_PROPERTY(bool shuffle READ shuffle WRITE setShuffle NOTIFY shuffleChanged)

public:
    MprisPlayer(std::shared_ptr<Session> session, const QString& appId, QObject* parent);

    [[nodiscard]] QString identity() const { return m_identity; }
    [[nodiscard]] QString desktopEntry() const { return m_desktopEntry; }
    [[nodiscard]] QString dbusName() const { return m_appId; }
    /// Moves on by itself while playing. Ask again to get the current one.
    [[nodiscard]] qreal position() const;
    void setPosition(qreal position);
    [[nodiscard]] MprisPlaybackState::Enum playbackState() const { return m_state.playback; }
    [[nodiscard]] bool isPlaying() const { return m_state.playback == MprisPlaybackState::Playing; }
    void setPlaying(bool playing);
    [[nodiscard]] MprisLoopState::Enum loopState() const { return m_state.loop; }
    void setLoopState(MprisLoopState::Enum state);
    [[nodiscard]] bool shuffle() const { return m_state.shuffle; }
    void setShuffle(bool shuffle);

    Q_INVOKABLE void raise();
    Q_INVOKABLE void quit() {}
    Q_INVOKABLE void next();
    Q_INVOKABLE void previous();
    Q_INVOKABLE void seek(qreal offset) { setPosition(position() + offset); }
    Q_INVOKABLE void play();
    Q_INVOKABLE void pause();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void togglePlaying();

    void apply(const PlayerState& state);

    const std::shared_ptr<Session> session;

signals:
    void trackChanged();
    void postTrackChanged();
    void positionChanged();
    void playbackStateChanged();
    void isPlayingChanged();
    void loopStateChanged();
    void shuffleChanged();

private:
    QString m_appId;
    QString m_identity;
    QString m_desktopEntry;
    PlayerState m_state;
};

/// Media players, from the same list as Windows' own media flyout.
class Mpris : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(UntypedObjectModel* players READ players CONSTANT)

public:
    explicit Mpris(QObject* parent = nullptr);
    [[nodiscard]] UntypedObjectModel* players() { return &m_players; }

private:
    /// Runs on the WinRT thread.
    void readSessions();
    void setSessions(const QList<std::shared_ptr<Session>>& sessions);

    ObjectModel<MprisPlayer> m_players{ this };
};

} // namespace qs::service::mpris
