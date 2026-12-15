#include "mainwindow.h"
#include "device.h"

#include <QApplication>
#include <QColor>
#include <QCoreApplication>
#include <QFont>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPalette>
#include <QStyleFactory>
#include <QTimer>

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

}  // namespace

int main(int argc, char **argv) {
    bool dumpTuning = false;
    QString screenshotPath;
    QString preferredPort;
    for (int i = 1; i < argc; ++i) {
        const QString arg = QString::fromLocal8Bit(argv[i]);
        if (arg == QLatin1String("--dump-tuning")) {
            dumpTuning = true;
        } else if (arg == QLatin1String("--port") && i + 1 < argc) {
            preferredPort = QString::fromLocal8Bit(argv[++i]);
        } else if (arg == QLatin1String("--screenshot") && i + 1 < argc) {
            screenshotPath = QString::fromLocal8Bit(argv[++i]);
        }
    }
    if (dumpTuning) return runDumpTuning(argc, argv, preferredPort);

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

    MainWindow window(preferredPort);
    window.show();
    if (!screenshotPath.isEmpty()) {
        QTimer::singleShot(1200, &window, [&window, &app, screenshotPath]() {
            window.grab().save(screenshotPath);
            app.quit();
        });
    }

    return app.exec();
}
