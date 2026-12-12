#include "amurcore.h"
#include <QApplication>
#include <QDebug>
#include <QStringList>

int main(int argc, char *argv[])
{
    QApplication a(argc, argv);
    const bool qml = a.arguments().contains(QStringLiteral("--qml"));
#ifndef AMURCORE_QML_UI
    if (qml) {
        qCritical() << "Qt Quick was not enabled in this build. Configure AMURCORE_QML_UI=ON.";
        return 2;
    }
#endif
    AmurCore w(nullptr, qml);
    w.show();

    return a.exec();
}
