#include "qml/dashboardwidget.h"

#include <QApplication>
#include <QMetaObject>
#include <QQmlEngine>
#include <QQuickImageProvider>
#include <QQuickItem>
#include <QQuickWidget>
#include <QtTest/QTest>

class DashboardSmoke : public QObject
{
    Q_OBJECT
private slots:
    void liveStateAndLocalActions()
    {
        DashboardWidget dashboard;
        QVERIFY(dashboard.status() == QQuickWidget::Ready);
        dashboard.resize(860, 540);
        dashboard.show();

        auto *scene = dashboard.rootObject();
        QVERIFY(scene);
        auto *label = scene->findChild<QObject *>("robotStatusText");
        auto *mapButton = scene->findChild<QObject *>("navigationButton");
        auto *selector = scene->findChild<QObject *>("videoSourceSelector");
        QVERIFY(label && mapButton && selector);
        QTRY_VERIFY(dashboard.videoSize().width() >= 640);

        dashboard.setTelemetry(QStringLiteral("Loopback robot"), QStringLiteral("READY"), QStringLiteral("Live"),
                               QStringLiteral("74%"), .74, true, QStringLiteral("Video: 640×480"));
        QTRY_COMPARE(label->property("text").toString(), QStringLiteral("Loopback robot"));
        auto *battery = scene->findChild<QObject *>("batteryButton");
        QVERIFY(battery);
        QTRY_COMPARE(battery->property("text").toString(), QStringLiteral("Battery 74%"));

        auto *batteryDialog = scene->findChild<QObject *>("batteryDetailsDialog");
        auto *robotDialog = scene->findChild<QObject *>("robotDetailsDialog");
        QVERIFY(batteryDialog && robotDialog);
        dashboard.setBatteryDetails(QStringLiteral("74% / 14.40 V"));
        QVERIFY(QMetaObject::invokeMethod(battery, "clicked"));
        QTRY_VERIFY(batteryDialog->property("visible").toBool());
        auto *batterySummary = batteryDialog->findChild<QObject *>("detailsText");
        QVERIFY(batterySummary);
        QCOMPARE(batterySummary->property("text").toString(), QStringLiteral("74% / 14.40 V"));
        dashboard.setBatteryDetails(QStringLiteral("Telemetry is stale"));
        QTRY_COMPARE(batterySummary->property("text").toString(), QStringLiteral("Telemetry is stale"));
        QVERIFY(QMetaObject::invokeMethod(batteryDialog, "close"));

        auto *robotInfo = scene->findChild<QObject *>("robotInfoButton");
        QVERIFY(robotInfo);
        int infoRequests = 0;
        connect(&dashboard, &DashboardWidget::robotInfoRequested, [&] {
            ++infoRequests;
            dashboard.setRobotDetails(QStringLiteral("Loopback robot\nRC API: 2.1"));
        });
        QVERIFY(QMetaObject::invokeMethod(robotInfo, "clicked"));
        QTRY_VERIFY(robotDialog->property("visible").toBool());
        QCOMPARE(infoRequests, 1);
        auto *robotSummary = robotDialog->findChild<QObject *>("detailsText");
        QVERIFY(robotSummary);
        QCOMPARE(robotSummary->property("text").toString(), QStringLiteral("Loopback robot\nRC API: 2.1"));
        QVERIFY(QMetaObject::invokeMethod(robotDialog, "close"));

        int mapCount = 0;
        connect(&dashboard, &DashboardWidget::navigationRequested, [&] { ++mapCount; });
        QVERIFY(QMetaObject::invokeMethod(mapButton, "clicked"));
        QCOMPARE(mapCount, 1);

        int sourceCount = 0, sourceIndex = -1;
        connect(&dashboard, &DashboardWidget::videoSourceRequested, [&](int index) {
            ++sourceCount;
            sourceIndex = index;
        });
        dashboard.setVideoSources({QStringLiteral("Video source"), QStringLiteral("Example camera")}, 1);
        QTRY_COMPARE(selector->property("currentIndex").toInt(), 1);
        QCOMPARE(sourceCount, 0); // Telemetry must not emit a command.
        QVERIFY(QMetaObject::invokeMethod(selector, "activated", Q_ARG(int, 1)));
        QCOMPARE(sourceCount, 1);
        QCOMPARE(sourceIndex, 1);
        QVERIFY(QMetaObject::invokeMethod(selector, "activated", Q_ARG(int, 0)));
        QVERIFY(QMetaObject::invokeMethod(selector, "activated", Q_ARG(int, 3)));
        QCOMPARE(sourceCount, 1);

        QImage frame(64, 48, QImage::Format_RGB32);
        frame.fill(Qt::green);
        dashboard.setFrame(frame);
        auto *image = scene->findChild<QObject *>("videoImage");
        QVERIFY(image);
        QTRY_COMPARE(image->property("status").toInt(), 1); // Image.Ready
        frame.fill(Qt::red);
        auto *provider = static_cast<QQuickImageProvider *>(dashboard.engine()->imageProvider(QStringLiteral("preview")));
        QVERIFY(provider);
        QCOMPARE(provider->requestImage(QString{}, nullptr, QSize{}).pixelColor(0, 0), QColor(Qt::green));

        dashboard.setFrame({});
        QTRY_VERIFY(image->property("source").toUrl().isEmpty());
    }
};

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    DashboardSmoke test;
    return QTest::qExec(&test, argc, argv);
}
#include "qml_dashboard_smoke.moc"
