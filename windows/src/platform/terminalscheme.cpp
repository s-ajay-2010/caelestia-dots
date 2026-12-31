#include "terminalscheme.hpp"

#include <qdir.h>
#include <qfile.h>
#include <qregularexpression.h>
#include <qsavefile.h>

namespace caelestia::win {

using Qt::StringLiterals::operator""_s;

void setTerminalScheme(
    const QList<QColor>& palette, const QColor& background, const QColor& foreground, const QColor& cursor) {
    static const QStringList k_names = { u"black"_s, u"red"_s, u"green"_s, u"yellow"_s, u"blue"_s, u"purple"_s,
        u"cyan"_s, u"white"_s, u"brightBlack"_s, u"brightRed"_s, u"brightGreen"_s, u"brightYellow"_s, u"brightBlue"_s,
        u"brightPurple"_s, u"brightCyan"_s, u"brightWhite"_s };

    QStringList lines{
        u"\"name\": \"Caelestia\""_s,
        u"\"background\": \"%1\""_s.arg(background.name()),
        u"\"foreground\": \"%1\""_s.arg(foreground.name()),
        u"\"cursorColor\": \"%1\""_s.arg(cursor.name()),
        u"\"selectionBackground\": \"%1\""_s.arg(cursor.name()),
    };
    for (qsizetype i = 0; i < std::min(k_names.size(), palette.size()); ++i)
        lines << u"\"%1\": \"%2\""_s.arg(k_names[i], palette[i].name());
    const auto scheme = u"{\n            "_s + lines.join(u",\n            "_s) + u"\n        }"_s;

    const QDir packages(QDir::fromNativeSeparators(qEnvironmentVariable("LOCALAPPDATA")) + u"/Packages"_s);
    const auto dirs = packages.entryList({ u"Microsoft.WindowsTerminal*"_s }, QDir::Dirs);
    for (const auto& dir : dirs) {
        const auto path = packages.filePath(dir + u"/LocalState/settings.json"_s);
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const auto text = QString::fromUtf8(file.readAll());
        file.close();

        // Swapped as text, which keeps the comments and layout of the rest of the file
        static const QRegularExpression k_scheme(u"\\{[^{}]*\"name\"\\s*:\\s*\"Caelestia\"[^{}]*\"black\"[^{}]*\\}|"
                                                 "\\{[^{}]*\"black\"[^{}]*\"name\"\\s*:\\s*\"Caelestia\"[^{}]*\\}"_s);
        const auto match = k_scheme.match(text);
        if (!match.hasMatch() || match.captured() == scheme)
            continue;
        const auto updated = text.left(match.capturedStart()) + scheme + text.sliced(match.capturedEnd());
        QSaveFile out(path);
        if (out.open(QIODevice::WriteOnly)) {
            out.write(updated.toUtf8());
            out.commit();
        }
    }
}

} // namespace caelestia::win
