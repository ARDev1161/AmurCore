#include "amurcore.h"
#include <QApplication>
#include <QDebug>
#include <QSqlDatabase>
#include <QTimer>
#include <QWindow>
#include <exception>

int main(int argc, char *argv[])
{
    QApplication a(argc, argv);
    if (!QSqlDatabase::isDriverAvailable("QSQLITE")) {
        qCritical() << "Required Qt SQLite driver (QSQLITE) is unavailable:"
                    << QSqlDatabase::drivers();
        return 1;
    }
    try {
        AmurCore w;
        w.show();

        // CI exercises the actual GUI event loop and waits for a mapped window.
        if (a.arguments().contains("--appimage-smoke-test")) {
            QTimer probe;
            QObject::connect(&probe, &QTimer::timeout, &a, [&]() {
                if (w.windowHandle() && w.windowHandle()->isExposed()) {
                    qInfo("AMURCORE_GUI_READY");
                    probe.stop();
                }
            });
            probe.start(100);
            return a.exec();
        }
        return a.exec();
    } catch (const std::exception &error) {
        qCritical() << "AmurCore startup failed:" << error.what();
        return 1;
    }
}
