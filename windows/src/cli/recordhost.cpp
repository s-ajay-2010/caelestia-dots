#include "recordhost.hpp"

#include <qcoreapplication.h>
#include <qdir.h>
#include <qfile.h>
#include <qfileinfo.h>
#include <qguiapplication.h>
#include <qprocess.h>
#include <qrect.h>
#include <qregularexpression.h>
#include <qscreen.h>
#include <qstandardpaths.h>
#include <qthread.h>

#include <windows.h>
#include <audioclient.h>
#include <mmdeviceapi.h>
#include <wrl/client.h>

#include <atomic>
#include <cstdio>

#include "winutil.hpp"

using Microsoft::WRL::ComPtr;
using namespace Qt::StringLiterals;

namespace {

/// What the default output plays, as 32-bit float stereo at 48 kHz, written to a pipe.
class Loopback : public QThread {
public:
    explicit Loopback(HANDLE pipe)
        : m_pipe(pipe) {}
    ~Loopback() override {
        m_stop = true;
        wait();
    }

protected:
    void run() override {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        OVERLAPPED wait{};
        wait.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        bool connected = ConnectNamedPipe(m_pipe, &wait) || GetLastError() == ERROR_PIPE_CONNECTED;
        while (!connected && !m_stop)
            connected = WaitForSingleObject(wait.hEvent, 100) == WAIT_OBJECT_0;
        if (connected)
            capture();
        CancelIo(m_pipe);
        CloseHandle(wait.hEvent);
        CloseHandle(m_pipe);
        CoUninitialize();
    }

private:
    bool write(const void* data, qsizetype size) {
        DWORD written = 0;
        OVERLAPPED wait{};
        wait.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        bool ok = WriteFile(m_pipe, data, static_cast<DWORD>(size), nullptr, &wait) || GetLastError() == ERROR_IO_PENDING;
        while (ok && !m_stop && WaitForSingleObject(wait.hEvent, 100) == WAIT_TIMEOUT) {}
        if (m_stop)
            CancelIo(m_pipe);
        ok = ok && GetOverlappedResult(m_pipe, &wait, &written, TRUE);
        CloseHandle(wait.hEvent);
        return ok;
    }

    void capture() {
        ComPtr<IMMDeviceEnumerator> devices;
        ComPtr<IMMDevice> device;
        ComPtr<IAudioClient> client;
        ComPtr<IAudioCaptureClient> source;
        WAVEFORMATEX format{};
        format.wFormatTag = WAVE_FORMAT_IEEE_FLOAT;
        format.nChannels = 2;
        format.nSamplesPerSec = 48000;
        format.wBitsPerSample = 32;
        format.nBlockAlign = 8;
        format.nAvgBytesPerSec = 48000 * 8;
        const bool ok =
            SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&devices))) &&
            SUCCEEDED(devices->GetDefaultAudioEndpoint(eRender, eConsole, &device)) &&
            SUCCEEDED(device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, &client)) &&
            SUCCEEDED(client->Initialize(AUDCLNT_SHAREMODE_SHARED,
                AUDCLNT_STREAMFLAGS_LOOPBACK | AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY,
                2000000, 0, &format, nullptr)) &&
            SUCCEEDED(client->GetService(IID_PPV_ARGS(&source))) && SUCCEEDED(client->Start());

        // Loopback is silent, as in no data at all, while nothing plays. The gaps are filled
        // from the clock, else the sound would run ahead of the picture
        LARGE_INTEGER frequency;
        LARGE_INTEGER start;
        QueryPerformanceFrequency(&frequency);
        QueryPerformanceCounter(&start);
        qint64 frames = 0;
        const QByteArray silence(qsizetype(48000) * 8 / 10, 0);
        while (!m_stop) {
            Sleep(10);
            UINT32 waiting = 0;
            while (ok && SUCCEEDED(source->GetNextPacketSize(&waiting)) && waiting > 0) {
                BYTE* data = nullptr;
                UINT32 count = 0;
                DWORD flags = 0;
                if (FAILED(source->GetBuffer(&data, &count, &flags, nullptr, nullptr)))
                    break;
                const QByteArray quiet(flags & AUDCLNT_BUFFERFLAGS_SILENT ? qsizetype(count) * 8 : 0, 0);
                const bool written = write(quiet.isEmpty() ? reinterpret_cast<const char*>(data) : quiet.constData(), qsizetype(count) * 8);
                source->ReleaseBuffer(count);
                frames += count;
                if (!written)
                    return;
            }
            LARGE_INTEGER now;
            QueryPerformanceCounter(&now);
            const auto due = (now.QuadPart - start.QuadPart) * 48000 / frequency.QuadPart;
            while (due - frames > 48000 / 5) {
                if (!write(silence.constData(), silence.size()))
                    return;
                frames += silence.size() / 8;
            }
        }
        if (client)
            client->Stop();
    }

    HANDLE m_pipe;
    std::atomic_bool m_stop = false;
};

