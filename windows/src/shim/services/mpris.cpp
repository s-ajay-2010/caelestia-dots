#include "mpris.hpp"

#include <qcryptographichash.h>
#include <qdir.h>
#include <qfile.h>
#include <qpointer.h>

#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Media.h>
#include <winrt/Windows.Media.Control.h>
#include <winrt/Windows.Storage.Streams.h>

#include "desktopentry.hpp"
#include "winrtthread.hpp"

namespace qs::service::mpris {

using Qt::StringLiterals::operator""_s;
namespace control = winrt::Windows::Media::Control;
using Manager = control::GlobalSystemMediaTransportControlsSessionManager;
using winrt::Windows::Media::MediaPlaybackAutoRepeatMode;

struct Session {
    control::GlobalSystemMediaTransportControlsSession session{ nullptr };
    QString appId;
    winrt::event_token media{};
    winrt::event_token playback{};
    winrt::event_token timeline{};
};

namespace {

QString toQString(const winrt::hstring& text) {
    return QString::fromWCharArray(text.data(), static_cast<qsizetype>(text.size()));
}

/// Covers only come as a stream, so they go to a file named after their content.
QString saveCover(const winrt::Windows::Storage::Streams::IRandomAccessStreamReference& cover) {
    if (!cover)
        return {};
    using namespace winrt::Windows::Storage::Streams;
    const auto stream = cover.OpenReadAsync().get();
    const auto size = static_cast<uint32_t>(std::min<uint64_t>(stream.Size(), 16U << 20U));
    if (size == 0)
        return {};
    const auto buffer = stream.ReadAsync(Buffer(size), size, InputStreamOptions::None).get();
    const QByteArray data(reinterpret_cast<const char*>(buffer.data()), static_cast<qsizetype>(buffer.Length()));

    const auto dir = qEnvironmentVariable("XDG_CACHE_HOME") + u"/caelestia/covers"_s;
    QDir().mkpath(dir);
    const auto path =
        dir + u'/' + QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha1).toHex()) + u".img"_s;
    if (!QFile::exists(path)) {
        // Old covers have no further use
        const auto files = QDir(dir).entryInfoList(QDir::Files, QDir::Time);
        for (qsizetype i = 60; i < files.size(); ++i)
            QFile::remove(files[i].filePath());
        QFile file(path);
        if (!file.open(QFile::WriteOnly) || file.write(data) != data.size())
            return {};
    }
    return QUrl::fromLocalFile(path).toString();
}

PlayerState read(const Session& source, bool withMedia, const PlayerState& last) {
    auto state = last;
    if (withMedia) {
        const auto media = source.session.TryGetMediaPropertiesAsync().get();
        state.title = toQString(media.Title());
        state.artist = toQString(media.Artist());
        state.album = toQString(media.AlbumTitle());
        state.albumArtist = toQString(media.AlbumArtist());
        try {
            state.artUrl = saveCover(media.Thumbnail());
        } catch (const winrt::hresult_error&) {
            // Some players announce a cover before it can be read. Another event follows
            state.artUrl.clear();
        }
    }

    const auto info = source.session.GetPlaybackInfo();
    using Status = control::GlobalSystemMediaTransportControlsSessionPlaybackStatus;
    switch (info.PlaybackStatus()) {
    case Status::Playing:
        state.playback = MprisPlaybackState::Playing;
        break;
    case Status::Paused:
        state.playback = MprisPlaybackState::Paused;
        break;
    default:
        state.playback = MprisPlaybackState::Stopped;
    }
    const auto repeat = info.AutoRepeatMode();
    state.loop = !repeat                                                ? MprisLoopState::None
                 : repeat.Value() == MediaPlaybackAutoRepeatMode::Track ? MprisLoopState::Track
                 : repeat.Value() == MediaPlaybackAutoRepeatMode::List  ? MprisLoopState::Playlist
                                                                        : MprisLoopState::None;
    state.shuffle = info.IsShuffleActive() && info.IsShuffleActive().Value();
    state.rate = info.PlaybackRate() ? info.PlaybackRate().Value() : 1;
    if (state.rate <= 0)
        state.rate = 1;
    const auto controls = info.Controls();
    state.canPlay = controls.IsPlayEnabled();
    state.canPause = controls.IsPauseEnabled();
    state.canToggle = controls.IsPlayPauseToggleEnabled() || state.canPlay || state.canPause;
    state.canNext = controls.IsNextEnabled();
    state.canPrevious = controls.IsPreviousEnabled();
    state.canSeek = controls.IsPlaybackPositionEnabled();
    state.canLoop = controls.IsRepeatEnabled();
    state.canShuffle = controls.IsShuffleEnabled();

    const auto timeline = source.session.GetTimelineProperties();
    const auto seconds = [](auto span) { return std::chrono::duration<double>(span).count(); };
    state.length = seconds(timeline.EndTime() - timeline.StartTime());
    state.position = seconds(timeline.Position() - timeline.StartTime());
    const auto updated = winrt::clock::to_sys(timeline.LastUpdatedTime()).time_since_epoch();
    state.positionTime = std::chrono::duration_cast<std::chrono::milliseconds>(updated).count();
    return state;
}

} // namespace

