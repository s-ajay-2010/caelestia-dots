// Reads the tray menu of a program the way the shell does, without the shell:
//   ninja -C build tray-test && build/tray-test <window> <id> <message> <version> [text of an item ...]
// With texts it presses that item. QT_LOGGING_RULES=caelestia.traymenu.debug=true tells more
#include <qcoreapplication.h>
#include <qelapsedtimer.h>
#include <qtextstream.h>
#include <qtimer.h>

#include <windows.h>

#include "traymenu.hpp"

using namespace qs::service::sni;

static void print(const QList<TrayMenuItem>& items, int depth) {
    for (const auto& item : items) {
        QTextStream(stdout) << QString(depth * 4, u' ') << (item.separator ? QStringLiteral("---") : item.text) << (item.enabled ? "" : "  (off)")
                            << (item.checked ? "  (checked)" : "") << (item.submenu ? "  >" : "") << '\n';
        print(item.children, depth + 1);
    }
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    const auto args = app.arguments();
    TrayTarget target{ .window = args.value(1).toULongLong(nullptr, 16), .uid = args.value(2).toUInt(),
        .message = args.value(3).toUInt(nullptr, 16), .version = args.value(4).toUInt() };
    if (args.size() > 5) {
        traymenu::press(target, args.sliced(5), QList<int>(args.size() - 5, 0));
        QTimer::singleShot(4000, &app, &QCoreApplication::quit);
    } else {
        QElapsedTimer timer;
        timer.start();
        traymenu::read(target, &app, [&](bool ok, const QList<TrayMenuItem>& items, bool last) {
            QTextStream(stdout) << (last ? "all" : "first") << " after " << timer.elapsed() << " ms, " << (ok ? "ok" : "nothing") << '\n';
            if (last) {
                print(items, 1);
                QTimer::singleShot(300, &app, &QCoreApplication::quit);
            }
        });
    }
    return app.exec();
}