struct Target {
    int output = 0;
    QRect area; // within the output, empty for all of it
};

/// DXGI numbers the outputs in the order Windows lists them.
Target findTarget(const QString& monitor, const QString& region) {
    struct Monitor {
        QString name;
        QRect area;
    };
    QList<Monitor> monitors;
    EnumDisplayMonitors(
        nullptr, nullptr,
        [](HMONITOR handle, HDC, LPRECT, LPARAM context) -> BOOL {
            MONITORINFOEXW info{};
            info.cbSize = sizeof(info);
            GetMonitorInfoW(handle, &info);
            const auto& r = info.rcMonitor;
            reinterpret_cast<QList<Monitor>*>(context)->append({ caelestia::win::connectorName(QString::fromWCharArray(info.szDevice)),
                QRect(r.left, r.top, r.right - r.left, r.bottom - r.top) });
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&monitors));

    static const QRegularExpression k_region(u"^(\\d+)x(\\d+)([+-]\\d+)([+-]\\d+)$"_s);
    const auto match = k_region.match(region);
    if (match.hasMatch()) {
        const QRect area(match.captured(3).toInt(), match.captured(4).toInt(), match.captured(1).toInt(), match.captured(2).toInt());
        for (int i = 0; i < monitors.size(); ++i) {
            if (monitors[i].area.contains(area.center()))
                return { i, area.intersected(monitors[i].area).translated(-monitors[i].area.topLeft()) };
        }
    }
    for (int i = 0; i < monitors.size(); ++i) {
        if (monitors[i].name == monitor)
            return { i, {} };
    }
    return {};
}

QString findFfmpeg() {
    const auto own = QCoreApplication::applicationDirPath() + u"/ffmpeg.exe"_s;
    return QFile::exists(own) ? own : QStandardPaths::findExecutable(u"ffmpeg"_s);
}

/// One uninterrupted stretch of a recording.
class Segment {
public:
    Segment(const QString& file, const Target& target, int fps, bool audio, bool hardware)
        : m_file(file) {
        auto grab = u"ddagrab=output_idx=%1:framerate=%2:draw_mouse=1"_s.arg(target.output).arg(fps);
        if (!target.area.isEmpty()) {
            // Encoders need even sizes
            grab += u":offset_x=%1:offset_y=%2:video_size=%3x%4"_s.arg(target.area.x()).arg(target.area.y())
                        .arg(target.area.width() & ~1).arg(target.area.height() & ~1);
        }
        QStringList args{ u"-hide_banner"_s, u"-loglevel"_s, u"error"_s, u"-nostats"_s, u"-y"_s };
        if (hardware)
            args << u"-init_hw_device"_s << u"d3d11va=dx"_s << u"-filter_hw_device"_s << u"dx"_s;
        if (audio) {
            const auto name = u"\\\\.\\pipe\\"_s + QFileInfo(file).completeBaseName() + u"-sound"_s;
            HANDLE pipe = CreateNamedPipeW(reinterpret_cast<LPCWSTR>(name.utf16()),
                PIPE_ACCESS_OUTBOUND | FILE_FLAG_OVERLAPPED | FILE_FLAG_FIRST_PIPE_INSTANCE,
                PIPE_TYPE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS, 1, 1 << 20, 0, 0, nullptr);
            m_sound = std::make_unique<Loopback>(pipe);
            args << u"-f"_s << u"f32le"_s << u"-ar"_s << u"48000"_s << u"-ac"_s
                 << u"2"_s << u"-i"_s << name;
        }
        if (hardware)
            args << u"-filter_complex"_s << grab + u",hwmap=derive_device=qsv,format=qsv[v]"_s << u"-map"_s << u"[v]"_s
                 << u"-c:v"_s << u"h264_qsv"_s << u"-global_quality"_s << u"22"_s;
        else
            args << u"-filter_complex"_s << grab + u",hwdownload,format=bgra,format=yuv420p[v]"_s << u"-map"_s << u"[v]"_s
                 << u"-c:v"_s << u"libx264"_s << u"-preset"_s << u"veryfast"_s << u"-crf"_s << u"21"_s;
        if (audio)
            args << u"-map"_s << u"0:a"_s << u"-c:a"_s << u"aac"_s << u"-b:a"_s << u"192k"_s;
        args << file;

        m_process.setProcessChannelMode(QProcess::ForwardedChannels);
        m_process.setCreateProcessArgumentsModifier(
            [](QProcess::CreateProcessArguments* create) { create->flags |= CREATE_NO_WINDOW; });
        m_process.start(findFfmpeg(), args);
        m_started = m_process.waitForStarted(5000);
        if (m_sound)
            m_sound->start();
    }