MprisPlayer::MprisPlayer(std::shared_ptr<Session> source, const QString& appId, QObject* parent)
    : QObject(parent)
    , session(std::move(source))
    , m_appId(appId) {
    // Store apps end in "!App", others are often "Name.exe" or "Vendor.Name.Channel"
    auto name = appId.section(u'!', 0, 0).section(u'\\', -1);
    if (name.endsWith(u".exe", Qt::CaseInsensitive))
        name.chop(4);
    const auto* entry = DesktopEntries::heuristicLookup(appId);
    if (!entry)
        entry = DesktopEntries::heuristicLookup(name);
    m_identity = entry ? entry->property("name").toString() : name.section(u'_', 0, 0);
    m_desktopEntry = entry ? entry->property("id").toString() : appId;
}

void MprisPlayer::apply(const PlayerState& state) {
    const auto old = std::exchange(m_state, state);
    const bool newTrack = old.title != state.title || old.album != state.album;
    if (newTrack)
        emit trackChanged();

    update_canPlay(state.canPlay);
    update_canPause(state.canPause);
    update_canTogglePlaying(state.canToggle);
    update_canSeek(state.canSeek);
    update_canGoNext(state.canNext);
    update_canGoPrevious(state.canPrevious);
    update_loopSupported(state.canLoop);
    update_shuffleSupported(state.canShuffle);
    update_positionSupported(state.length > 0);
    update_lengthSupported(state.length > 0);
    update_length(state.length);
    update_trackTitle(state.title);
    update_trackArtist(state.artist);
    update_trackAlbum(state.album);
    update_trackAlbumArtist(state.albumArtist);
    update_trackArtUrl(state.artUrl);
    if (newTrack)
        update_uniqueId(uniqueId() + 1);
    update_metadata({ { u"xesam:title"_s, state.title }, { u"xesam:artist"_s, state.artist },
        { u"xesam:album"_s, state.album }, { u"mpris:artUrl"_s, state.artUrl }, { u"xesam:url"_s, QString() } });

    if (old.playback != state.playback) {
        emit playbackStateChanged();
        emit isPlayingChanged();
    }
    if (old.loop != state.loop)
        emit loopStateChanged();
    if (old.shuffle != state.shuffle)
        emit shuffleChanged();
    if (old.position != state.position || old.positionTime != state.positionTime)
        emit positionChanged();
    if (newTrack)
        emit postTrackChanged();
}

qreal MprisPlayer::position() const {
    auto position = m_state.position;
    if (isPlaying() && m_state.positionTime > 0)
        position += static_cast<qreal>(QDateTime::currentMSecsSinceEpoch() - m_state.positionTime) / 1000 * m_state.rate;
    return m_state.length > 0 ? std::clamp(position, 0.0, m_state.length) : std::max(position, 0.0);
}

void MprisPlayer::setPosition(qreal position) {
    if (!canSeek())
        return;
    position = std::clamp(position, 0.0, m_state.length);
    m_state.position = position;
    m_state.positionTime = QDateTime::currentMSecsSinceEpoch();
    emit positionChanged();
    onWinrtThread("Seeking", [source = session, position] {
        source->session.TryChangePlaybackPositionAsync(static_cast<int64_t>(position * 1e7)).get();
    });
}

void MprisPlayer::setPlaying(bool playing) {
    playing ? play() : pause();
}

void MprisPlayer::setLoopState(MprisLoopState::Enum state) {
    const auto mode = state == MprisLoopState::Track      ? MediaPlaybackAutoRepeatMode::Track
                      : state == MprisLoopState::Playlist ? MediaPlaybackAutoRepeatMode::List
                                                          : MediaPlaybackAutoRepeatMode::None;
    onWinrtThread("Changing repeat", [source = session, mode] {
        source->session.TryChangeAutoRepeatModeAsync(mode).get();
    });
}

