#include "reviews.hpp"

#include <qdatetime.h>
#include <qdir.h>
#include <qjsonarray.h>
#include <qjsondocument.h>
#include <qjsonobject.h>
#include <qlockfile.h>
#include <qsavefile.h>

#include <cstdio>

#include "browser.hpp"

using namespace Qt::StringLiterals;
using namespace caelestia;

int reviews(const QStringList& args) {
    QJsonObject request{ { u"type"_s, u"reviews"_s } };
    if (args.value(0) == u"site")
        request.insert("site"_L1, args.value(1));
    else if (!args.isEmpty())
        return fputs("caelestia reviews [site <name>]\n", stderr), 1;
    const auto answer = win::askBrowser(request, 90000);

    const auto folder = qEnvironmentVariable("HOME") + u"/.cache"_s;
    QDir().mkpath(folder);
    const auto path = folder + u"/ysws-reviews.json"_s;
    QLockFile lock(path + u".lock"_s);
    if (!lock.tryLock(10000))
        return 1;
    QJsonArray old;
    if (QFile file(path); file.open(QIODevice::ReadOnly))
        old = QJsonDocument::fromJson(file.readAll()).array();

    QJsonArray rows;
    if (!answer || !answer->value("sites"_L1).isArray()) {
        // The browser is closed. The last counts stay, marked as such
        for (const auto& value : std::as_const(old)) {
            auto row = value.toObject();
            row.insert("offline"_L1, true);
            rows << row;
        }
    } else {
        const auto sites = answer->value("sites"_L1).toArray();
        const auto now = QDateTime::currentMSecsSinceEpoch();
        const auto isNew = [&](const QString& site) {
            return std::ranges::any_of(sites, [&](const auto& it) { return it.toObject().value("site"_L1).toString() == site; });
        };
        for (const auto& value : std::as_const(old)) {
            auto row = value.toObject();
            row.remove("offline"_L1);
            if (!isNew(row.value("site"_L1).toString()))
                rows << row;
        }
        for (const auto& value : sites) {
            const auto result = value.toObject();
            const auto site = result.value("site"_L1).toString();
            for (const auto& fresh : result.value("rows"_L1).toArray()) {
                auto row = fresh.toObject();
                row.insert("time"_L1, now);
                rows << row;
            }
            const auto error = result.value("error"_L1);
            if (error.isUndefined())
                continue;
            // The last good numbers stay with it, for when it works again
            bool known = false;
            for (const auto& value : std::as_const(old)) {
                auto row = value.toObject();
                if (row.value("site"_L1).toString() != site || row.value("stages"_L1).toArray().isEmpty())
                    continue;
                known = true;
                row.remove("offline"_L1);
                row.insert("error"_L1, error);
                row.insert("stale"_L1, true);
                rows << row;
            }
            if (!known)
                rows << QJsonObject{ { u"site"_s, site }, { u"program"_s, site }, { u"key"_s, site + u'/' + site }, { u"pending"_s, -1 },
                    { u"stages"_s, QJsonArray() }, { u"error"_s, error }, { u"url"_s, result.value("url"_L1) } };
        }
    }

    const auto json = QJsonDocument(rows).toJson(QJsonDocument::Compact);
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(json) != json.size() || !file.commit())
        return 1;
    fputs((json + '\n').constData(), stdout);
    if (!answer)
        fputs("No browser with the Caelestia extension is running\n", stderr);
    return answer ? 0 : 1;
}
