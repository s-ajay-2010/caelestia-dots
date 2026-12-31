#include "browser.hpp"

#include <qdeadlinetimer.h>
#include <qdir.h>
#include <qfileinfo.h>
#include <qjsonarray.h>
#include <qjsondocument.h>
#include <qlocalsocket.h>
#include <qsavefile.h>

#include <windows.h>

#include "winutil.hpp"

namespace caelestia::win {

using Qt::StringLiterals::operator""_s;

std::optional<QJsonObject> askBrowser(const QJsonObject& request, int timeout) {
    QLocalSocket socket;
    socket.connectToServer(pipeName(QString::fromLatin1(k_browserPipe)));
    if (!socket.waitForConnected(1000))
        return {};
    socket.write(QJsonDocument(request).toJson(QJsonDocument::Compact) + '\n');
    QByteArray answer;
    const QDeadlineTimer deadline(timeout);
    while (!answer.contains('\n')) {
        if (deadline.hasExpired() || !socket.waitForReadyRead(static_cast<int>(deadline.remainingTime())))
            return {};
        answer += socket.readAll();
    }
    return QJsonDocument::fromJson(answer).object();
}

QString extensionDir() {
    return QDir::cleanPath(QFileInfo(cliPath()).absolutePath() + u"/../extension"_s);
}

bool registerBrowserHost() {
    const auto folder = qEnvironmentVariable("XDG_DATA_HOME") + u"/caelestia"_s;
    const auto path = folder + u"/browser-host.json"_s;
    const auto manifest = QJsonDocument(QJsonObject{
                                            { u"name"_s, u"caelestia.dashboard"_s },
                                            { u"description"_s, u"Caelestia shell"_s },
                                            { u"path"_s, QDir::toNativeSeparators(cliPath()) },
                                            { u"type"_s, u"stdio"_s },
                                            { u"allowed_origins"_s, QJsonArray{ QString::fromLatin1(k_extensionOrigin) } },
                                        })
                              .toJson();
    QDir().mkpath(folder);
    QFile old(path);
    if (!old.open(QIODevice::ReadOnly) || old.readAll() != manifest) {
        old.close();
        QSaveFile file(path);
        if (!file.open(QIODevice::WriteOnly) || file.write(manifest) != manifest.size() || !file.commit())
            return false;
    }
    // Brave looks where Chrome does
    bool ok = true;
    const auto native = QDir::toNativeSeparators(path);
    for (const auto* const key : { L"Software\\Google\\Chrome\\NativeMessagingHosts\\caelestia.dashboard",
             L"Software\\Chromium\\NativeMessagingHosts\\caelestia.dashboard" }) {
        ok &= RegSetKeyValueW(HKEY_CURRENT_USER, key, nullptr, REG_SZ, native.utf16(),
                  static_cast<DWORD>((native.size() + 1) * sizeof(wchar_t))) == ERROR_SUCCESS;
    }
    return ok;
}

} // namespace caelestia::win
