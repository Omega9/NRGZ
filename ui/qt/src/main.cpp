#include "mainwindow.h"
#include "device.h"

#include <QApplication>
#include <QColor>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QFont>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QPalette>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QStringList>
#include <QStyleFactory>
#include <QThread>
#include <QTimer>
#include <QVector>

#include <atomic>
#include <csignal>
#include <cstdio>

namespace {

QString globalStyleSheet() {
    return QStringLiteral(R"(
QToolTip { background: #0a141d; color: #e8f1f8; border: 1px solid #3a5872; padding: 4px 7px; }
QMessageBox { background: #12202c; }
QMessageBox QLabel { color: #e8f1f8; }
QMessageBox QPushButton { min-height: 24px; padding: 0 10px; border-radius: 4px; border: 1px solid #3a5872; background: #1b2f40; color: #dce8f2; }
)");
}

const char *kPointerName = "nrgz-state-path.txt";
volatile std::sig_atomic_t gStopRequested = 0;

void handleStopSignal(int) {
    gStopRequested = 1;
}

void printLine(const QString &text) {
    const QByteArray data = text.toUtf8();
    std::fwrite(data.constData(), 1, static_cast<size_t>(data.size()), stdout);
    std::fputc('\n', stdout);
    std::fflush(stdout);
}

void printErr(const QString &text) {
    const QByteArray data = text.toUtf8();
    std::fwrite(data.constData(), 1, static_cast<size_t>(data.size()), stderr);
    std::fputc('\n', stderr);
    std::fflush(stderr);
}

QString usageText() {
    return QStringLiteral(
        "Usage:\n"
        "  nobody-rocks-guitar-zero [--port PORT] [--screenshot FILE]   open the panel\n"
        "  nobody-rocks-guitar-zero --dump-tuning [--port PORT]         print tuning JSON\n"
        "\n"
        "Bridge / script modes (same actions as bridge/nrgz_bridge.py):\n"
        "  --print-config          show resolved config, state and pointer paths\n"
        "  --set NOTES             write six notes to the state file, e.g. \"40 45 50 55 59 64\"\n"
        "  --once                  read the guitar once and write the state file\n"
        "  --watch                 poll the guitar and update the state file on change\n"
        "\n"
        "Options:\n"
        "  --state FILE            state file path (default: temp dir, or config state_file)\n"
        "  --config FILE           bridge config file (key = value)\n"
        "  --match TEXT            MIDI port name substring (default: \"you rock\")\n"
        "  --port PORT             ALSA CLIENT:PORT on Linux, or RtMidi index/name\n"
        "  --nrgz-port PORT        alias for --port\n"
        "  --interval SECONDS      --watch poll interval (default: 1 s)\n"
        "  --quiet                 suppress informational output\n"
        "  --provider auto|qt      compatibility key; only the built-in qt reader is available\n"
        "  --help, -h              show this help and exit");
}

QString expandUser(QString path) {
    if (path == QLatin1String("~")) return QDir::homePath();
    if (path.startsWith(QLatin1String("~/")) || path.startsWith(QLatin1String("~\\"))) {
        return QDir::homePath() + path.mid(1);
    }
    return path;
}

QString userConfigDir() {
    const QString overrideDir = qEnvironmentVariable("NRGZ_CONFIG_DIR");
    if (!overrideDir.isEmpty()) return expandUser(overrideDir);
#if defined(Q_OS_WIN)
    QString base = qEnvironmentVariable("APPDATA");
    if (base.isEmpty()) base = QDir::homePath() + QStringLiteral("/AppData/Roaming");
    return base + QStringLiteral("/Omega9/NRGZ");
#elif defined(Q_OS_MACOS)
    return QDir::homePath() + QStringLiteral("/Library/Application Support/Omega9/NRGZ");
#else
    QString base = qEnvironmentVariable("XDG_CONFIG_HOME");
    if (base.isEmpty()) base = QDir::homePath() + QStringLiteral("/.config");
    return base + QStringLiteral("/Omega9/NRGZ");
#endif
}

QString defaultConfigPath() {
    const QString overridePath = qEnvironmentVariable("NRGZ_CONFIG");
    if (!overridePath.isEmpty()) return expandUser(overridePath);
    return userConfigDir() + QStringLiteral("/config");
}

QString reaperDataDir(const QMap<QString, QString> &cfg) {
    if (cfg.contains(QStringLiteral("reaper_data_dir"))) {
        return expandUser(cfg.value(QStringLiteral("reaper_data_dir")));
    }
    QString resource;
    const QString env = qEnvironmentVariable("REAPER_RESOURCE_PATH");
    if (!env.isEmpty()) {
        resource = expandUser(env);
    } else {
#if defined(Q_OS_WIN)
        QString base = qEnvironmentVariable("APPDATA");
        if (base.isEmpty()) base = QDir::homePath() + QStringLiteral("/AppData/Roaming");
        resource = base + QStringLiteral("/REAPER");
#elif defined(Q_OS_MACOS)
        resource = QDir::homePath() + QStringLiteral("/Library/Application Support/REAPER");
#else
        QString base = qEnvironmentVariable("XDG_CONFIG_HOME");
        if (base.isEmpty()) base = QDir::homePath() + QStringLiteral("/.config");
        resource = base + QStringLiteral("/REAPER");
#endif
    }
    return resource + QStringLiteral("/Data/Omega9");
}

QString tempStatePath() {
#if defined(Q_OS_LINUX)
    const QString runtime = qEnvironmentVariable("XDG_RUNTIME_DIR");
    if (!runtime.isEmpty()) return runtime + QStringLiteral("/nrgz-base.txt");
#endif
    return QDir::tempPath() + QStringLiteral("/nrgz-base.txt");
}

QString platformName() {
#if defined(Q_OS_WIN)
    return QStringLiteral("win32");
#elif defined(Q_OS_MACOS)
    return QStringLiteral("darwin");
#else
    return QStringLiteral("linux");
#endif
}

bool readConfigFile(const QString &path, QMap<QString, QString> &cfg, QString &error) {
    QFile file(path);
    if (!file.exists()) return true;
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        error = QStringLiteral("cannot read config %1: %2").arg(path, file.errorString());
        return false;
    }
    const QString text = QString::fromUtf8(file.readAll());
    const QStringList lines = text.split('\n');
    for (int i = 0; i < lines.size(); ++i) {
        QString line = lines.at(i).trimmed();
        if (line.isEmpty() || line.startsWith('#')) continue;
        const int eq = line.indexOf('=');
        if (eq < 0) {
            error = QStringLiteral("%1:%2: expected 'key = value'").arg(path).arg(i + 1);
            return false;
        }
        const QString key = line.left(eq).trimmed().toLower();
        QString value = line.mid(eq + 1).trimmed();
        if (value.size() >= 2 && value.front() == value.back() &&
            (value.front() == '\'' || value.front() == QLatin1Char('"'))) {
            value = value.mid(1, value.size() - 2);
        }
        cfg.insert(key, value);
    }
    return true;
}

bool parseNotes(const QString &text, QVector<int> &notes, QString &error) {
    const QString trimmed = text.trimmed();
    const QStringList parts = trimmed.split(QRegularExpression(QStringLiteral("[\\s,]+")),
                                            Qt::SkipEmptyParts);
    QVector<int> out;
    for (const QString &part : parts) {
        bool ok = false;
        const int value = part.toInt(&ok, 10);
        if (!ok) {
            error = QStringLiteral("not a list of integer notes: \"%1\"").arg(text);
            return false;
        }
        out.append(value);
    }
    if (out.size() != 6) {
        error = QStringLiteral("expected 6 notes, got %1: \"%2\"").arg(out.size()).arg(text);
        return false;
    }
    for (int value : out) {
        if (value < 0 || value > 127) {
            error = QStringLiteral("notes must be in 0..127: \"%1\"").arg(text);
            return false;
        }
    }
    notes = out;
    return true;
}

QString formatNotes(const QVector<int> &notes) {
    QStringList parts;
    parts.reserve(notes.size());
    for (int note : notes) parts.append(QString::number(qBound(0, note, 127)));
    return parts.join(' ');
}

bool writeFileAtomic(const QString &path, const QByteArray &data, QString &error) {
    const QFileInfo info(path);
    if (!QDir().mkpath(info.absolutePath())) {
        error = QStringLiteral("cannot create directory %1").arg(info.absolutePath());
        return false;
    }
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        error = file.errorString();
        return false;
    }
    if (file.write(data) != data.size()) {
        error = file.errorString();
        file.cancelWriting();
        return false;
    }
    if (!file.commit()) {
        error = file.errorString();
        return false;
    }
    return true;
}

bool writeBridgeState(const QString &stateFile, const QString &pointerFile,
                      const QVector<int> &notes, QString &error) {
    if (!writeFileAtomic(stateFile, (formatNotes(notes) + QLatin1Char('\n')).toUtf8(), error)) {
        return false;
    }
    QString resolved = QFileInfo(stateFile).canonicalFilePath();
    if (resolved.isEmpty()) resolved = QFileInfo(stateFile).absoluteFilePath();
    return writeFileAtomic(pointerFile, resolved.toUtf8(), error);
}

struct CliOptions {
    bool help = false;
    bool dumpTuning = false;
    QString screenshotPath;
    QString preferredPort;
    QString portSource;
    QString statePath;
    QString configPath;
    QString matchText;
    bool hasMatch = false;
    double interval = 1.0;
    bool hasInterval = false;
    bool quiet = false;
    bool printConfig = false;
    bool setMode = false;
    QString setNotes;
    bool once = false;
    bool watch = false;
    QString provider;
};

int runDumpTuning(int argc, char **argv, const QString &preferredPort) {
    QCoreApplication app(argc, argv);
    YrgDevice device(preferredPort);
    const TuningState tuning = device.readTuning();

    QJsonObject obj;
    if (tuning.ok) {
        QJsonArray base;
        for (int note : tuning.base) base.append(note);
        QJsonArray custom;
        for (int note : tuning.custom) custom.append(note);
        obj.insert(QStringLiteral("ok"), true);
        obj.insert(QStringLiteral("base"), base);
        obj.insert(QStringLiteral("custom"), custom);
        obj.insert(QStringLiteral("open_tuning"), tuning.openTuning);
        obj.insert(QStringLiteral("transpose"), tuning.transpose);
        obj.insert(QStringLiteral("midi_channel"), tuning.midiChannel);
    } else {
        obj.insert(QStringLiteral("ok"), false);
        obj.insert(QStringLiteral("error"), tuning.error);
    }

    QByteArray out = QJsonDocument(obj).toJson(QJsonDocument::Compact);
    if (!out.endsWith('\n')) out.append('\n');
    std::fwrite(out.constData(), 1, static_cast<size_t>(out.size()), stdout);
    std::fflush(stdout);
    if (tuning.ok) return 0;
    return tuning.exitCode != 0 ? tuning.exitCode : 3;
}

int runBridgeCli(const CliOptions &opt) {
    if (!opt.provider.isEmpty() && opt.provider != QLatin1String("auto") &&
        opt.provider != QLatin1String("qt")) {
        printErr(QStringLiteral("error: --provider %1 is not available in the Qt application; "
                                "use auto or qt (the Python bridge supports yrgctl and mido)")
                     .arg(opt.provider));
        return 2;
    }

    const QString configFile = opt.configPath.isEmpty() ? defaultConfigPath()
                                                        : expandUser(opt.configPath);
    QMap<QString, QString> cfg;
    QString error;
    if (!readConfigFile(configFile, cfg, error)) {
        printErr(QStringLiteral("error: %1").arg(error));
        return 1;
    }

    QString stateFile;
    QString stateSource;
    if (!opt.statePath.isEmpty()) {
        stateFile = expandUser(opt.statePath);
        stateSource = QStringLiteral("--state");
    } else if (!qEnvironmentVariable("NRGZ_STATE").isEmpty()) {
        stateFile = expandUser(qEnvironmentVariable("NRGZ_STATE"));
        stateSource = QStringLiteral("$NRGZ_STATE");
    } else if (cfg.contains(QStringLiteral("state_file"))) {
        stateFile = expandUser(cfg.value(QStringLiteral("state_file")));
        stateSource = QStringLiteral("config");
    } else {
        stateFile = tempStatePath();
        stateSource = QStringLiteral("temp dir");
    }

    const QString pointerFile = reaperDataDir(cfg) + QLatin1Char('/') + QLatin1String(kPointerName);

    const QString match = opt.hasMatch
                              ? opt.matchText
                              : (cfg.value(QStringLiteral("device_match")).isEmpty()
                                     ? QStringLiteral("you rock")
                                     : cfg.value(QStringLiteral("device_match")));

    double interval = 1.0;
    bool intervalFromConfig = false;
    if (cfg.contains(QStringLiteral("interval"))) {
        bool ok = false;
        const double value = cfg.value(QStringLiteral("interval")).toDouble(&ok);
        if (ok) {
            interval = value;
            intervalFromConfig = true;
        }
    }
    if (opt.hasInterval) {
        interval = opt.interval;
        intervalFromConfig = false;
    }
    Q_UNUSED(intervalFromConfig);

    QString port;
    QString portSource;
    if (!opt.preferredPort.isEmpty()) {
        port = opt.preferredPort;
        portSource = opt.portSource;
    } else if (!qEnvironmentVariable("NRGZ_PORT").isEmpty()) {
        port = qEnvironmentVariable("NRGZ_PORT");
        portSource = QStringLiteral("$NRGZ_PORT");
    } else if (cfg.contains(QStringLiteral("nrgz_port"))) {
        port = cfg.value(QStringLiteral("nrgz_port"));
        portSource = QStringLiteral("config");
    }
    const QString devicePreference = port.isEmpty() ? match : port;

    if (opt.printConfig) {
        printLine(QStringLiteral("config file : %1%2")
                      .arg(configFile, QFileInfo::exists(configFile) ? QString()
                                                                    : QStringLiteral("  (not present)")));
        printLine(QStringLiteral("state file  : %1  (%2)").arg(stateFile, stateSource));
        printLine(QStringLiteral("pointer file: %1").arg(pointerFile));
        printLine(QStringLiteral("device match: %1").arg(match));
        if (port.isEmpty()) {
            printLine(QStringLiteral("qt port     : (auto)"));
        } else {
            printLine(QStringLiteral("qt port     : %1  (%2)").arg(port, portSource));
        }
        printLine(QStringLiteral("interval    : %1 s").arg(QString::number(interval, 'g', 6)));
        printLine(QStringLiteral("platform    : %1").arg(platformName()));
        return 0;
    }

    if (opt.setMode) {
        QVector<int> notes;
        if (!parseNotes(opt.setNotes, notes, error)) {
            printErr(QStringLiteral("error: %1").arg(error));
            return 1;
        }
        if (!writeBridgeState(stateFile, pointerFile, notes, error)) {
            printErr(QStringLiteral("error: %1").arg(error));
            return 1;
        }
        if (!opt.quiet) {
            printLine(QStringLiteral("wrote %1: %2").arg(stateFile, formatNotes(notes)));
        }
        return 0;
    }

    auto report = [&](const TuningState &tuning) {
        const QString transpose = tuning.transpose >= 0
                                      ? QStringLiteral("+%1").arg(tuning.transpose)
                                      : QString::number(tuning.transpose);
        printLine(QStringLiteral("base: %1  (open_tuning=%2 transpose=%3)")
                      .arg(formatNotes(tuning.base))
                      .arg(tuning.openTuning ? 1 : 0)
                      .arg(transpose));
        printLine(QStringLiteral("wrote %1").arg(stateFile));
    };

    if (opt.once) {
        TuningState tuning;
        {
            YrgDevice device(devicePreference);
            tuning = device.readTuning();
        }
        if (!tuning.ok) {
            printErr(QStringLiteral("error: %1")
                         .arg(tuning.error.isEmpty() ? QStringLiteral("device read failed")
                                                     : tuning.error));
            return 1;
        }
        if (!writeBridgeState(stateFile, pointerFile, tuning.base, error)) {
            printErr(QStringLiteral("error: %1").arg(error));
            return 1;
        }
        if (!opt.quiet) report(tuning);
        return 0;
    }

    std::signal(SIGINT, handleStopSignal);
#ifdef SIGTERM
    std::signal(SIGTERM, handleStopSignal);
#endif
    gStopRequested = 0;
    if (!opt.quiet) {
        printLine(QStringLiteral("watching \"%1\" every %2 s; state -> %3")
                      .arg(devicePreference)
                      .arg(QString::number(interval, 'g', 6), stateFile));
    }
    QVector<int> last;
    bool haveLast = false;
    const double sleepSeconds = qMax(0.1, interval);
    while (!gStopRequested) {
        TuningState tuning;
        {
            YrgDevice device(devicePreference);
            tuning = device.readTuning();
        }
        if (!tuning.ok) {
            if (!opt.quiet) {
                printErr(QStringLiteral("error: %1")
                             .arg(tuning.error.isEmpty() ? QStringLiteral("device read failed")
                                                         : tuning.error));
            }
        } else if (!haveLast || tuning.base != last) {
            if (!writeBridgeState(stateFile, pointerFile, tuning.base, error)) {
                printErr(QStringLiteral("error: cannot write %1: %2").arg(stateFile, error));
            } else {
                if (!opt.quiet) report(tuning);
                last = tuning.base;
                haveLast = true;
            }
        }
        QElapsedTimer timer;
        timer.start();
        const qint64 waitMs = static_cast<qint64>(sleepSeconds * 1000.0);
        while (!gStopRequested && timer.elapsed() < waitMs) {
            QThread::msleep(50);
        }
    }
    return 0;
}

}  // namespace

int main(int argc, char **argv) {
    CliOptions opt;
    auto needValue = [&](int &i, const QString &name, QString &out) -> bool {
        if (i + 1 >= argc) {
            printErr(QStringLiteral("error: %1 needs a value").arg(name));
            return false;
        }
        out = QString::fromLocal8Bit(argv[++i]);
        return true;
    };
    for (int i = 1; i < argc; ++i) {
        const QString arg = QString::fromLocal8Bit(argv[i]);
        if (arg == QLatin1String("--help") || arg == QLatin1String("-h")) {
            opt.help = true;
        } else if (arg == QLatin1String("--dump-tuning")) {
            opt.dumpTuning = true;
        } else if (arg == QLatin1String("--port") || arg == QLatin1String("--nrgz-port")) {
            QString value;
            if (!needValue(i, arg, value)) return 2;
            opt.preferredPort = value;
            opt.portSource = arg;
        } else if (arg == QLatin1String("--screenshot")) {
            if (!needValue(i, arg, opt.screenshotPath)) return 2;
        } else if (arg == QLatin1String("--state")) {
            if (!needValue(i, arg, opt.statePath)) return 2;
        } else if (arg == QLatin1String("--config")) {
            if (!needValue(i, arg, opt.configPath)) return 2;
        } else if (arg == QLatin1String("--match")) {
            if (!needValue(i, arg, opt.matchText)) return 2;
            opt.hasMatch = true;
        } else if (arg == QLatin1String("--interval")) {
            QString value;
            if (!needValue(i, arg, value)) return 2;
            bool ok = false;
            opt.interval = value.toDouble(&ok);
            if (!ok) {
                printErr(QStringLiteral("error: --interval expects a number, got \"%1\"").arg(value));
                return 2;
            }
            opt.hasInterval = true;
        } else if (arg == QLatin1String("--quiet")) {
            opt.quiet = true;
        } else if (arg == QLatin1String("--print-config")) {
            opt.printConfig = true;
        } else if (arg == QLatin1String("--set")) {
            if (!needValue(i, arg, opt.setNotes)) return 2;
            opt.setMode = true;
        } else if (arg == QLatin1String("--once")) {
            opt.once = true;
        } else if (arg == QLatin1String("--watch")) {
            opt.watch = true;
        } else if (arg == QLatin1String("--provider")) {
            if (!needValue(i, arg, opt.provider)) return 2;
        } else if (arg == QLatin1String("--nrgz") || arg == QLatin1String("--nrgz-binary")) {
            QString ignored;
            if (!needValue(i, arg, ignored)) return 2;
        }
    }
    if (opt.help) {
        printLine(usageText());
        return 0;
    }
    const int actions = int(opt.dumpTuning) + int(opt.printConfig) + int(opt.setMode) +
                        int(opt.once) + int(opt.watch);
    if (actions > 1) {
        printErr(QStringLiteral("error: choose only one of --dump-tuning, --print-config, "
                                "--set, --once, --watch"));
        return 2;
    }
    const QString preferred = opt.preferredPort.isEmpty() ? opt.matchText : opt.preferredPort;
    if (opt.dumpTuning) return runDumpTuning(argc, argv, preferred);
    if (opt.printConfig || opt.setMode || opt.once || opt.watch) {
        QCoreApplication app(argc, argv);
        return runBridgeCli(opt);
    }

    QApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("Nobody Rocks Guitar Zero"));
    app.setApplicationName(QStringLiteral("Nobody Rocks Guitar Zero"));
    app.setApplicationVersion(QStringLiteral(APP_VERSION));
    app.setStyle(QStyleFactory::create(QStringLiteral("Fusion")));

    QPalette palette = app.palette();
    palette.setColor(QPalette::Window, QColor("#0b1219"));
    palette.setColor(QPalette::WindowText, QColor("#e8f1f8"));
    palette.setColor(QPalette::Base, QColor("#07111a"));
    palette.setColor(QPalette::AlternateBase, QColor("#12202c"));
    palette.setColor(QPalette::Text, QColor("#e8f1f8"));
    palette.setColor(QPalette::Button, QColor("#1b2f40"));
    palette.setColor(QPalette::ButtonText, QColor("#dce8f2"));
    palette.setColor(QPalette::Highlight, QColor("#3b82f6"));
    palette.setColor(QPalette::HighlightedText, QColor("#ffffff"));
    palette.setColor(QPalette::ToolTipBase, QColor("#0a141d"));
    palette.setColor(QPalette::ToolTipText, QColor("#e8f1f8"));
    palette.setColor(QPalette::Mid, QColor("#2a4053"));
    palette.setColor(QPalette::Dark, QColor("#2a4053"));
    app.setPalette(palette);

    QFont font(QStringLiteral("Inter"));
    font.setPointSizeF(9.0);
    app.setFont(font);
    app.setStyleSheet(globalStyleSheet());

    MainWindow window(preferred);
    window.show();
    if (!opt.screenshotPath.isEmpty()) {
        QTimer::singleShot(1200, &window, [&window, &app, screenshotPath = opt.screenshotPath]() {
            window.grab().save(screenshotPath);
            app.quit();
        });
    }

    return app.exec();
}
