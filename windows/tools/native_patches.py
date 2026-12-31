"""Edits applied to the staged copy of the upstream C++ sources."""


def apply(tree):
    lib(tree)
    shell(tree)


def drop(tree, *prefixes):
    for name in [n for n in tree.files if n.startswith(prefixes)]:
        del tree.files[name]


def lib(tree):
    drop(tree, "lib/src/theme/helper/", "lib/src/theme/gtk.cpp", "lib/src/theme/hypr.cpp",
         "lib/src/theme/chromium.cpp", "lib/src/screenshot/capture.", "lib/src/screenshot/image.")

    tree.patch("lib/src/utils/process.cpp",
        ('#include <qprocess.h>\n', '#include <qprocess.h>\n\n#include "winutil.hpp"\n'),
        ("proc.setUnixProcessParameters(QProcess::UnixProcessFlag::CloseFileDescriptors);", "win::hideConsole(proc);"))

    # The recorder is our own command line tool, stopped and paused through events
    tree.patch("lib/src/record/record.cpp",
        ("#include <csignal>\n", '#include "winutil.hpp"\n'),
        ('constexpr QStringView k_recorder = u"gpu-screen-recorder";', 'constexpr QStringView k_recorder = u"caelestia.exe";'))
    tree.cut("lib/src/record/record.cpp", "std::optional<qint64> startTicks(", "\n}\n",
        "std::optional<qint64> startTicks(qint64 pid) {\n"
        "    const auto start = win::processStart(pid);\n"
        "    return start < 0 ? std::nullopt : std::optional(start);\n}\n")
    tree.patch("lib/src/record/record.cpp",
        ("if (::kill(static_cast<pid_t>(pid), sig) == 0)", "if (win::signalRecorder(pid, sig == 2 /* SIGINT */))"),
        ("bool signal(qint64 pid, int sig)", "bool signal(qint64 pid, int sig)"),
        ("utils::execDetached(k_recorder.toString(), arguments(options), &pid)",
         'utils::execDetached(win::cliPath(), QStringList{ u"record-host"_s } + arguments(options), &pid)'))

    tree.patch("lib/src/ipc/protocol.cpp",
        ('#include "caelestia/config/paths.hpp"\n', '#include "caelestia/config/paths.hpp"\n#include "winutil.hpp"\n'),
        ('return config::ConfigPaths::runtimeDir() + "/shell.sock"_L1;',
         'return win::pipeName(QStringLiteral("caelestia-shell"));'))

    tree.patch("lib/src/theme/util.cpp",
        ("#include <csignal>\n", ""),
        ("    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);",
         '    return QDir::fromNativeSeparators(qEnvironmentVariable("APPDATA"));'))
    tree.cut("lib/src/theme/util.cpp", "void signalProcess(", "\n}\n",
        "void signalProcess(const QString&, int) {}\n")
    tree.patch("lib/src/theme/files.cpp", ("#include <csignal>\n", '#include "winutil.hpp"\n'))

    # Windows Terminal has a colour scheme file instead of ptys to write to
    tree.patch("lib/src/theme/terminal.cpp",
        ("#include <fcntl.h>\n#include <unistd.h>\n", '#include "terminalscheme.hpp"\n'))
    tree.cut("lib/src/theme/terminal.cpp", "void writeToPty(", "\n}\n", "")
    tree.cut("lib/src/theme/terminal.cpp", "    const auto data = seqs.toUtf8();", "\n}\n",
        "    const auto& c = m_scheme.colours;\n"
        "    win::setTerminalScheme({ c.term0, c.term1, c.term2, c.term3, c.term4, c.term5, c.term6, c.term7, c.term8,\n"
        "                               c.term9, c.term10, c.term11, c.term12, c.term13, c.term14, c.term15 },\n"
        "        c.surface, c.onSurface, c.secondary);\n}\n")

    # Only the targets that exist on Windows, and only for apps that are installed
    tree.cut("lib/src/theme/theme.cpp", "        Target{ .name = u\"hypr\"", "    };\n",
        '        Target{ .name = u"discord", .apply = &Theme::applyDiscord },\n'
        '        Target{ .name = u"spicetify", .apply = &Theme::applySpicetify },\n'
        '        Target{ .name = u"zed", .apply = &Theme::applyZed },\n'
        "    };\n")
    tree.patch("lib/src/theme/theme.cpp",
        ("        if (!cfg.targetEnabled(target.name))\n            continue;\n",
         "        if (!cfg.targetEnabled(target.name))\n            continue;\n"
         '        if (target.name != u"terminal" && !targetInstalled(target.name))\n            continue;\n'),
        ("QString defaultIconTheme(scheme::Mode mode) {",
         "bool targetInstalled(QStringView name) {\n"
         "    const QDir dir(configDir());\n"
         '    if (name != u"discord")\n        return dir.exists(name.toString());\n'
         '    return dir.exists(u"Vencord"_s) || dir.exists(u"Equicord"_s) || dir.exists(u"vesktop"_s) ||\n'
         '           dir.exists(u"equibop"_s) || dir.exists(u"BetterDiscord"_s) || dir.exists(u"legcord"_s);\n}\n\n'
         "QString defaultIconTheme(scheme::Mode mode) {"),
        ('process.start(u"sh"_s, { u"-c"_s, hook });',
         'process.start(u"pwsh"_s, { u"-NoProfile"_s, u"-Command"_s, hook });'))

    tree.patch("lib/src/wallpaper/wallpaper.cpp",
        ("return QStringLiteral(CAELESTIA_DEFAULT_WALLPAPER);",
         'return qEnvironmentVariable("CAELESTIA_DEFAULT_WALLPAPER");'))


