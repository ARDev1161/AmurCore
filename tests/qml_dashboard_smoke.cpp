#include "qml/dashboardwidget.h"
#include "qml/mappreview.h"
#include "network/discoveryinvite.h"

#include <QApplication>
#include <cmath>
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
    void validatedDiscoveryPreservesTransportPolicy()
    {
        int invites = 0;
        QString host;
        quint16 port = 0;
        const DiscoveryInvite::Sender sender = [&](const QString &value, quint16 number, QString *) {
            host = value;
            port = number;
            ++invites;
            return true;
        };
        for (const auto &endpoint : {QString{}, QStringLiteral("host:0"),
                                     QStringLiteral("host:65536"), QStringLiteral("host:not-a-port")}) {
            QVERIFY(!DiscoveryInvite::send(endpoint, false, sender).sent);
        }
        QVERIFY(!DiscoveryInvite::send(QStringLiteral("host"), true, sender).sent);
        QCOMPARE(invites, 0);
        const auto defaultPort = DiscoveryInvite::send(QStringLiteral(" 127.0.0.1 "), false, sender);
        QVERIFY(defaultPort.sent);
        QCOMPARE(host, QStringLiteral("127.0.0.1"));
        QCOMPARE(port, quint16(11112));
        QVERIFY(DiscoveryInvite::send(QStringLiteral("robot.local:22000"), false, sender).sent);
        QCOMPARE(host, QStringLiteral("robot.local"));
        QCOMPARE(port, quint16(22000));
        QCOMPARE(invites, 2);
        const auto failure = DiscoveryInvite::send(QStringLiteral("127.0.0.1"), false,
            [](const QString &, quint16, QString *error) {
                *error = QStringLiteral("offline transport");
                return false;
            });
        QVERIFY(!failure.sent);
        QVERIFY(failure.message.contains(QStringLiteral("offline transport")));
    }

    void discoveryActionsAreExplicit()
    {
        DashboardWidget dashboard;
        QVERIFY(dashboard.status() == QQuickWidget::Ready);
        dashboard.resize(860, 540);
        dashboard.show();
        auto *scene = dashboard.rootObject();
        auto *button = scene->findChild<QObject *>("connectionButton");
        auto *dialog = scene->findChild<QObject *>("connectionDialog");
        QVERIFY(button && dialog);
        int invites = 0;
        connect(&dashboard, &DashboardWidget::discoveryInviteRequested, [&](const QString &endpoint) {
            QCOMPARE(endpoint, QStringLiteral("127.0.0.1:11112"));
            ++invites;
            dashboard.setDiscoveryFeedback(QStringLiteral("Invitation sent, not connected."));
        });
        QVERIFY(QMetaObject::invokeMethod(button, "clicked"));
        QTRY_VERIFY(dialog->property("visible").toBool());
        auto *endpoint = dialog->findChild<QObject *>("discoveryEndpoint");
        auto *invite = dialog->findChild<QObject *>("inviteButton");
        auto *feedback = dialog->findChild<QObject *>("discoveryFeedback");
        QVERIFY(endpoint && invite && feedback);
        dashboard.setDiscoveryEndpoints({QStringLiteral("127.0.0.1:11112")});
        QCOMPARE(invites, 0); // Refresh and opening do not invite.
        QVERIFY(endpoint->setProperty("text", QStringLiteral("127.0.0.1:11112")));
        QVERIFY(QMetaObject::invokeMethod(invite, "clicked"));
        QCOMPARE(invites, 1);
        QCOMPARE(feedback->property("text").toString(), QStringLiteral("Invitation sent, not connected."));
        dashboard.setAuthenticatedMode(true);
        QVERIFY(!invite->property("enabled").toBool());
        dashboard.requestDiscoveryInvite(QStringLiteral("127.0.0.1:11112"));
        QCOMPARE(invites, 1); // Bound C++ method is also fail-closed in TLS mode.
    }

    void nativeMapIsReadOnlyAndClearsStaleData()
    {
        DashboardWidget dashboard;
        QVERIFY(dashboard.status() == QQuickWidget::Ready);
        dashboard.resize(860,540);
        dashboard.show();
        auto *scene = dashboard.rootObject();
        auto *button = scene->findChild<QObject *>("navigationButton");
        auto *dialog = scene->findChild<QObject *>("mapPreviewDialog");
        QVERIFY(button && dialog);
        int legacyOpens=0;
        connect(&dashboard,&DashboardWidget::navigationRequested,[&] { ++legacyOpens; });
        QVERIFY(QMetaObject::invokeMethod(button,"clicked"));
        QTRY_VERIFY(dialog->property("visible").toBool());
        QCOMPARE(legacyOpens,0);

        QByteArray cells(4, char(0));
        cells[0]=char(100); cells[3]=char(255);
        MapPreview::Grid map{2,2,1.,10.,20.,0.,cells};
        dashboard.setMapPreview(map,{true,10.5,20.5,true,0.});
        const auto firstSource=dashboard.property("mapUrl").toUrl();
        QVERIFY(!firstSource.isEmpty());
        const auto *marker = dialog->findChild<QObject *>("mapPoseMarker");
        QVERIFY(marker);
        QTRY_VERIFY(marker->property("visible").toBool());
        const QVariantMap pose = dashboard.property("mapPose").toMap();
        QCOMPARE(pose.value("u").toDouble(),.25);
        QCOMPARE(pose.value("v").toDouble(),.75);

        auto *provider=static_cast<QQuickImageProvider *>(dashboard.engine()->imageProvider("occupancy"));
        QVERIFY(provider);
        const auto image=provider->requestImage(QString{},nullptr,QSize{});
        QCOMPARE(image.pixelColor(0,1),QColor(Qt::black)); // Grid Y up, image Y down.
        QCOMPARE(image.pixelColor(1,0),QColor(128,128,128));
        dashboard.setMapPreview(map,{true,11.5,20.5,true,0.});
        QCOMPARE(dashboard.property("mapUrl").toUrl(),firstSource); // Pose-only update.
        QCOMPARE(dashboard.property("mapPose").toMap().value("u").toDouble(),.75);
        dashboard.setMapPreview(map,{true,99.,99.,true,0.});
        QTRY_VERIFY(!marker->property("visible").toBool());
        dashboard.setMapPreview({},{});
        QCOMPARE(dashboard.property("mapUrl").toUrl(),QUrl{});
        QVERIFY(provider->requestImage(QString{},nullptr,QSize{}).isNull());
        auto *legacy=dialog->findChild<QObject *>("legacyNavigationButton");
        QVERIFY(legacy && QMetaObject::invokeMethod(legacy,"clicked"));
        QCOMPARE(legacyOpens,1);
    }

    void mapProjectionBoundsAndRotation()
    {
        const auto p = MapPreview::project({2,2,1.,10.,20.,M_PI_2,QByteArray(4,char(0))},
                                          {true,9.5,20.5,true,M_PI_2});
        QVERIFY(p.value("valid").toBool());
        QCOMPARE(p.value("u").toDouble(),.25);
        QCOMPARE(p.value("v").toDouble(),.75);
        QCOMPARE(p.value("degrees").toDouble(),0.);
        QVERIFY(!MapPreview::Grid::validSize(100000,100000,0));
        QVERIFY(!MapPreview::Grid::validSize(2,2,3));
    }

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