    /// False if the encoder gave up, usually because this PC does not have it.
    bool alive(int waitMs) { return m_started && !m_process.waitForFinished(waitMs); }

    bool finish() {
        // The key that ends a recording in FFmpeg's terminal
        m_process.write("q");
        m_process.waitForBytesWritten(1000);
        m_sound.reset();
        if (!m_process.waitForFinished(15000)) {
            m_process.kill();
            m_process.waitForFinished();
        }
        return QFileInfo(m_file).size() > 0;
    }

    [[nodiscard]] const QString& file() const { return m_file; }

private:
    QString m_file;
    QProcess m_process;
    std::unique_ptr<Loopback> m_sound;
    bool m_started = false;
};

bool join(const QStringList& parts, const QString& output) {
    if (parts.isEmpty())
        return false;
    QFile::remove(output);
    if (parts.size() == 1)
        return QFile::rename(parts.first(), output);
    QFile list(output + u".txt"_s);
    if (!list.open(QFile::WriteOnly))
        return false;
    for (const auto& part : parts)
        list.write("file '" + QFileInfo(part).fileName().replace(u'\'', u"'\\''"_s).toUtf8() + "'\n");
    list.close();
    QProcess process;
    process.start(findFfmpeg(), { u"-hide_banner"_s, u"-loglevel"_s, u"error"_s, u"-y"_s, u"-f"_s, u"concat"_s, u"-safe"_s,
                                    u"0"_s, u"-i"_s, list.fileName(), u"-c"_s, u"copy"_s, output });
    const bool ok = process.waitForFinished(120000) && process.exitCode() == 0;
    list.remove();
    if (ok) {
        for (const auto& part : parts)
            QFile::remove(part);
    }
    return ok;
}

} // namespace

int recordHost(const QStringList& args) {
    const auto value = [&](const QString& name) {
        const auto i = args.indexOf(name);
        return i < 0 ? QString() : args.value(i + 1);
    };
    const auto output = value(u"-o"_s);
    if (output.isEmpty() || findFfmpeg().isEmpty()) {
        fputs(output.isEmpty() ? "No output file\n" : "ffmpeg.exe is missing\n", stderr);
        return 1;
    }
    const auto pid = QCoreApplication::applicationPid();
    HANDLE events[2];
    for (int i = 0; i < 2; ++i) {
        events[i] = CreateEventW(nullptr, FALSE, FALSE,
            reinterpret_cast<LPCWSTR>(caelestia::win::recorderEvent(pid, i == 0).utf16()));
    }
    const auto target = findTarget(value(u"-w"_s), value(u"-region"_s));
    const int fps = std::max(value(u"-f"_s).toInt(), 0) > 0 ? value(u"-f"_s).toInt() : 60;
    const bool audio = !value(u"-a"_s).isEmpty();
    const QFileInfo info(output);
    static bool s_hardware = true;
    QStringList parts;
    const auto begin = [&] {
        const auto file = u"%1/%2.part%3.mp4"_s.arg(info.path(), info.completeBaseName()).arg(parts.size() + 1);
        auto segment = std::make_unique<Segment>(file, target, fps, audio, s_hardware);
        if (s_hardware && !segment->alive(700)) {
            s_hardware = false;
            segment = nullptr;
            segment = std::make_unique<Segment>(file, target, fps, audio, false);
        }
        return segment;
    };
    const auto end = [&](std::unique_ptr<Segment>& segment) {
        if (segment && segment->finish())
            parts << segment->file();
        segment = nullptr;
    };

    auto segment = begin();
    while (true) {
        const auto signal = WaitForMultipleObjects(2, events, FALSE, 1000);
        if (signal == WAIT_OBJECT_0)
            break;
        if (signal == WAIT_OBJECT_0 + 1) {
            if (segment)
                end(segment);
            else
                segment = begin();
        } else if (segment && !segment->alive(0)) {
            fputs("The recorder stopped by itself\n", stderr);
            break;
        }
    }
    end(segment);
    return join(parts, output) ? 0 : 1;
}
