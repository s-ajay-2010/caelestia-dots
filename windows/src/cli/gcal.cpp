#include "gcal.hpp"

#include <qcryptographichash.h>
#include <qdatetime.h>
#include <qdir.h>
#include <qeventloop.h>
#include <qjsonarray.h>
#include <qjsondocument.h>
#include <qjsonobject.h>
#include <qlockfile.h>
#include <qnetworkaccessmanager.h>
#include <qnetworkreply.h>
#include <qrandom.h>
#include <qsavefile.h>
#include <qtcpserver.h>
#include <qtcpsocket.h>
#include <qtimer.h>
#include <qurlquery.h>

#include <windows.h>
#include <dpapi.h>
#include <shellapi.h>

#include <algorithm>
#include <cstdio>
#include <map>

using namespace Qt::StringLiterals;

namespace {

const auto k_calendar = u"https://www.googleapis.com/calendar/v3"_s;
const auto k_tasks = u"https://tasks.googleapis.com/tasks/v1"_s;
const auto k_tokenUrl = u"https://oauth2.googleapis.com/token"_s;
const auto k_scopes = u"https://www.googleapis.com/auth/calendar.readonly " // Calendars and events
                      "https://www.googleapis.com/auth/calendar.events "    // Adding and deleting events
                      "https://www.googleapis.com/auth/tasks"_s;

/// Its text is for the user
struct Error {
    QString text;
};

using Fields = QList<std::pair<QString, QString>>;

QString home(const QString& path) {
    return qEnvironmentVariable("HOME") + path;
}

QByteArray encode(const Fields& fields) {
    QByteArrayList out;
    for (const auto& [name, value] : fields)
        out << QUrl::toPercentEncoding(name) + '=' + QUrl::toPercentEncoding(value);
    return out.join('&');
}

QString encoded(const QJsonValue& value) {
    return QString::fromLatin1(QUrl::toPercentEncoding(value.toString()));
}

/// Stands in for Google in test runs, which have a home folder of their own
QByteArray testServer() {
    return qEnvironmentVariableIsSet("CAELESTIA_HOME") ? qgetenv("CAELESTIA_TEST_GOOGLE") : QByteArray();
}

QJsonObject send(const QByteArray& method, QNetworkRequest request, const QByteArray& body = {}) {
    static QNetworkAccessManager s_network;
    if (const auto server = testServer(); !server.isEmpty())
        request.setUrl(QUrl::fromEncoded(server + request.url().toEncoded(QUrl::RemoveScheme | QUrl::RemoveAuthority)));
    request.setTransferTimeout(25000);
    auto* const reply = s_network.sendCustomRequest(request, method, body);
    QEventLoop loop;
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    loop.exec();
    reply->deleteLater();
    const auto answer = QJsonDocument::fromJson(reply->readAll()).object();
    const auto status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (status == 0)
        throw Error{ u"Couldn't reach Google"_s };
    if (status >= 400) {
        if (answer.value("error"_L1).toString() == u"invalid_grant")
            throw Error{ u"Google sign-in expired"_s };
        fprintf(stderr, "%s\n", QJsonDocument(answer).toJson().constData());
        throw Error{ u"Google API error %1"_s.arg(status) };
    }
    return answer;
}

QJsonObject post(const Fields& form) {
    QNetworkRequest request{ QUrl(k_tokenUrl) };
    request.setHeader(QNetworkRequest::ContentTypeHeader, u"application/x-www-form-urlencoded"_s);
    return send("POST", request, encode(form));
}

QJsonObject client() {
    QFile file(home(u"/.config/caelestia/gcal/client_secret.json"_s));
    if (!file.open(QIODevice::ReadOnly))
        throw Error{ u"Google Calendar isn't set up"_s };
    const auto data = QJsonDocument::fromJson(file.readAll()).object();
    const auto out = data.value(data.contains("installed"_L1) ? "installed"_L1 : "web"_L1).toObject();
    if (out.value("client_id"_L1).toString().isEmpty())
        throw Error{ u"client_secret.json is not an OAuth client"_s };
    return out;
}

/// Encrypts or decrypts with the key of this Windows user
QByteArray protect(const QByteArray& data, bool encrypt) {
    DATA_BLOB in{ static_cast<DWORD>(data.size()), reinterpret_cast<BYTE*>(const_cast<char*>(data.constData())) };
    DATA_BLOB out{};
    const auto ok = encrypt ? CryptProtectData(&in, L"Caelestia", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out)
                            : CryptUnprotectData(&in, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out);
    if (!ok)
        return {};
    const QByteArray result(reinterpret_cast<const char*>(out.pbData), static_cast<qsizetype>(out.cbData));
    LocalFree(out.pbData);
    return result;
}

class Token {
public:
    static void save(QJsonObject token) {
        token.insert("expires_at"_L1, QDateTime::currentSecsSinceEpoch() + token.value("expires_in"_L1).toInteger(3600) - 60);
        QDir().mkpath(home(u"/.local/state/caelestia"_s));
        QSaveFile file(path());
        const auto data = protect(QJsonDocument(token).toJson(QJsonDocument::Compact), true);
        if (data.isEmpty() || !file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit())
            throw Error{ u"Couldn't save the Google sign-in"_s };
    }

