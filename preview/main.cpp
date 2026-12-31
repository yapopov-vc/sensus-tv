// SPDX-License-Identifier: GPL-3.0-or-later
// sensus-tv-preview: the app's QML in a 768x1024 window with a mock Sensus screen around the safe area.
#include "bridge.h"

#include <QCommandLineParser>
#include <QDir>
#include <QGuiApplication>
#include <QProcess>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickView>
#include <QStandardPaths>
#include <QTimer>
#include <cstdio>

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    app.setApplicationName("sensus-tv-preview");

    QCommandLineParser parser;
    parser.setApplicationDescription("Sensus TV desktop preview (768x1024)");
    parser.addHelpOption();
    QCommandLineOption usbOpt("usb", "Folder that plays the USB stick.", "dir");
    QCommandLineOption stateOpt("state", "File that keeps the app's saved state.", "file");
    QCommandLineOption shotsOpt("shots", "Folder for screenshots (F12).", "dir");
    QCommandLineOption noUsbOpt("no-usb", "Start with the stick removed.");
    QCommandLineOption noVideoOpt("no-video", "Do not load the QtMultimedia player.");
    QCommandLineOption smokeOpt("smoke", "Load, go through the main screens, exit; fails on QML warnings.");
    parser.addOptions({usbOpt, stateOpt, shotsOpt, noUsbOpt, noVideoOpt, smokeOpt});
    parser.process(app);

    Options options;
    options.root = QDir(QStringLiteral(SENSUS_TV_ROOT)).absolutePath();
    options.usbDir = parser.isSet(usbOpt) ? QDir(parser.value(usbOpt)).absolutePath() : options.root + "/preview/usb-stick";
    options.stateFile = parser.isSet(stateOpt) ? parser.value(stateOpt)
        : QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/state.json";
    options.shotsDir = parser.value(shotsOpt);
    options.usbInserted = !parser.isSet(noUsbOpt);
    options.video = !parser.isSet(noVideoOpt) && !parser.isSet(smokeOpt);
    const bool smoke = parser.isSet(smokeOpt);

    static int warnings = 0;
    if (smoke) {
        qInstallMessageHandler([](QtMsgType type, const QMessageLogContext &, const QString &msg) {
            if (type != QtDebugMsg && type != QtInfoMsg) {
                warnings++;
            }
            std::fprintf(stderr, "%s\n", qPrintable(msg));
        });
    }

    // QtMultimedia reads one connection. The helper fetches a remote MP4 on several ranges.
    QProcess filmReader;
    if (options.video) {
        filmReader.start(QStringLiteral("python3"), QStringList() << options.root + "/preview/film_proxy.py");
        if (!filmReader.waitForStarted(2000))
            std::fprintf(stderr, "film reader did not start\n");
    }

    Bridge bridge(options);
    QQuickView view;
    bridge.setWindow(&view);
    view.setTitle("Sensus TV — preview 768×1024");
    view.rootContext()->setContextProperty("bridge", &bridge);
    view.rootContext()->setContextProperty("appUrl", QUrl::fromLocalFile(options.root + "/app/qml/main.qml"));
    view.rootContext()->setContextProperty("smoke", smoke);
    view.setResizeMode(QQuickView::SizeViewToRootObject);
    view.setSource(QUrl::fromLocalFile(options.root + "/preview/qml/Shell.qml"));
    if (view.status() != QQuickView::Ready)
        return 1;
    view.setMinimumSize(QSize(768, 1024));
    view.setMaximumSize(QSize(768, 1024));
    view.show();

    std::fprintf(stdout,
                 "Sensus TV preview. Keys: F6 car restricts (driving), F7 car allows video (parked),\n"
                 "  F8 widget/full screen, F9 USB stick in/out, PgUp/PgDn steering previous/next,\n"
                 "  Space steering play/pause, F12 screenshot (with --shots).\n");
    std::fflush(stdout);

    if (smoke) {
        QObject::connect(view.rootObject(), SIGNAL(smokeDone()), &app, SLOT(quit()));
        QTimer::singleShot(20000, &app, [] { std::fprintf(stderr, "smoke: timeout\n"); QCoreApplication::exit(3); });
        int rc = app.exec();
        if (rc == 0 && warnings > 0) {
            std::fprintf(stderr, "smoke: %d QML warning(s)\n", warnings);
            return 2;
        }
        std::fprintf(stderr, "smoke: %s\n", rc == 0 ? "OK" : "FAILED");
        return rc;
    }
    return app.exec();
}
