#include "browserhost.hpp"

#include <qcoreapplication.h>
#include <qfile.h>
#include <qhash.h>
#include <qjsondocument.h>
#include <qjsonobject.h>
#include <qlocalserver.h>
#include <qlocalsocket.h>
#include <qpointer.h>

#include <windows.h>
#include <tlhelp32.h>

#include <thread>

#include "browser.hpp"
#include "winutil.hpp"

using namespace Qt::StringLiterals;
using namespace caelestia;

namespace {

bool readAll(HANDLE file, char* data, DWORD size) {
    while (size > 0) {
        DWORD got = 0;
        if (!ReadFile(file, data, size, &got, nullptr) || got == 0)
            return false;
        data += got;
        size -= got;
    }
    return true;
}

/// Each message has its length in front, in four bytes
void send(const QJsonObject& message) {
    const auto json = QJsonDocument(message).toJson(QJsonDocument::Compact);
    const auto size = static_cast<quint32>(json.size());
    const auto data = QByteArray(reinterpret_cast<const char*>(&size), sizeof(size)) + json;
    DWORD written = 0;
    WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), data.constData(), static_cast<DWORD>(data.size()), &written, nullptr);
}

/// The browser, which may have started this through cmd.exe
DWORD browserProcess() {
    QHash<DWORD, std::pair<DWORD, QString>> processes;
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    for (BOOL ok = Process32FirstW(snapshot, &entry); ok; ok = Process32NextW(snapshot, &entry))
        processes.insert(entry.th32ProcessID, { entry.th32ParentProcessID, QString::fromWCharArray(entry.szExeFile).toLower() });
    CloseHandle(snapshot);
    auto id = processes.value(GetCurrentProcessId()).first;
    if (processes.value(id).second == u"cmd.exe")
        id = processes.value(id).first;
    return id;
}

} // namespace

int browserHost() {
    QHash<int, QPointer<QLocalSocket>> waiting;
    int lastId = 0;
    const auto browser = static_cast<qint64>(browserProcess());

    QLocalServer server;
    server.setSocketOptions(QLocalServer::UserAccessOption);
    if (!server.listen(win::pipeName(QString::fromLatin1(win::k_browserPipe))))
        return 1;
    QObject::connect(&server, &QLocalServer::newConnection, &server, [&] {
        while (auto* const socket = server.nextPendingConnection()) {
            QObject::connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
            QObject::connect(socket, &QLocalSocket::readyRead, socket, [&, socket] {
                while (socket->canReadLine()) {
                    auto request = QJsonDocument::fromJson(socket->readLine()).object();
                    const auto type = request.value("type"_L1).toString();
                    if (type == u"quit") {
                        QCoreApplication::quit();
                    } else if (type == u"open" || type == u"reviews") {
                        request.insert("id"_L1, ++lastId);
                        waiting.insert(lastId, socket);
                        send(request);
                    } else {
                        socket->disconnectFromServer();
                    }
                }
            });
        }
    });

    const auto receive = [&](const QByteArray& data) {
        auto answer = QJsonDocument::fromJson(data).object();
        const auto socket = waiting.take(answer.take("id"_L1).toInt());
        if (!socket)
            return;
        answer.insert("browser"_L1, browser);
        socket->write(QJsonDocument(answer).toJson(QJsonDocument::Compact) + '\n');
        socket->flush();
    };
    // Ends with the browser, which closes the pipe
    std::thread([&] {
        auto* const input = GetStdHandle(STD_INPUT_HANDLE);
        quint32 size = 0;
        while (readAll(input, reinterpret_cast<char*>(&size), sizeof(size)) && size < 64 * 1024 * 1024) {
            QByteArray data(size, Qt::Uninitialized);
            if (!readAll(input, data.data(), size))
                break;
            QMetaObject::invokeMethod(qApp, [&, data] { receive(data); }, Qt::QueuedConnection);
        }
        QMetaObject::invokeMethod(qApp, [] { QCoreApplication::quit(); }, Qt::QueuedConnection);
    }).detach();

    // The extension loads itself again if its files are newer
    QFile manifest(win::extensionDir() + u"/manifest.json"_s);
    if (manifest.open(QIODevice::ReadOnly))
        send({ { u"type"_s, u"hello"_s }, { u"version"_s, QJsonDocument::fromJson(manifest.readAll()).object().value("version"_L1) } });

    const int code = QCoreApplication::exec();
    // The thread still waits for the browser, and would outlive what it refers to
    TerminateProcess(GetCurrentProcess(), static_cast<UINT>(code));
    return code;
}