    /// Renewed when it is over
    static QByteArray access() {
        const auto app = client();
        QFile file(path());
        if (!file.open(QIODevice::ReadOnly))
            throw Error{ u"Not signed in to Google"_s };
        auto token = QJsonDocument::fromJson(protect(file.readAll(), false)).object();
        file.close();
        if (token.value("expires_at"_L1).toInteger() <= QDateTime::currentSecsSinceEpoch()) {
            const auto fresh = post({ { u"client_id"_s, app.value("client_id"_L1).toString() },
                { u"client_secret"_s, app.value("client_secret"_L1).toString() },
                { u"refresh_token"_s, token.value("refresh_token"_L1).toString() }, { u"grant_type"_s, u"refresh_token"_s } });
            for (auto it = fresh.begin(); it != fresh.end(); ++it)
                token.insert(it.key(), it.value());
            save(token);
        }
        return token.value("access_token"_L1).toString().toUtf8();
    }

private:
    static QString path() { return home(u"/.local/state/caelestia/gcal-token.dat"_s); }
};

QJsonObject api(const QByteArray& method, const QString& address, const Fields& params = {}, const QJsonObject& body = {}) {
    static const auto s_token = Token::access();
    QNetworkRequest request{ QUrl::fromEncoded(address.toUtf8() + (params.isEmpty() ? "" : '?' + encode(params))) };
    request.setRawHeader("Authorization", "Bearer " + s_token);
    request.setHeader(QNetworkRequest::ContentTypeHeader, u"application/json"_s);
    return send(method, request, body.isEmpty() ? QByteArray() : QJsonDocument(body).toJson(QJsonDocument::Compact));
}

QJsonArray list(const QString& address, const Fields& params = {}) {
    QJsonArray out;
    QString page;
    do {
        auto fields = params;
        if (!page.isEmpty())
            fields << std::pair(u"pageToken"_s, page);
        const auto answer = api("GET", address, fields);
        for (const auto& item : answer.value("items"_L1).toArray())
            out << item;
        page = answer.value("nextPageToken"_L1).toString();
    } while (!page.isEmpty());
    return out;
}

/// With the offset of the local time zone at that moment
QString stamp(const QDateTime& time) {
    return time.toOffsetFromUtc(time.offsetFromUtc()).toString(Qt::ISODate);
}

/// From last month to two months ahead, by day
std::map<QString, QList<QJsonObject>> fetch() {
    const auto today = QDate::currentDate();
    const auto first = QDate(today.year(), today.month(), 1);
    const auto start = first.addMonths(-1);
    const auto end = first.addMonths(3);
    std::map<QString, QList<QJsonObject>> days;
    const auto add = [&](const QDate& day, const QJsonObject& item) { days[day.toString(Qt::ISODate)] << item; };

    for (const auto& value : list(k_calendar + u"/users/me/calendarList"_s, { { u"minAccessRole"_s, u"reader"_s } })) {
        const auto calendar = value.toObject();
        if (!calendar.value("selected"_L1).toBool(true))
            continue;
        const auto role = calendar.value("accessRole"_L1).toString();
        for (const auto& found : list(k_calendar + u"/calendars/"_s + encoded(calendar.value("id"_L1)) + u"/events"_s,
                 { { u"timeMin"_s, stamp(start.startOfDay()) }, { u"timeMax"_s, stamp(end.startOfDay()) },
                     { u"singleEvents"_s, u"true"_s }, { u"orderBy"_s, u"startTime"_s }, { u"maxResults"_s, u"250"_s } })) {
            const auto event = found.toObject();
            if (event.value("status"_L1).toString() == u"cancelled")
                continue;
            QJsonObject item{ { u"kind"_s, u"event"_s }, { u"title"_s, event.value("summary"_L1).toString(u"(no title)"_s) },
                { u"calendar"_s, calendar.value("summary"_L1).toString() },
                { u"color"_s, calendar.value("backgroundColor"_L1).toString(u"#888888"_s) },
                { u"link"_s, event.value("htmlLink"_L1).toString() }, { u"id"_s, event.value("id"_L1) },
                { u"calId"_s, calendar.value("id"_L1) }, { u"canEdit"_s, role == u"owner" || role == u"writer" },
                { u"recurring"_s, event.contains("recurringEventId"_L1) } };
            const auto from = event.value("start"_L1).toObject();
            const auto to = event.value("end"_L1).toObject();
            if (from.contains("date"_L1)) {
                item.insert("allDay"_L1, true);
                const auto last = std::min(QDate::fromString(to.value("date"_L1).toString(), Qt::ISODate), end);
                for (auto day = std::max(QDate::fromString(from.value("date"_L1).toString(), Qt::ISODate), start); day < last;
                    day = day.addDays(1))
                    add(day, item);
            } else {
                const auto begins = QDateTime::fromString(from.value("dateTime"_L1).toString(), Qt::ISODate).toLocalTime();
                const auto ends = QDateTime::fromString(to.value("dateTime"_L1).toString(), Qt::ISODate).toLocalTime();
                const auto minutes = [](const QDateTime& time) { return time.time().hour() * 60 + time.time().minute(); };
                item.insert("allDay"_L1, false);
                item.insert("start"_L1, begins.toString(u"HH:mm"_s));
                item.insert("end"_L1, ends.toString(u"HH:mm"_s));
                item.insert("startMin"_L1, minutes(begins));
                item.insert("endMin"_L1, ends.date() == begins.date() ? minutes(ends) : 1440);
                add(begins.date(), item);
            }
        }
    }

    for (const auto& value : list(k_tasks + u"/users/@me/lists"_s)) {
        const auto tasks = value.toObject();
        for (const auto& found : list(k_tasks + u"/lists/"_s + encoded(tasks.value("id"_L1)) + u"/tasks"_s,
                 { { u"showCompleted"_s, u"true"_s }, { u"showHidden"_s, u"false"_s }, { u"maxResults"_s, u"100"_s } })) {
            const auto task = found.toObject();
            // Midnight UTC of the day it is due
            const auto day = QDate::fromString(task.value("due"_L1).toString().left(10), Qt::ISODate);
            if (!day.isValid() || day < start || day >= end)
                continue;
            const auto title = task.value("title"_L1).toString();
            add(day, { { u"kind"_s, u"task"_s }, { u"title"_s, title.isEmpty() ? u"(no title)"_s : title },
                         { u"calendar"_s, tasks.value("title"_L1).toString(u"Tasks"_s) },
                         { u"done"_s, task.value("status"_L1).toString() == u"completed" }, { u"allDay"_s, true },
                         { u"color"_s, QString() }, { u"link"_s, task.value("webViewLink"_L1).toString() },
                         { u"id"_s, task.value("id"_L1) }, { u"listId"_s, tasks.value("id"_L1) }, { u"canEdit"_s, true } });
        }
    }

    for (auto& [day, items] : days) {
        std::ranges::stable_sort(items, {}, [](const QJsonObject& item) {
            return std::tuple(!item.value("allDay"_L1).toBool(), item.value("startMin"_L1).toInt(),
                item.value("kind"_L1).toString() != u"task", item.value("title"_L1).toString().toLower());
        });
    }
    return days;
}

/// The shell waits for this file after everything it asks for, so it is written on errors too. The days stay then.
void write(const std::optional<QJsonObject>& days, const QString& error) {
    const auto path = home(u"/.cache/gcal.json"_s);
    QJsonObject out;
    if (QFile old(path); !days && old.open(QIODevice::ReadOnly))
        out = QJsonDocument::fromJson(old.readAll()).object();
    out.insert("days"_L1, days ? *days : out.value("days"_L1).toObject());
    out.insert("updated"_L1, QDateTime::currentDateTime().toString(u"yyyy-MM-ddTHH:mm"_s));
    out.insert("error"_L1, error.isEmpty() ? QJsonValue() : QJsonValue(error));
    QDir().mkpath(home(u"/.cache"_s));
    QSaveFile file(path);
    if (file.open(QIODevice::WriteOnly)) {
        file.write(QJsonDocument(out).toJson(QJsonDocument::Compact));
        file.commit();
    }
}

void sync() {
    QJsonObject days;
    for (const auto& [day, items] : fetch()) {
        QJsonArray array;
        for (const auto& item : items)
            array << item;
        days.insert(day, array);
    }
    write(days, {});
}

QString randomText(int words) {
    QByteArray data;
    for (int i = 0; i < words; ++i) {
        const auto word = QRandomGenerator::system()->generate64();
        data.append(reinterpret_cast<const char*>(&word), sizeof(word));
    }
    return QString::fromLatin1(data.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
}

void signIn() {
    const auto app = client();
    const auto verifier = randomText(6);
    const auto state = randomText(2);
    const auto challenge = QString::fromLatin1(QCryptographicHash::hash(verifier.toLatin1(), QCryptographicHash::Sha256)
                                                   .toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
    QString code;
    QString error = u"Nobody signed in within five minutes"_s;
    QEventLoop loop;
    QTcpServer server;
    if (!server.listen(QHostAddress::LocalHost))
        throw Error{ u"Couldn't wait for the sign-in"_s };
    QObject::connect(&server, &QTcpServer::newConnection, &loop, [&] {
        auto* const socket = server.nextPendingConnection();
        QObject::connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
        QObject::connect(socket, &QTcpSocket::readyRead, &loop, [&, socket] {
            if (!socket->canReadLine())
                return;
            // "GET /?state=…&code=… HTTP/1.1"
            const QUrlQuery query(QUrl::fromEncoded(socket->readLine().split(' ').value(1)));
            const bool ours = query.queryItemValue(u"state"_s) == state;
            socket->write("HTTP/1.1 200 OK\r\nContent-Type: text/html\r\nConnection: close\r\n\r\n");
            socket->write(ours ? "<h2>Done. You can close this tab.</h2>" : "<h2>Not the sign-in that was asked for.</h2>");
            socket->disconnectFromHost();
            if (!ours)
                return;
            code = query.queryItemValue(u"code"_s, QUrl::FullyDecoded);
            error = u"Google said: "_s + query.queryItemValue(u"error"_s, QUrl::FullyDecoded);
            QTimer::singleShot(300, &loop, &QEventLoop::quit); // Once the browser has the page
        });
    });

    const auto redirect = u"http://127.0.0.1:%1"_s.arg(server.serverPort());
    const auto address = u"https://accounts.google.com/o/oauth2/v2/auth?"_s +
                         QString::fromLatin1(encode({ { u"client_id"_s, app.value("client_id"_L1).toString() },
                             { u"redirect_uri"_s, redirect }, { u"response_type"_s, u"code"_s }, { u"scope"_s, k_scopes },
                             { u"code_challenge"_s, challenge }, { u"code_challenge_method"_s, u"S256"_s }, { u"state"_s, state },
                             { u"access_type"_s, u"offline"_s }, { u"prompt"_s, u"consent"_s } }));
    if (testServer().isEmpty())
        ShellExecuteW(nullptr, nullptr, reinterpret_cast<const wchar_t*>(address.utf16()), nullptr, nullptr, SW_SHOWNORMAL);
    printf("Sign in to Google in the browser. If it didn't open, visit:\n%s\n", address.toUtf8().constData());
    fflush(stdout);
    QTimer::singleShot(300000, &loop, &QEventLoop::quit);
    loop.exec();
    server.close();
    if (code.isEmpty())
        throw Error{ error };
    Token::save(post({ { u"client_id"_s, app.value("client_id"_L1).toString() },
        { u"client_secret"_s, app.value("client_secret"_L1).toString() }, { u"code"_s, code }, { u"code_verifier"_s, verifier },
        { u"grant_type"_s, u"authorization_code"_s }, { u"redirect_uri"_s, redirect } }));
    puts("Signed in");
}

void addEvent(const QStringList& args) {
    const auto day = QDate::fromString(args.value(0), Qt::ISODate);
    const auto from = QTime::fromString(args.value(2), u"H:mm"_s);
    const auto to = QTime::fromString(args.value(3), u"H:mm"_s);
    if (!day.isValid() || args.value(1).isEmpty() || (!args.value(2).isEmpty() && !from.isValid()) ||
        (!args.value(3).isEmpty() && !to.isValid()))
        throw Error{ u"Couldn't read the date or time"_s };
    QJsonObject start{ { u"date"_s, day.toString(Qt::ISODate) } };
    QJsonObject end{ { u"date"_s, day.addDays(1).toString(Qt::ISODate) } };
    if (from.isValid()) {
        const QDateTime begins(day, from);
        auto ends = to.isValid() ? QDateTime(day, to) : begins.addSecs(3600);
        if (ends <= begins) // Past midnight
            ends = ends.addDays(1);
        start = { { u"dateTime"_s, stamp(begins) } };
        end = { { u"dateTime"_s, stamp(ends) } };
    }
    api("POST", k_calendar + u"/calendars/primary/events"_s, {},
        { { u"summary"_s, args.value(1) }, { u"start"_s, start }, { u"end"_s, end } });
}

void addTask(const QStringList& args) {
    const auto day = QDate::fromString(args.value(0), Qt::ISODate);
    if (!day.isValid() || args.value(1).isEmpty())
        throw Error{ u"Couldn't read the date"_s };
    const auto lists = list(k_tasks + u"/users/@me/lists"_s);
    if (lists.isEmpty())
        throw Error{ u"There is no task list"_s };
    api("POST", k_tasks + u"/lists/"_s + encoded(lists.first().toObject().value("id"_L1)) + u"/tasks"_s, {},
        { { u"title"_s, args.value(1) }, { u"due"_s, day.toString(Qt::ISODate) + u"T00:00:00.000Z"_s } });
}

} // namespace

int gcal(const QStringList& args) {
    const auto verb = args.value(0, u"sync"_s);
    const auto rest = args.sliced(std::min<qsizetype>(1, args.size()));
    const QStringList verbs{ u"auth"_s, u"sync"_s, u"add-event"_s, u"add-task"_s, u"delete-event"_s, u"delete-task"_s };
    if (!verbs.contains(verb) || (verb.startsWith(u"delete") && rest.size() != 2)) {
        fputs("caelestia gcal auth | sync | add-event <date> <title> [from [to]] | add-task <date> <title>\n"
              "               | delete-event <calendar> <event> | delete-task <list> <task>\n", stderr);
        return 1;
    }
    try {
        if (verb == u"auth")
            signIn();
        // One at a time, or an older sync could bring back what was just deleted
        QDir().mkpath(home(u"/.cache"_s));
        QLockFile lock(home(u"/.cache/gcal.json.lock"_s));
        lock.setStaleLockTime(0);
        if (!lock.tryLock(120000))
            throw Error{ u"Another sync is still running"_s };
        if (verb == u"add-event")
            addEvent(rest);
        else if (verb == u"add-task")
            addTask(rest);
        else if (verb == u"delete-event")
            api("DELETE", k_calendar + u"/calendars/"_s + encoded(rest[0]) + u"/events/"_s + encoded(rest[1]));
        else if (verb == u"delete-task")
            api("DELETE", k_tasks + u"/lists/"_s + encoded(rest[0]) + u"/tasks/"_s + encoded(rest[1]));
        sync();
        return 0;
    } catch (const Error& error) {
        write({}, error.text);
        fputs((error.text + u'\n').toUtf8().constData(), stderr);
        return 1;
    }
}
