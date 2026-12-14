#include "mainwindow.h"

#include <QApplication>
#include <QColor>
#include <QFont>
#include <QPalette>
#include <QStyleFactory>
#include <QTimer>

namespace {

QString globalStyleSheet() {
    return QStringLiteral(R"(
QToolTip { background: #0a141d; color: #e8f1f8; border: 1px solid #3a5872; padding: 4px 7px; }
QMessageBox { background: #12202c; }
QMessageBox QLabel { color: #e8f1f8; }
QMessageBox QPushButton { min-height: 24px; padding: 0 10px; border-radius: 4px; border: 1px solid #3a5872; background: #1b2f40; color: #dce8f2; }
)");
}

}  // namespace

int main(int argc, char **argv) {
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

    QString screenshotPath;
    QString preferredPort;
    for (int i = 1; i + 1 < argc; ++i) {
        if (QString::fromLocal8Bit(argv[i]) == QLatin1String("--screenshot")) {
            screenshotPath = QString::fromLocal8Bit(argv[i + 1]);
        } else if (QString::fromLocal8Bit(argv[i]) == QLatin1String("--port")) {
            preferredPort = QString::fromLocal8Bit(argv[i + 1]);
        }
    }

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