void MprisPlayer::setShuffle(bool shuffle) {
    onWinrtThread("Changing shuffle", [source = session, shuffle] {
        source->session.TryChangeShuffleActiveAsync(shuffle).get();
    });
}

void MprisPlayer::raise() {
    if (auto* const entry = DesktopEntries::heuristicLookup(m_appId))
        QMetaObject::invokeMethod(entry, "execute");
}

void MprisPlayer::next() {
    onWinrtThread("Next track", [source = session] { source->session.TrySkipNextAsync().get(); });
}

void MprisPlayer::previous() {
    onWinrtThread("Previous track", [source = session] { source->session.TrySkipPreviousAsync().get(); });
}

void MprisPlayer::play() {
    onWinrtThread("Play", [source = session] { source->session.TryPlayAsync().get(); });
}

void MprisPlayer::pause() {
    onWinrtThread("Pause", [source = session] { source->session.TryPauseAsync().get(); });
}

void MprisPlayer::stop() {
    onWinrtThread("Stop", [source = session] { source->session.TryStopAsync().get(); });
}

void MprisPlayer::togglePlaying() {
    onWinrtThread("Play or pause", [source = session] { source->session.TryTogglePlayPauseAsync().get(); });
}

Mpris::Mpris(QObject* parent)
    : QObject(parent) {
    onWinrtThread("Reading media sessions", [this] { readSessions(); });
}

void Mpris::readSessions() {
    static Manager s_manager{ nullptr };
    static QList<std::shared_ptr<Session>> s_sessions;
    if (!s_manager) {
        s_manager = Manager::RequestAsync().get();
        s_manager.SessionsChanged([this](auto&&, auto&&) {
            onWinrtThread("Reading media sessions", [this] { readSessions(); });
        });
    }

    QList<std::shared_ptr<Session>> next;
    for (const auto& session : s_manager.GetSessions()) {
        const auto known = std::ranges::find_if(s_sessions, [&](const auto& item) { return item->session == session; });
        if (known != s_sessions.end()) {
            next << *known;
            continue;
        }
        auto item = std::make_shared<Session>();
        item->session = session;
        item->appId = toQString(session.SourceAppUserModelId());
        next << item;
    }
    for (const auto& item : std::as_const(s_sessions)) {
        if (next.contains(item))
            continue;
        item->session.MediaPropertiesChanged(item->media);
        item->session.PlaybackInfoChanged(item->playback);
        item->session.TimelinePropertiesChanged(item->timeline);
    }

    const auto refresh = [this](const std::weak_ptr<Session>& weak, bool withMedia) {
        onWinrtThread("Reading a media session", [this, weak, withMedia] {
            const auto item = weak.lock();
            if (!item)
                return;
            // Only touched on this thread
            static QHash<const Session*, PlayerState> s_states;
            s_states.removeIf([](auto entry) {
                return std::ranges::none_of(s_sessions, [&](const auto& known) { return known.get() == entry.key(); });
            });
            const auto state = read(*item, withMedia, s_states.value(item.get()));
            s_states[item.get()] = state;
            onMainThread(this, [this, item, state] {
                for (auto* const player : m_players.valueList()) {
                    if (player->session == item)
                        player->apply(state);
                }
            });
        });
    };
    const auto added = [&] {
        QList<std::shared_ptr<Session>> out;
        std::ranges::copy_if(next, std::back_inserter(out), [&](const auto& item) { return !s_sessions.contains(item); });
        return out;
    }();
    s_sessions = next;
    onMainThread(this, [this, next] { setSessions(next); });

    for (const auto& item : added) {
        const std::weak_ptr<Session> weak = item;
        item->media = item->session.MediaPropertiesChanged([refresh, weak](auto&&, auto&&) { refresh(weak, true); });
        item->playback = item->session.PlaybackInfoChanged([refresh, weak](auto&&, auto&&) { refresh(weak, false); });
        item->timeline =
            item->session.TimelinePropertiesChanged([refresh, weak](auto&&, auto&&) { refresh(weak, false); });
        refresh(weak, true);
    }
}

void Mpris::setSessions(const QList<std::shared_ptr<Session>>& sessions) {
    const auto old = m_players.valueList();
    QList<MprisPlayer*> next;
    for (const auto& item : sessions) {
        const auto it = std::ranges::find_if(old, [&](auto* player) { return player->session == item; });
        next << (it != old.end() ? *it : owned(new MprisPlayer(item, item->appId, this)));
    }
    m_players.diffUpdate(next);
    for (auto* const player : old) {
        if (!next.contains(player))
            player->deleteLater();
    }
}

} // namespace qs::service::mpris
