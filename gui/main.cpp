#include "MainWindow.hpp"
#include <QApplication>
#include <QFont>
#include <QPixmap>
#include <QStyleFactory>
#include <QTimer>
#include <cstring>

int main(int argc, char** argv) {
    QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QCoreApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);

    QApplication app(argc, argv);
    app.setApplicationName("LogicSim");
    app.setStyle(QStyleFactory::create("Fusion"));

    QFont uiFont("IBM Plex Sans");
    uiFont.setStyleHint(QFont::SansSerif);
    uiFont.setPointSize(11);
    app.setFont(uiFont);

    int initW = 1440, initH = 860;
    const char* shotPath = nullptr;
    int presetIdx = 0;

    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--screenshot") == 0 && i + 2 < argc) {
            std::sscanf(argv[++i], "%dx%d", &initW, &initH);
            shotPath = argv[++i];
        } else if (std::strcmp(argv[i], "--preset") == 0 && i + 1 < argc) {
            presetIdx = std::atoi(argv[++i]);
        }
    }

    MainWindow w;
    w.resize(initW, initH);
    w.show();
    if (presetIdx != 0)
        w.selectPreset(presetIdx);

    if (shotPath) {
        QTimer::singleShot(150, [&]() {
            w.resize(initW, initH);
            QApplication::processEvents();
            w.grab().save(QString::fromLocal8Bit(shotPath));
            app.quit();
        });
    }

    return app.exec();
}