def shell(tree):
    drop(tree, "shell/CMakeLists.plugin.txt")

    # Direct3D needs the HLSL variants
    for name in ("Blobs", "Components", "Shaders"):
        tree.patch(f"shell/{name}/CMakeLists.txt", ("OPTIMIZED NOHLSL NOMSL", "OPTIMIZED"))

    tree.patch("shell/Services/CMakeLists.txt",
        ("        Qt::DBus\n", ""),
        ("        PkgConfig::Pipewire\n", ""),
        ("        PkgConfig::Cava\n", "        caelestia-cava\n"),
        ("        Sensors::Sensors\n", "        caelestia-win\n"))

    # The family's real name. Fontconfig finds it without the spaces, Windows does not
    tree.patch("shell/Config/appearanceconfig.hpp", *[
        (f'FONT_STYLE({style}, u"GoogleSansFlex"_s,', f'FONT_STYLE({style}, u"Google Sans Flex"_s,')
        for style in ("Headline", "Title", "Body", "Label")])

    # Linux's default hinting. Every line is up to a pixel shorter with that of Windows
    tree.patch("shell/Config/font.cpp",
        ("    font.setItalic(italic);\n", "    font.setItalic(italic);\n    font.setHintingPreference(QFont::PreferVerticalHinting);\n"),
        ("        f.setFamily(m_font->clock());\n",
         "        f.setFamily(m_font->clock());\n    f.setHintingPreference(QFont::PreferVerticalHinting);\n"))

    # There is no wl-copy to run
    tree.cut("shell/Components/imageexporter.cpp", "    auto* const proc = new QProcess(this);", "    proc->closeWriteChannel();\n",
        """    auto* const data = new QMimeData;
    data->setImageData(image);
    data->setData(u"image/png"_s, png);
    QGuiApplication::clipboard()->setMimeData(data);
    screenshot::cache(image).then(this, [this](const QString& path) {
        if (path.isEmpty())
            emit copyFailed();
        else
            emit copied(path);
    });
""")
    tree.patch("shell/Components/imageexporter.cpp",
        ("#include <qprocess.h>\n", "#include <qclipboard.h>\n#include <qguiapplication.h>\n#include <qmimedata.h>\n"))

    # Direct3D only takes whole 4x4 blocks
    tree.patch("shell/Multimedia/ktxencoder.cpp",
        ("    const auto image = source.convertToFormat(QImage::Format_RGBA8888_Premultiplied);\n",
         "    const QSize whole(std::max((source.width() + 2) / 4 * 4, 4), std::max((source.height() + 2) / 4 * 4, 4));\n"
         "    const auto image = (source.size() == whole ? source\n"
         "                                               : source.scaled(whole, Qt::IgnoreAspectRatio, Qt::SmoothTransformation))\n"
         "                           .convertToFormat(QImage::Format_RGBA8888_Premultiplied);\n"))

    # Drive paths parse as URLs with a one-letter scheme
    tree.patch("shell/cutils.cpp",
        ("#include <caelestia/utils/components.hpp>\n", '#include <caelestia/utils/components.hpp>\n\n#include "winutil.hpp"\n'))
    for fn, args in (("saveItem(\n    QQuickItem* target, const QUrl& path, const QRect& rect, const QJSValue& onSaved, const QJSValue& onFailed) {\n", ["path"]),
                     ("copyFile(const QUrl& source, const QUrl& target, bool overwrite) {\n", ["source", "target"]),
                     ("deleteFile(const QUrl& path) {\n", ["path"]),
                     ("toLocalFile(const QUrl& url) {\n", ["url"])):
        body = fn
        for arg in args:
            body = body.replace(f"const QUrl& {arg}", f"const QUrl& {arg}Arg")
        body += "".join(f"    const auto {arg} = caelestia::win::localUrl({arg}Arg);\n" for arg in args)
        tree.patch("shell/cutils.cpp", (fn, body))

    for name in ("visualsource", "visualanalyser"):
        path = f"shell/Multimedia/{name}.cpp"
        tree.patch(path,
            (f'#include "{name}.hpp"\n', f'#include "{name}.hpp"\n\n#include "winutil.hpp"\n'),
            ("QUrl(m_source)", "win::localUrl(m_source)"))

    tree.patch("shell/Models/notifdata.cpp",
        ('#include "notifdata.hpp"\n', '#include "notifdata.hpp"\n\n#include <qfileinfo.h>\n'), ("if (!path.startsWith(u'/'))", "if (!QFileInfo(path).isAbsolute())"))

    tree.patch("shell/Services/gpu.cpp",
        ('#include "sensorslib.hpp"\n', '#include "sensorslib.hpp"\n#include "winutil.hpp"\n'),
        ("    const NameSource& src = nameSources().at(static_cast<std::size_t>(index));\n",
         "    const NameSource& src = nameSources().at(static_cast<std::size_t>(index));\n"
         "    if (index >= k_firstGenericSource) {\n"
         "        QMetaObject::invokeMethod(this, [this, index, generation] {\n"
         "            finishNameSource(index, generation, cleanName(win::gpuName()));\n"
         "        }, Qt::QueuedConnection);\n"
         "        return;\n    }\n"))
    tree.cut("shell/Services/gpu.cpp", "QStringList gpuBusyFiles() {", "\n}\n",
        "QStringList gpuBusyFiles() {\n"
        '    return { u"/sys/class/drm/card0/device/gpu_busy_percent"_s };\n}\n')

    tree.patch("shell/Services/storage.cpp",
        ("#include <sys/stat.h>\n#include <sys/sysmacros.h>\n", '#include "winutil.hpp"\n'),
        ('v.rootPath() == u"/"', "v.isRoot()"),
        ("const auto device = v.device();", "const auto device = v.rootPath().toLocal8Bit();"))
    tree.cut("shell/Services/storage.cpp", "namespace {\n", "} // namespace\n", "")
    tree.cut("shell/Services/storage.cpp", "QStringList Storage::resolveToPhysicalDisks(", "\n}\n",
        "QStringList Storage::resolveToPhysicalDisks(const QString& devicePath) {\n"
        "    const auto disk = win::physicalDisk(devicePath);\n"
        "    return disk.isEmpty() ? QStringList() : QStringList{ disk };\n}\n")

    # Closed panels keep their contents, which must not keep anything running
    tree.patch("shell/Services/serviceref.hpp",
        ("private:\n    QPointer<Service> m_service;\n",
         "private:\n    /// Uses the service only while the item this belongs to can be seen\n    void update();\n\n"
         "    QPointer<Service> m_service;\n    QPointer<Service> m_used;\n    bool m_watching = false;\n"))
    tree.patch("shell/Services/serviceref.cpp",
        ('#include "service.hpp"\n', '#include "service.hpp"\n\n#include <qquickitem.h>\n'),
        ("    , m_service(service) {\n    if (m_service) {\n        m_service->ref(this);\n    }\n}\n",
         "    , m_service(service) {\n    update();\n}\n"),
        ("    if (m_service) {\n        m_service->unref(this);\n    }\n\n    m_service = service;\n    emit serviceChanged();\n\n"
         "    if (m_service) {\n        m_service->ref(this);\n    }\n}\n",
         "    m_service = service;\n    emit serviceChanged();\n    update();\n}\n\n"
         "void ServiceRef::update() {\n    const auto* const item = qobject_cast<QQuickItem*>(parent());\n"
         "    if (item && !m_watching) {\n        m_watching = true;\n"
         "        connect(item, &QQuickItem::visibleChanged, this, &ServiceRef::update);\n    }\n"
         "    auto* const wanted = !item || item->isVisible() ? m_service.get() : nullptr;\n"
         "    if (wanted == m_used) {\n        return;\n    }\n"
         "    if (m_used) {\n        m_used->unref(this);\n    }\n    m_used = wanted;\n"
         "    if (m_used) {\n        m_used->ref(this);\n    }\n}\n"))
