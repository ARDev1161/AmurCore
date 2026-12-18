#include "qml/capturedframepending.h"
#include "qml/dashboardwidget.h"
#include "logic/navdialog.h"
#include "qml/localdrafthistory.h"
#include "qml/mappreview.h"
#include "qml/joystickstatus.h"
#include "qml/leaseobservation.h"
#include "qml/robotinfopreview.h"
#include "logic/movements.h"
#include "network/discoveryinvite.h"
#include "network/robotrepository.h"
#include <QTemporaryDir>

#include <QApplication>
#include <QSignalSpy>
#include <cmath>
#include <limits>
#include <QMetaObject>
#include <QMetaProperty>
#include <QQmlEngine>
#include <QQuickImageProvider>
#include <QQuickItem>
#include <QQuickWindow>
#include <QQuickWidget>
#include <QtTest/QTest>

class DashboardSmoke : public QObject
{
    Q_OBJECT
private slots:
    void cameraReceiptDoesNotTreatThePlaceholderAsLive()
    {
        DashboardWidget widget;
        widget.resize(540, 680);
        widget.show();
        QTRY_VERIFY(widget.rootObject());
        QImage placeholder(64, 48, QImage::Format_RGB32);
        placeholder.fill(Qt::gray);
        widget.setFrame(placeholder);
        auto *notice = widget.rootObject()->findChild<QQuickItem *>("cameraReceptionNotice");
        QVERIFY(notice);
        QTRY_VERIFY(notice->isVisible());
        QCOMPARE(notice->property("text").toString(), QStringLiteral("No camera stream"));

        using namespace std::chrono_literals;
        int requests = 0;
        connect(&widget, &DashboardWidget::videoSourceRequested, [&] { ++requests; });
        QSignalSpy changes(&widget, &DashboardWidget::cameraReceptionChanged);
        widget.setVideoSources({"Video source", "Example camera"}, 1);
        widget.setTelemetry({}, {}, {}, {}, -1, false, "Video: 640×480 @ 10 fps");
        widget.setCameraReception(true, std::nullopt);
        QTRY_COMPARE(notice->property("text").toString(), QStringLiteral("Waiting for camera frames"));
        const auto initialImage = widget.frameUrl();
        widget.setCameraReception(true, 1499ms);
        QTRY_VERIFY(!notice->isVisible());
        widget.setCameraReception(true, 1500ms);
        QTRY_VERIFY(notice->isVisible());
        QCOMPARE(notice->property("text").toString(),
                 QStringLiteral("No recent frames. Showing the last image."));
        // Republishing even a new QML URL is not evidence of camera receipt.
        widget.setFrame(placeholder);
        QVERIFY(initialImage != widget.frameUrl());
        widget.setCameraReception(true, 1600ms);
        QVERIFY(notice->isVisible());
        QCOMPARE(changes.count(), 3);
        widget.setCameraReception(true, 0ms);
        QTRY_VERIFY(!notice->isVisible());
        widget.setCameraReception(true, std::nullopt);
        QTRY_COMPARE(notice->property("text").toString(), QStringLiteral("Waiting for camera frames"));
        widget.setCameraReception(false, std::nullopt);
        QTRY_COMPARE(notice->property("text").toString(), QStringLiteral("No camera stream"));
        QCOMPARE(requests, 0);
    }

    void oneQmlImagePerNewCaptureWithoutRefreshingReceipt()
    {
        using namespace std::chrono_literals;
        DashboardWidget widget;
        QmlCameraPreview::CapturedFramePending stream;
        QImage frame(64, 48, QImage::Format_RGB32);
        frame.fill(Qt::darkGreen);
        const auto poll = [&](QmlCameraPreview::CapturedFramePending &pending, auto age) {
            if (pending.take()) widget.setFrame(frame);
            widget.setCameraReception(true, age);
        };
        widget.setCameraReception(true, std::nullopt);
        stream.captured();
        stream.captured();  // Two incoming frames; only the latest can be shown.
        poll(stream, 0ms);
        const auto first = widget.frameUrl();
        QVERIFY(!first.isEmpty());
        poll(stream, 50ms);
        QCOMPARE(widget.frameUrl(), first);
        poll(stream, 1500ms);
        QCOMPARE(widget.frameUrl(), first);
        QVERIFY(widget.cameraReception().contains("No recent frames"));
        stream.captured();
        poll(stream, 0ms);
        QVERIFY(widget.frameUrl() != first);
        QVERIFY(widget.cameraReception().isEmpty());

        QmlCameraPreview::CapturedFramePending replacement;
        widget.setFrame({});
        widget.setCameraReception(true, std::nullopt);
        poll(replacement, std::optional<std::chrono::milliseconds>{});
        QVERIFY(widget.frameUrl().isEmpty());
        replacement.captured();
        poll(replacement, 0ms);
        QVERIFY(!widget.frameUrl().isEmpty());
    }

    void videoDetailsKeepAdvertisedFormatSeparateFromReceipt()
    {
        DashboardWidget widget;
        QCOMPARE(widget.status(), QQuickWidget::Ready);
        widget.resize(540, 440);
        widget.show();
        const auto format = QStringLiteral("Video: 640×480 @ 10 fps");
        const auto encoder = QStringLiteral("Encoder target: 900 kbps. This is not measured network throughput.");
        widget.setTelemetry({}, {}, {}, {}, -1, false, format, encoder);
        widget.setCameraReception(true, std::nullopt);
        auto *scene = widget.rootObject();
        auto *button = scene->findChild<QQuickItem *>("videoDetailsButton");
        auto *dialog = scene->findChild<QObject *>("videoDetailsDialog");
        QVERIFY(button && dialog);
        QSignalSpy requests(&widget, &DashboardWidget::videoSourceRequested);
        QTRY_VERIFY(button->isVisible() && button->width() > 0);
        const auto click = button->mapToScene(QPointF(button->width()/2, button->height()/2));
        QTest::mouseClick(&widget, Qt::LeftButton, Qt::NoModifier, click.toPoint());
        QTRY_VERIFY(dialog->property("visible").toBool());
        auto *content = dialog->findChild<QObject *>("detailsText");
        QVERIFY(content && content->property("readOnly").toBool());
        QTRY_VERIFY(content->property("text").toString().contains(format));
        QTRY_VERIFY(content->property("text").toString().contains("Waiting for camera frames"));
        QVERIFY(content->property("text").toString().contains(encoder));
        const auto changedEncoder = QStringLiteral("Encoder target: 600 kbps. This is not measured network throughput.");
        widget.setTelemetry({}, {}, {}, {}, -1, false, format, changedEncoder);
        QTRY_VERIFY(content->property("text").toString().contains(changedEncoder));
        QVERIFY(!content->property("text").toString().contains(encoder));
        widget.setCameraReception(true, std::chrono::milliseconds(1500));
        QTRY_VERIFY(content->property("text").toString().contains("No recent frames"));
        widget.setCameraReception(true, std::chrono::milliseconds(0));
        QTRY_VERIFY(content->property("text").toString().contains("Camera frames are arriving"));
        widget.setCameraReception(false, std::nullopt);
        widget.setTelemetry({}, {}, {}, {}, -1, false, {});
        QTRY_VERIFY(!content->property("text").toString().contains(format));
        QVERIFY(!content->property("text").toString().contains(changedEncoder));
        QTRY_VERIFY(content->property("text").toString().contains("No camera format reported"));
        QTRY_VERIFY(content->property("text").toString().contains("No camera stream"));
        QCOMPARE(requests.count(), 0);
    }

    void joystickTelemetryIsLocalBoundedAndReadOnly()
    {
        using namespace std::chrono_literals;
        const TeleopIntent::Clock::time_point now{10s};
        QCOMPARE(JoystickStatus::text(false, true, now, now,
                                     "Old device", "Old name", true),
                 QStringLiteral("Joystick: no device selected"));
        const auto device = QStringLiteral("<b>Test</b>\nUSB");
        const auto profile = QString(300, QLatin1Char('P'));
        for (auto sample : {now - TeleopIntent::max_age, now + 1ms, TeleopIntent::Clock::time_point{}}) {
            const auto status = JoystickStatus::text(true, true, sample, now, device, profile, true);
            QVERIFY(status.contains(QStringLiteral("input unavailable")));
            QVERIFY(status.contains(QStringLiteral("<b>Test</b> USB")));
            QVERIFY(!status.contains(QLatin1Char('\n')));
            QVERIFY(status.size() < 160);
        }
        const auto receipt = JoystickStatus::text(true, true, now - TeleopIntent::max_age + 1ms, now, device, {}, false);
        QVERIFY(receipt.contains(QStringLiteral("input detected")));
        QVERIFY(receipt.contains(QStringLiteral("no named profile")));
        QVERIFY(JoystickStatus::text(true, false, now, now, device, {}, true)
                    .contains(QStringLiteral("applied profile name unavailable")));
        DashboardWidget dashboard;
        QVERIFY(dashboard.status() == QQuickWidget::Ready);
        auto *label = dashboard.rootObject()->findChild<QObject *>("joystickStatusText");
        QVERIFY(label);
        auto *button = dashboard.rootObject()->findChild<QObject *>("joystickSettingsButton");
        QVERIFY(button);
        QCOMPARE(label->property("textFormat").toInt(), int(Qt::PlainText));
        QVERIFY(!dashboard.metaObject()->property(
                    dashboard.metaObject()->indexOfProperty("joystickStatus")).isWritable());
        QSignalSpy updates(&dashboard, &DashboardWidget::joystickStatusChanged);
        QSignalSpy settings(&dashboard, &DashboardWidget::joystickRequested);
        dashboard.setJoystickStatus(receipt);
        dashboard.setJoystickStatus(receipt);
        QCOMPARE(updates.count(), 1);
        QCOMPARE(settings.count(), 0);
        QCOMPARE(label->property("text").toString(), receipt);
        QVERIFY(QMetaObject::invokeMethod(button, "clicked"));
        QCOMPARE(settings.count(), 1);
    }

    void leaseObservationIsReadOnlyAndBoundToFreshPacket()
    {
        using namespace std::chrono_literals;
        using LeaseObservation::State;
        const auto now = Telemetry::Clock::time_point{} + 10s;
        Telemetry::Receipt receipt{now - 180ms, "", true, true};
        Robot::Sensors sensors;
        sensors.mutable_robot_info()->set_robot_id("alpha");
        auto state = [&] { return LeaseObservation::classify(receipt, sensors, now); };
        QVERIFY(state() == State::NotReported);
        auto *lease = sensors.mutable_velocity_lease();
        lease->set_robot_id("bravo");
        lease->set_session_id("stream");
        lease->set_lease_id("token");
        lease->set_granted(true);
        lease->set_duration_ms(100);
        QVERIFY(state() == State::NotReported);
        lease->set_robot_id("alpha");
        QVERIFY(state() == State::ReportedGrant); // This is not an expiry timer.
        lease->clear_lease_id();
        QVERIFY(state() == State::NotReported);
        lease->set_lease_id("token");
        lease->clear_session_id();
        QVERIFY(state() == State::NotReported);
        lease->set_session_id("stream");
        receipt.updated = now - 3001ms;
        QVERIFY(state() == State::Stale);
        receipt.updated = now + 1ms;
        QVERIFY(state() == State::Unavailable);
        receipt.updated = now;
        receipt.authenticated = false;
        QVERIFY(state() == State::Unavailable);
        receipt.authenticated = true;
        lease->set_granted(false);
        QVERIFY(state() == State::NotReported);
        lease->set_rejection_reason("peer <text> must not be displayed");
        QVERIFY(state() == State::ReportedDenial);
        DashboardWidget dashboard;
        QTRY_COMPARE(dashboard.status(), QQuickWidget::Ready);
        auto *label = dashboard.rootObject()->findChild<QObject *>("leaseObservationText");
        QVERIFY(label);
        dashboard.setLeaseObservation(LeaseObservation::text(state()));
        QCOMPARE(label->property("text").toString(), QStringLiteral("Last drive lease report: declined"));
        QVERIFY(!dashboard.metaObject()->property(
            dashboard.metaObject()->indexOfProperty("leaseObservation")).isWritable());
        sensors.Clear();
        receipt = {};
        dashboard.setLeaseObservation(LeaseObservation::text(state()));
        QCOMPARE(label->property("text").toString(), QStringLiteral("Drive lease report: no trusted telemetry"));
    }

    void localDeadmanShowsProcessedInputAndNotAuthority()
    {
        using namespace std::chrono_literals;
        auto input = std::make_shared<JoyState>();
        auto controls = std::make_shared<Robot::Controls>();
        auto sensors = std::make_shared<Robot::Sensors>();
        std::mutex mutex;
        TeleopIntent intent;
        ManualControl manual(input, controls, sensors, mutex, intent, 0);
        input->connected = true;
        input->generation = 12;
        input->sample_time = TeleopIntent::Clock::now();
        input->buttonVector = {false};
        manual.update();
        QVERIFY(!controls->has_velocity_command());
        QVERIFY(!controls->request_velocity_lease());
        const auto show = [&](std::uint64_t generation, auto now) {
            return JoystickStatus::deadmanText(true, true, generation, input->sample_time, intent, now);
        };
        const auto unavailable = QStringLiteral("Deadman (local): no current reading");
        QCOMPARE(show(12, input->sample_time + 1ms), QStringLiteral("Deadman (local): released"));
        input->buttonVector[0] = true;
        input->sample_time = TeleopIntent::Clock::now();
        manual.update();
        const auto engaged = show(12, input->sample_time + 1ms);
        QCOMPARE(engaged, QStringLiteral("Deadman (local): engaged"));
        QVERIFY(!controls->has_velocity_command());
        QVERIFY(!controls->request_velocity_lease());
        QCOMPARE(show(13, input->sample_time + 1ms), unavailable);
        QCOMPARE(show(12, input->sample_time + TeleopIntent::max_age), unavailable);
        QCOMPARE(show(12, input->sample_time - 1ms), unavailable);
        QCOMPARE(JoystickStatus::deadmanText(true, false, 12, input->sample_time, intent,
                                             input->sample_time + 1ms), unavailable);
        DashboardWidget dashboard;
        QVERIFY(dashboard.status() == QQuickWidget::Ready);
        auto *label = dashboard.rootObject()->findChild<QObject *>("localDeadmanStatusText");
        QVERIFY(label);
        QSignalSpy settings(&dashboard, &DashboardWidget::joystickRequested);
        QSignalSpy changes(&dashboard, &DashboardWidget::localDeadmanStatusChanged);
        dashboard.setLocalDeadmanStatus(engaged);
        dashboard.setLocalDeadmanStatus(engaged);
        QCOMPARE(changes.count(), 1);
        QCOMPARE(label->property("text").toString(), engaged);
        dashboard.setLocalDeadmanStatus(unavailable);
        QCOMPARE(label->property("text").toString(), unavailable);
        QCOMPARE(settings.count(), 0);
        QVERIFY(!dashboard.metaObject()->property(
                    dashboard.metaObject()->indexOfProperty("localDeadmanStatus")).isWritable());
        input->sample_time -= TeleopIntent::max_age;
        manual.update();
        QCOMPARE(show(12, TeleopIntent::Clock::now()), unavailable);
    }

    void liveJoystickInspectorIsReadOnly()
    {
        DashboardWidget dashboard;
        dashboard.resize(860, 540);
        dashboard.show();
        QVERIFY(dashboard.status() == QQuickWidget::Ready);
        const auto *scene = dashboard.rootObject();
        auto *button = scene->findChild<QObject *>("joystickInputButton");
        auto *dialog = scene->findChild<QObject *>("joystickInputDialog");
        QVERIFY(button && dialog);
        auto *content = dialog->findChild<QObject *>("detailsText");
        QVERIFY(content && content->property("readOnly").toBool());
        QSignalSpy settings(&dashboard, &DashboardWidget::joystickRequested);
        QSignalSpy profiles(&dashboard, &DashboardWidget::savedJoystickProfilesRequested);
        QVERIFY(QMetaObject::invokeMethod(button, "clicked"));
        QTRY_VERIFY(dialog->property("visible").toBool());
        QCOMPARE(settings.count(), 0);
        QCOMPARE(profiles.count(), 0);
        QVERIFY(dashboard.monitoringJoystickInput());
        QVERIFY(!dashboard.metaObject()->property(
                    dashboard.metaObject()->indexOfProperty("joystickInputDetails")).isWritable());
        using namespace std::chrono_literals;
        const TeleopIntent::Clock::time_point now{10s};
        const auto panelText = [now](bool selected, bool connected, auto sample) {
            QVector<int> raw(17, -321);
            raw[16] = 77776;
            QVector<bool> buttons(65, false);
            buttons[0] = buttons[63] = buttons[64] = true;
            return JoystickStatus::inputDetails(selected,connected,sample,now,raw,{0},buttons,false);
        };
        QTRY_VERIFY(content->property("text").toString().contains("No current joystick input"));
        dashboard.setJoystickInputDetails(panelText(true,true,now-TeleopIntent::max_age+1ms));
        QTRY_VERIFY(content->property("text").toString().contains("Axis 1: raw -321, processed 0"));
        const auto shown = content->property("text").toString();
        QVERIFY(shown.contains("Axis 2: raw -321, processed —"));
        QVERIFY(shown.contains("Pressed buttons: 1, 64"));
        QVERIFY(shown.contains("Preview limited to 16 axes and 64 buttons."));
        QVERIFY(shown.contains("Not permission to drive"));
        QVERIFY(!shown.contains("77776") && !shown.contains("Axis 17") && !shown.contains("64, 65"));
        for (const auto &missing : {
            panelText(true,true,now-TeleopIntent::max_age), panelText(true,true,now+1ms),
            panelText(true,false,now), panelText(false,true,now),
            panelText(true,true,TeleopIntent::Clock::time_point{})}) {
            QCOMPARE(missing, QStringLiteral("No current joystick input."));
        }
        dashboard.setJoystickInputDetails(panelText(true,false,now));
        QTRY_COMPARE(content->property("text").toString(),QStringLiteral("No current joystick input."));
        QVERIFY(QMetaObject::invokeMethod(dialog,"close"));
        QTRY_VERIFY(!dialog->property("visible").toBool());
        QVERIFY(!dashboard.monitoringJoystickInput());
        QVERIFY(dashboard.joystickInputDetails().isEmpty());
        dashboard.setJoystickInputDetails(shown);
        QVERIFY(dashboard.joystickInputDetails().isEmpty());
        QCOMPARE(settings.count(), 0);
        QCOMPARE(profiles.count(), 0);
    }

    void savedJoystickProfilePreviewDoesNotApplyAnything()
    {
        DashboardWidget dashboard;
        dashboard.resize(860, 540);
        dashboard.show();
        QVERIFY(dashboard.status() == QQuickWidget::Ready);
        const auto *scene = dashboard.rootObject();
        auto *button = scene->findChild<QObject *>("savedJoystickProfilesButton");
        auto *dialog = scene->findChild<QObject *>("savedJoystickProfilesDialog");
        QVERIFY(button && dialog);
        auto *details = dialog->findChild<QObject *>("detailsText");
        QVERIFY(details);
        QCOMPARE(details->property("textFormat").toInt(), int(Qt::PlainText));
        QVERIFY(details->property("readOnly").toBool());
        QSignalSpy refresh(&dashboard, &DashboardWidget::savedJoystickProfilesRequested);
        QSignalSpy legacy(&dashboard, &DashboardWidget::joystickRequested);
        QSignalSpy changes(&dashboard, &DashboardWidget::savedJoystickProfilesChanged);
        QCOMPARE(refresh.count(), 0);
        QVERIFY(QMetaObject::invokeMethod(button, "clicked"));
        QTRY_VERIFY(dialog->property("visible").toBool());
        QCOMPARE(refresh.count(), 1);
        QCOMPARE(legacy.count(), 0);
        const auto snapshot = QStringLiteral("<b>Outdoor</b> — Radio");
        dashboard.setSavedJoystickProfiles(snapshot);
        dashboard.setSavedJoystickProfiles(snapshot);
        QCOMPARE(changes.count(), 1);
        QCOMPARE(details->property("text").toString(), snapshot);
        QVERIFY(!dashboard.metaObject()->property(
                    dashboard.metaObject()->indexOfProperty("savedJoystickProfiles")).isWritable());
        QVERIFY(QMetaObject::invokeMethod(dialog, "close"));
        QTRY_VERIFY(!dialog->property("visible").toBool());
        QCOMPARE(refresh.count(), 1);
        QCOMPARE(legacy.count(), 0);
    }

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

    void nativeSavedRobotsAreReadOnlyAndRefreshOnReopen()
    {
        DashboardWidget dashboard;
        dashboard.resize(860, 540);
        dashboard.show();
        auto *root = dashboard.rootObject();
        QVERIFY(root);
        auto *button = root->findChild<QObject *>("connectionButton");
        auto *dialog = root->findChild<QObject *>("connectionDialog");
        QVERIFY(button && dialog);
        int reads = 0;
        int invites = 0;
        int managers = 0;
        connect(&dashboard, &DashboardWidget::discoveryInviteRequested,
                [&] { ++invites; });
        connect(&dashboard, &DashboardWidget::connectionRequested,
                [&] { ++managers; });
        std::optional<QStringList> snapshot;
        connect(&dashboard, &DashboardWidget::savedRobotsRefreshRequested, [&] {
            ++reads;
            dashboard.setSavedRobots(snapshot);
        });
        auto *picker = dialog->findChild<QObject *>("savedRobotPicker");
        auto *feedback = dialog->findChild<QObject *>("savedRobotsFeedback");
        QVERIFY(picker && feedback);
        QVERIFY(QMetaObject::invokeMethod(button, "clicked"));
        QTRY_VERIFY(dialog->property("visible").toBool());
        QCOMPARE(reads, 1);
        QCOMPARE(picker->property("count").toInt(), 0);
        QVERIFY(feedback->property("text").toString().contains("unavailable"));
        QVERIFY(QMetaObject::invokeMethod(dialog, "close"));
        QTRY_VERIFY(!dialog->property("visible").toBool());
        dashboard.setAuthenticatedMode(true);
        snapshot = QStringList{QStringLiteral("<b>My saved robot</b>  ·  192.0.2.21")};
        QVERIFY(QMetaObject::invokeMethod(button, "clicked"));
        QTRY_VERIFY(dialog->property("visible").toBool());
        QCOMPARE(reads, 2);
        QTRY_COMPARE(picker->property("count").toInt(), 1);
        QTRY_VERIFY(!feedback->property("visible").toBool());
        const auto property = dashboard.metaObject()->indexOfProperty("savedRobots");
        QVERIFY(property >= 0 && !dashboard.metaObject()->property(property).isWritable());
        QCOMPARE(dashboard.savedRobots().value("rows").toStringList(), *snapshot);
        const auto *endpoint = dialog->findChild<QObject *>("discoveryEndpoint");
        QVERIFY(endpoint && endpoint->property("text").toString().isEmpty());
        dashboard.setSavedRobots(QStringList{});
        QTRY_COMPARE(picker->property("count").toInt(), 0);
        QCOMPARE(feedback->property("text").toString(), QStringLiteral("No saved robots."));
        QStringList oversized;
        for (int i = 0; i < 105; ++i)
            oversized << QString::number(i);
        dashboard.setSavedRobots(oversized);
        QTRY_COMPARE(picker->property("count").toInt(), 100);
        QCOMPARE(feedback->property("text").toString(),
                 QStringLiteral("Only the first 100 robots are shown here."));
        dashboard.setSavedRobots(std::nullopt);
        QTRY_COMPARE(picker->property("count").toInt(), 0); // Failed refresh clears stale entries.
        QCOMPARE(invites, 0);
        QCOMPARE(managers, 0);
    }

    void savedRobotSnapshotReadsOnlyBoundedLabels()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        {
            RobotRepository repo(dir.filePath("temporary-robots.db"));
            QVERIFY(!repo.savedRobotLabels(101));
            QVERIFY(repo.openDatabase());
            const auto empty = repo.savedRobotLabels(101);
            QVERIFY(empty && empty->isEmpty());
            QSqlQuery fixture(QSqlDatabase::database("RobotConnection"));
            QVERIFY(fixture.exec("INSERT INTO robots(machineID,name,address,port,macAddress) "
                                 "VALUES ('private-id-a','Zebra','192.0.2.8',11112,'private-mac'), "
                                 "('private-id-b','alpha','192.0.2.7',11112,'private-mac')"));
            QVERIFY(fixture.exec("PRAGMA query_only = ON"));
            const auto labels = repo.savedRobotLabels(1);
            QVERIFY(labels && labels->size() == 1);
            QCOMPARE(labels->front(), QStringLiteral("alpha  ·  192.0.2.7"));
            const auto all = repo.savedRobotLabels(101);
            QVERIFY(all && all->size() == 2);
            QCOMPARE(all->back(), QStringLiteral("Zebra  ·  192.0.2.8"));
            QVERIFY(fixture.exec("SELECT COUNT(*) FROM robots") && fixture.next());
            QCOMPARE(fixture.value(0).toInt(), 2);
        }
        QSqlDatabase::removeDatabase("RobotConnection");
    }

    void dashboardShowsNavigationWithoutOpeningTheMap()
    {
        DashboardWidget dashboard;
        QCOMPARE(dashboard.status(), QQuickWidget::Ready);
        auto *scene = dashboard.rootObject();
        QString state = QStringLiteral("Navigating to waypoint 2");
        connect(&dashboard, &DashboardWidget::navigationSummaryRefreshRequested, [&] {
            dashboard.setNavigationStatus(state);
        });
        QSignalSpy requests(&dashboard, SIGNAL(navigationRequested()));
        dashboard.resize(860, 540);
        dashboard.show();
        auto *status = scene->findChild<QObject *>("dashboardNavigationStatus");
        auto *map = scene->findChild<QObject *>("mapPreviewDialog");
        QVERIFY(status && map);
        QVERIFY(!map->property("visible").toBool());
        QTRY_COMPARE(status->property("text").toString(),
                     QStringLiteral("Workstation navigation: ") + state);
        state = QStringLiteral("Connection lost; navigation result unavailable");
        QTRY_COMPARE(status->property("text").toString(),
                     QStringLiteral("Workstation navigation: ") + state);
        QVERIFY(status->property("visible").toBool());
        QVERIFY(!map->property("visible").toBool());
        QCOMPARE(requests.count(), 0);
    }

    void navigationStatusIsReadOnlyAndIndependentOfTheMap()
    {
        DashboardWidget dashboard;
        QVERIFY(dashboard.status() == QQuickWidget::Ready);
        dashboard.resize(860, 540);
        dashboard.show();
        auto *scene = dashboard.rootObject();
        auto *button = scene->findChild<QObject *>("navigationButton");
        auto *dialog = scene->findChild<QObject *>("mapPreviewDialog");
        QVERIFY(button && dialog);
        int legacyOpens = 0;
        connect(&dashboard, &DashboardWidget::navigationRequested, [&] { ++legacyOpens; });
        QString currentStatus = QStringLiteral("No navigation command from this workstation");
        connect(&dashboard, &DashboardWidget::mapPreviewRefreshRequested, [&] {
            dashboard.setNavigationStatus(currentStatus);
        });
        QSignalSpy changes(&dashboard, SIGNAL(navigationStatusChanged()));
        QVERIFY(QMetaObject::invokeMethod(button, "clicked"));
        QTRY_VERIFY(dialog->property("visible").toBool());
        auto *status = dialog->findChild<QObject *>("navigationStatusText");
        QVERIFY(status);
        QTRY_VERIFY(status->property("visible").toBool());
        QCOMPARE(status->property("text").toString(), currentStatus);
        QCOMPARE(dashboard.property("mapUrl").toUrl(), QUrl{});
        const auto *propertyOwner = dashboard.metaObject();
        const auto index = propertyOwner->indexOfProperty("navigationStatus");
        QVERIFY(index >= 0 && !propertyOwner->property(index).isWritable());
        for (const auto &message : {QStringLiteral("Waiting for navigation result"),
                                     QStringLiteral("Robot reports navigation in progress"),
                                     QStringLiteral("Waiting for cancellation result"),
                                     QStringLiteral("Navigation canceled"),
                                     QStringLiteral("Connection lost; navigation result unavailable")}) {
            currentStatus = message;
            QTRY_COMPARE(status->property("text").toString(), message); // Actual visible-preview timer.
            emit dashboard.mapPreviewRefreshRequested(); // Same value does not churn QML.
        }
        QCOMPARE(changes.count(), 6);
        QCOMPARE(legacyOpens, 0);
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

    void rasterGridIsOptionalBoundedAndDoesNotSendCommands()
    {
        DashboardWidget dashboard;
        dashboard.resize(860,540);
        dashboard.show();
        auto *scene = dashboard.rootObject();
        auto *dialog = scene->findChild<QObject *>("mapPreviewDialog");
        auto *open = scene->findChild<QObject *>("navigationButton");
        QVERIFY(open && dialog && QMetaObject::invokeMethod(open,"clicked"));
        QTRY_VERIFY(dialog->property("visible").toBool());
        QSignalSpy commands(&dashboard,&DashboardWidget::navigationRequested);
        QSignalSpy edits(&dashboard,&DashboardWidget::draftClearRequested);
        MapPreview::Grid grid{160,40,.05,10.,20.,M_PI_2,QByteArray(6400,char(0))};
        dashboard.setMapPreview(grid,{});
        auto *button = dialog->findChild<QObject *>("zoneLayerToggle");
        auto *toggle = dialog->findChild<QObject *>("mapRasterGridToggle");
        auto *overlay = dialog->findChild<QObject *>("mapRasterGrid");
        auto *viewport = dialog->findChild<QObject *>("mapViewport");
        auto *zoom = dialog->findChild<QObject *>("mapZoomIn");
        QVERIFY(button && toggle && overlay && viewport && zoom);
        QVERIFY(!overlay->property("visible").toBool());
        QVERIFY(button->setProperty("checked",true));
        QVERIFY(toggle->setProperty("checked",true));
        QTRY_VERIFY(overlay->property("visible").toBool());
        const auto verifyLines = [&] {
            const double spacing = overlay->property("spacingPixels").toDouble();
            const auto x = overlay->property("columns").toInt();
            const auto y = overlay->property("rows").toInt();
            return spacing >= 23.9 && x > 0 && y > 0 && x+y <= 70;
        };
        QVERIFY(verifyLines());
        const double first = overlay->property("firstColumn").toDouble();
        QVERIFY(QMetaObject::invokeMethod(zoom,"clicked"));
        QTRY_VERIFY(verifyLines());
        const double beforePan = overlay->property("firstColumn").toDouble();
        QVERIFY(viewport->setProperty("contentX",20.));
        QTRY_VERIFY(overlay->property("firstColumn").toDouble()!=beforePan);
        QVERIFY(std::isfinite(first));
        grid.resolution=10000000.;
        dashboard.setMapPreview(grid,{});
        QTRY_VERIFY(verifyLines());
        dashboard.setMapPreview({},{});
        QTRY_VERIFY(!overlay->property("visible").toBool());
        QCOMPARE(commands.count(),0);
        QCOMPARE(edits.count(),0);
    }

    void mapScaleTracksPaintedMapAndRemainsReadOnly()
    {
        DashboardWidget dashboard;
        dashboard.resize(860,540);
        dashboard.show();
        const auto *scene = dashboard.rootObject();
        auto *button = scene->findChild<QObject *>("navigationButton");
        auto *dialog = scene->findChild<QObject *>("mapPreviewDialog");
        QVERIFY(button && dialog);
        QSignalSpy opens(&dashboard,&DashboardWidget::navigationRequested);
        QSignalSpy requests(&dashboard,&DashboardWidget::draftClearRequested);
        QVERIFY(QMetaObject::invokeMethod(button,"clicked"));
        QTRY_VERIFY(dialog->property("visible").toBool());
        auto *bar = dialog->findChild<QObject *>("mapScale");
        auto *line = dialog->findChild<QObject *>("mapScaleLine");
        auto *image = dialog->findChild<QObject *>("occupancyImage");
        auto *viewport = dialog->findChild<QObject *>("mapViewport");
        auto *zoom = dialog->findChild<QObject *>("mapZoomIn");
        QVERIFY(bar && line && image && viewport && zoom);
        QVERIFY(!bar->property("visible").toBool());
        const auto property=dashboard.metaObject()->indexOfProperty("mapWidthMeters");
        QVERIFY(property >= 0 && !dashboard.metaObject()->property(property).isWritable());

        MapPreview::Grid grid{160,40,.05,10.,20.,M_PI_2,QByteArray(6400,char(0))};
        dashboard.setMapPreview(grid,{});
        QTRY_VERIFY(bar->property("visible").toBool());
        const auto mapUrl=dashboard.mapUrl();
        const auto check=[&] {
            const double distance=bar->property("distanceMeters").toDouble();
            const double painted=image->property("paintedWidth").toDouble();
            const double expected=distance*painted/dashboard.property("mapWidthMeters").toDouble();
            return distance>0. && std::abs(line->property("width").toDouble()-expected)<0.01;
        };
        QCOMPARE(dashboard.property("mapWidthMeters").toDouble(),8.);
        QVERIFY(check());
        const auto painted=image->property("paintedWidth").toDouble();
        QVERIFY(QMetaObject::invokeMethod(zoom,"clicked"));
        QTRY_VERIFY(image->property("paintedWidth").toDouble()>painted);
        QTRY_VERIFY(check());
        const auto lineWidth=line->property("width").toDouble();
        const auto scalePosition=bar->property("x").toDouble();
        QVERIFY(viewport->setProperty("contentX",20.));
        QCOMPARE(line->property("width").toDouble(),lineWidth);
        QCOMPARE(bar->property("x").toDouble(),scalePosition);
        QVERIFY(check());

        grid.resolution=.025;
        dashboard.setMapPreview(grid,{});
        QCOMPARE(dashboard.mapUrl(),mapUrl);
        QCOMPARE(dashboard.property("mapWidthMeters").toDouble(),4.);
        QTRY_VERIFY(check());
        grid.resolution=std::numeric_limits<double>::max();
        dashboard.setMapPreview(grid,{});
        QCOMPARE(dashboard.mapUrl(),mapUrl);
        QTRY_VERIFY(!bar->property("visible").toBool());

        grid={40,160,.05,10.,20.,M_PI_2,grid.cells};
        dashboard.setMapPreview(grid,{});
        QTRY_VERIFY(bar->property("visible").toBool());
        QCOMPARE(dashboard.property("mapWidthMeters").toDouble(),2.);
        const auto portrait=image->property("paintedWidth").toDouble();
        QVERIFY(portrait < viewport->property("width").toDouble()/2.);
        QVERIFY(check());
        dashboard.resize(740,470);
        QTRY_VERIFY(image->property("paintedWidth").toDouble() < portrait);
        QTRY_VERIFY(check());
        dashboard.setMapPreview({},{});
        QVERIFY(dashboard.mapUrl().isEmpty());
        QVERIFY(!bar->property("visible").toBool());
        QCOMPARE(opens.count(),0);
        QCOMPARE(requests.count(),0);
    }

    void locateRobotCentersOnceWithoutSendingCommands()
    {
        DashboardWidget dashboard;
        dashboard.resize(860,540);
        dashboard.show();
        auto *scene = dashboard.rootObject();
        auto *open = scene->findChild<QObject *>("navigationButton");
        auto *dialog = scene->findChild<QObject *>("mapPreviewDialog");
        QVERIFY(open && dialog && QMetaObject::invokeMethod(open,"clicked"));
        QTRY_VERIFY(dialog->property("visible").toBool());
        auto *locate = dialog->findChild<QQuickItem *>("locateRobotButton");
        auto *viewport = dialog->findChild<QQuickItem *>("mapViewport");
        auto *marker = dialog->findChild<QQuickItem *>("mapPoseMarker");
        QVERIFY(locate && viewport && marker);
        QVERIFY(!locate->isEnabled());
        QSignalSpy commands(&dashboard,&DashboardWidget::navigationRequested);
        QSignalSpy clear(&dashboard,&DashboardWidget::draftClearRequested);
        MapPreview::Grid grid{160,40,.05,10.,20.,M_PI_2,QByteArray(6400,char(0))};
        dashboard.setMapPreview(grid,{true,9.,25.});
        QTRY_VERIFY(locate->isEnabled() && marker->isVisible());
        const auto click=[&] {
            const auto at=locate->mapToScene(QPointF(locate->width()/2,locate->height()/2));
            QTest::mouseClick(&dashboard,Qt::LeftButton,Qt::NoModifier,at.toPoint());
        };
        click();
        QTRY_COMPARE(dialog->property("zoom").toDouble(),2.8);
        QTRY_VERIFY(std::abs(marker->x()+marker->width()/2-viewport->width()/2)<.1);
        QTRY_VERIFY(std::abs(marker->y()+marker->height()/2-viewport->height()/2)<.1);
        const double x=viewport->property("contentX").toDouble();
        const double y=viewport->property("contentY").toDouble();
        dashboard.setMapPreview(grid,{true,8.8,26.});
        QCOMPARE(viewport->property("contentX").toDouble(),x);
        QCOMPARE(viewport->property("contentY").toDouble(),y);
        QVERIFY(std::abs(marker->x()+marker->width()/2-viewport->width()/2)>1.);
        QVERIFY(dialog->setProperty("zoom",4.));
        dashboard.setMapPreview(grid,{true,9.,20.001});
        click();
        QCOMPARE(dialog->property("zoom").toDouble(),4.);
        QTRY_VERIFY(std::abs(viewport->property("contentX").toDouble())<.1);
        dashboard.setMapPreview(grid,{true,99.,99.});
        QTRY_VERIFY(!locate->isEnabled());
        dashboard.setMapPreview({},{});
        QVERIFY(!locate->isEnabled());
        QCOMPARE(commands.count(),0);
        QCOMPARE(clear.count(),0);
    }

    void mapViewportKeyboardPanIsScopedAndReadOnly()
    {
        DashboardWidget dashboard;
        QCOMPARE(dashboard.status(), QQuickWidget::Ready);
        dashboard.resize(896, 600);
        dashboard.show();
        auto *root = dashboard.rootObject();
        auto *dialog = root->findChild<QObject *>("mapPreviewDialog");
        auto *open = root->findChild<QObject *>("navigationButton");
        QVERIFY(dialog && open);
        auto *viewport = dialog->findChild<QQuickItem *>("mapViewport");
        auto *image = dialog->findChild<QObject *>("occupancyImage");
        auto *zoomIn = dialog->findChild<QQuickItem *>("mapZoomIn");
        QVERIFY(dialog && open && viewport && image && zoomIn);
        QSignalSpy nav(&dashboard, &DashboardWidget::navigationRequested);
        QSignalSpy video(&dashboard, &DashboardWidget::videoSourceRequested);
        QVERIFY(QMetaObject::invokeMethod(open, "clicked"));
        QTRY_VERIFY(dialog->property("visible").toBool());
        QVERIFY(!viewport->isEnabled());

        const MapPreview::Grid grid{10, 10, 1., 10., 20., 0., QByteArray(100, char(0))};
        dashboard.setMapPreview(grid, {}, {}, QVector<QPointF>{{12., 22.}});
        QTRY_COMPARE(image->property("status").toInt(), 1);
        QTRY_VERIFY(viewport->width() > 0. && viewport->height() > 0.);
        QVERIFY(dialog->setProperty("zoom", 2.));
        auto x = [&] { return viewport->property("contentX").toDouble(); };
        auto y = [&] { return viewport->property("contentY").toDouble(); };
        QTRY_VERIFY(viewport->property("contentWidth").toDouble() > viewport->width());
        zoomIn->forceActiveFocus();
        dashboard.setFocus(Qt::OtherFocusReason);
        for (int i = 0; i < 15 && !viewport->hasActiveFocus(); ++i) {
            QTest::keyClick(&dashboard, Qt::Key_Tab);
            QCoreApplication::processEvents();
        }
        QVERIFY(viewport->hasActiveFocus());
        QTRY_VERIFY(viewport->height() > 0.);
        auto *ring = dialog->findChild<QQuickItem *>("mapViewportFocusRing");
        QVERIFY(ring && ring->isVisible());
        QTest::keyClick(&dashboard, Qt::Key_Right);
        QTest::keyClick(&dashboard, Qt::Key_Down);
        QVERIFY(x() > 0. && y() > 0.);
        for (int i=0; i<20; ++i) QTest::keyClick(&dashboard, Qt::Key_Right);
        const auto right = viewport->property("contentWidth").toDouble()-viewport->width();
        QVERIFY(std::abs(x()-right) < .01);
        QTest::keyClick(&dashboard, Qt::Key_Left);
        QVERIFY(x() < right);
        QTest::keyClick(&dashboard, Qt::Key_Up);
        QVERIFY(std::abs(y()) < .01);
        const double old = x();
        QTest::keyClick(&dashboard, Qt::Key_Left, Qt::ControlModifier);
        QCOMPARE(x(), old);
        zoomIn->forceActiveFocus();
        QVERIFY(!viewport->hasActiveFocus());
        QTest::keyClick(&dashboard, Qt::Key_Left);
        QCOMPARE(x(), old);
        QCOMPARE(dialog->property("selectedDraftWaypoint").toInt(), -1);
        QCOMPARE(dashboard.mapWaypoints().value("points").toList().size(), 1);
        QCOMPARE(nav.count(), 0);
        QCOMPARE(video.count(), 0);
        viewport->forceActiveFocus();
        dashboard.setMapPreview({}, {});
        QTRY_VERIFY(!viewport->isEnabled() && !ring->isVisible());
        const auto stale = x();
        QTest::keyClick(&dashboard, Qt::Key_Right);
        QCOMPARE(x(), stale);
        QCOMPARE(nav.count(), 0);
        QCOMPARE(video.count(), 0);
    }

    void nativeDraftWaypointsShowAndSelectWithoutCommands()
    {
        DashboardWidget dashboard;
        QCOMPARE(dashboard.status(),QQuickWidget::Ready);
        dashboard.resize(896,580);
        dashboard.show();
        auto *scene=dashboard.rootObject();
        auto *dialog=scene->findChild<QObject *>("mapPreviewDialog");
        auto *openMap=scene->findChild<QObject *>("navigationButton");
        QVERIFY(dialog && openMap);
        QVERIFY(QMetaObject::invokeMethod(openMap,"clicked"));
        QTRY_VERIFY(dialog->property("visible").toBool());
        auto *toggle=dialog->findChild<QObject *>("draftWaypointsToggle");
        auto *list=dialog->findChild<QQuickItem *>("draftWaypointsList");
        auto *viewport=dialog->findChild<QQuickItem *>("mapViewport");
        QVERIFY(toggle && list && viewport);
        QVERIFY(!toggle->property("enabled").toBool());
        QSignalSpy nav(&dashboard,&DashboardWidget::navigationRequested);
        QSignalSpy invites(&dashboard,&DashboardWidget::discoveryInviteRequested);
        QSignalSpy video(&dashboard,&DashboardWidget::videoSourceRequested);
        QSignalSpy changed(&dashboard,&DashboardWidget::mapWaypointsChanged);
        const MapPreview::Grid grid{10,10,1.,10.,20.,M_PI_2,QByteArray(100,char(0))};
        const QVector<QPointF> draft{{8.,24.},{7.,25.},{99.,99.},
                                     {std::numeric_limits<double>::quiet_NaN(),0.}};
        dashboard.setMapPreview(grid,{}, {},draft);
        QCOMPARE(changed.size(),1);
        const auto points=dashboard.mapWaypoints().value("points").toList();
        QCOMPARE(points.size(),3); // Nonfinite point is not presented; outside remains in list.
        QCOMPARE(points[0].toMap().value("u").toDouble(),.4);
        QCOMPARE(points[0].toMap().value("v").toDouble(),.8);
        QVERIFY(!points[2].toMap().value("valid").toBool());
        QVERIFY(dialog->setProperty("zoom",2.));
        QVERIFY(toggle->setProperty("checked",true));
        QVERIFY(viewport->setProperty("contentX",40.0));
        QVERIFY(viewport->setProperty("contentY",20.0));
        const QVariant panX=viewport->property("contentX"),panY=viewport->property("contentY");

        const auto findVisual=[](QQuickItem *parent,const QString &name) {
            QList<QQuickItem *> nodes{parent};
            while (!nodes.isEmpty()) {
                auto *item=nodes.takeLast();
                if (item->objectName()==name) return item;
                nodes.append(item->childItems());
            }
            return static_cast<QQuickItem *>(nullptr);
        };
        auto *root=dashboard.quickWindow()->contentItem();
        QTRY_VERIFY(findVisual(list,QStringLiteral("draftWaypointRow2")));
        auto *row=findVisual(list,QStringLiteral("draftWaypointRow2"));
        QTRY_VERIFY(findVisual(root,QStringLiteral("draftWaypointMarker2")));
        auto *marker=findVisual(root,QStringLiteral("draftWaypointMarker2"));
        auto *outside=findVisual(root,QStringLiteral("draftWaypointMarker3"));
        QVERIFY(outside && !outside->isVisible());
        const auto normal=dashboard.grabFramebuffer();
        QVERIFY(!normal.isNull());
        QVERIFY(QMetaObject::invokeMethod(row,"clicked"));
        QCOMPARE(dialog->property("selectedDraftWaypoint").toInt(),1);
        QVERIFY(marker->property("selected").toBool());
        QTRY_VERIFY(dashboard.grabFramebuffer()!=normal);
        QCOMPARE(viewport->property("contentX"),panX);
        QCOMPARE(viewport->property("contentY"),panY);
        dashboard.setMapPreview(grid,{true,7.,22.}, {},draft);
        QCOMPARE(changed.size(),1);
        QCOMPARE(dialog->property("selectedDraftWaypoint").toInt(),1);
        dashboard.setMapPreview(grid,{},{},{{7.,25.}});
        QCOMPARE(dialog->property("selectedDraftWaypoint").toInt(),-1);
        dashboard.setMapPreview({}, {}, {},draft);
        QVERIFY(dashboard.mapWaypoints().value("points").toList().isEmpty());
        QVERIFY(!toggle->property("enabled").toBool());
        QCOMPARE(nav.size(),0);
        QCOMPARE(invites.size(),0);
        QCOMPARE(video.size(),0);
    }

    void locateSelectedDraftPointDoesNotSendOrFollow()
    {
        DashboardWidget dashboard;
        dashboard.resize(896,580);
        dashboard.show();
        auto *root=dashboard.rootObject();
        auto *dialog=root->findChild<QObject *>("mapPreviewDialog");
        auto *open=root->findChild<QObject *>("navigationButton");
        QVERIFY(dialog && open && QMetaObject::invokeMethod(open,"clicked"));
        QTRY_VERIFY(dialog->property("visible").toBool());
        auto *toggle=dialog->findChild<QObject *>("draftWaypointsToggle");
        auto *button=dialog->findChild<QQuickItem *>("locateDraftPointButton");
        auto *view=dialog->findChild<QQuickItem *>("mapViewport");
        auto *image=dialog->findChild<QQuickItem *>("occupancyImage");
        QVERIFY(toggle && button && view && image);
        QSignalSpy nav(&dashboard,&DashboardWidget::navigationRequested);
        QSignalSpy drafts(&dashboard,&DashboardWidget::mapWaypointsChanged);
        const MapPreview::Grid grid{10,10,1.,10.,20.,M_PI_2,QByteArray(100,'0')};
        const QVector<QPointF> draft{{5.,25.},{99.,99.}};
        dashboard.setMapPreview(grid,{},{},draft);
        QVERIFY(toggle->setProperty("checked",true));
        QVERIFY(!button->isEnabled());
        QVERIFY(dialog->setProperty("selectedDraftWaypoint",0));
        QTRY_VERIFY(button->isEnabled());
        const auto click=[&] {
            const auto p=button->mapToScene(QPointF(button->width()/2,button->height()/2));
            QTest::mouseClick(&dashboard,Qt::LeftButton,Qt::NoModifier,p.toPoint());
        };
        click();
        QTRY_COMPARE(dialog->property("zoom").toDouble(),2.8);
        QTRY_VERIFY(std::abs(view->property("contentX").toDouble()-(image->width()-view->width())*.5)<.15);
        QTRY_VERIFY(std::abs(view->property("contentY").toDouble()-(image->height()-view->height())*.5)<.15);
        QVERIFY(dialog->setProperty("zoom",3.5));
        click();
        QCOMPARE(dialog->property("zoom").toDouble(),3.5);
        QTRY_VERIFY(std::abs(view->property("contentX").toDouble()-(image->width()-view->width())*.5)<.15);
        QVERIFY(view->setProperty("contentX",50.));
        dashboard.setMapPreview(grid,{true,7.,22.},{},draft);
        QCOMPARE(view->property("contentX").toDouble(),50.);
        QVERIFY(dialog->setProperty("selectedDraftWaypoint",1));
        QTRY_VERIFY(!button->isEnabled());
        QVERIFY(QMetaObject::invokeMethod(button,"clicked"));
        QCOMPARE(view->property("contentX").toDouble(),50.);
        QCOMPARE(drafts.size(),1);
        QCOMPARE(nav.size(),0);
        dashboard.setMapPreview({}, {}, {},draft);
        QTRY_VERIFY(!button->isEnabled());
    }

    void nativeDraftOrderDoesNotBridgeHiddenPoints()
    {
        DashboardWidget dashboard;
        dashboard.resize(896,580);
        dashboard.show();
        auto *root=dashboard.rootObject();
        auto *dialog=root->findChild<QObject *>("mapPreviewDialog");
        auto *open=root->findChild<QObject *>("navigationButton");
        QVERIFY(open && dialog && QMetaObject::invokeMethod(open,"clicked"));
        QTRY_VERIFY(dialog->property("visible").toBool());
        auto *toggle=dialog->findChild<QObject *>("draftWaypointsToggle");
        auto *viewport=dialog->findChild<QQuickItem *>("mapViewport");
        auto *overlay=dialog->findChild<QQuickItem *>("draftOrderOverlay");
        QVERIFY(toggle && viewport && overlay);
        QSignalSpy nav(&dashboard,&DashboardWidget::navigationRequested);
        const MapPreview::Grid grid{10,10,1.,10.,20.,M_PI_2,QByteArray(100,char(0))};
        const auto nan=std::numeric_limits<double>::quiet_NaN();
        dashboard.setMapPreview(grid,{},{},{{8.,24.},{7.,25.},{99.,99.},{6.,26.},
                                          {nan,0.},{5.,27.},{4.,28.}});
        QVERIFY(dialog->setProperty("zoom",2.));
        QVERIFY(toggle->setProperty("checked",true));
        QVERIFY(viewport->setProperty("contentX",40.));
        QVERIFY(viewport->setProperty("contentY",20.));
        QTRY_VERIFY(overlay->isVisible());
        const auto visibleLegs=[&]{
            QStringList names;
            for(auto *child : overlay->childItems())
                if(child->isVisible() && child->objectName().startsWith("draftOrderLeg"))
                    names.append(child->objectName());
            names.sort();
            return names;
        };
        const QStringList expected{"draftOrderLeg1","draftOrderLeg6"};
        QTRY_COMPARE(visibleLegs(),expected);
        QQuickItem *first=nullptr;
        for(auto *child : overlay->childItems())
            if(child->objectName()=="draftOrderLeg1") first=child;
        QVERIFY(first && first->width()>0.);
        const auto start=first->mapToItem(overlay,QPointF(0.,first->height()/2));
        QVERIFY(viewport->setProperty("contentX",65.));
        QTRY_VERIFY(std::abs(first->mapToItem(overlay,QPointF(0.,first->height()/2)).x()-start.x()+25.)<.1);
        QVERIFY(toggle->setProperty("checked",false));
        QTRY_VERIFY(!overlay->isVisible());
        QVERIFY(toggle->setProperty("checked",true));
        QTRY_COMPARE(visibleLegs(),expected);
        dashboard.setMapPreview(grid,{},{},{{4.,28.},{5.,27.}});
        QTRY_COMPARE(visibleLegs().size(),1);
        dashboard.setMapPreview({}, {}, {}, {});
        QTRY_VERIFY(!overlay->isVisible());
        QCOMPARE(nav.size(),0);
    }

    void clickingVisibleWaypointSelectsOnlyLocalDraft()
    {
        DashboardWidget dashboard;
        dashboard.resize(896,580);
        dashboard.show();
        auto *scene=dashboard.rootObject();
        auto *dialog=scene->findChild<QObject *>("mapPreviewDialog");
        auto *open=scene->findChild<QObject *>("navigationButton");
        QVERIFY(open && dialog && QMetaObject::invokeMethod(open,"clicked"));
        QTRY_VERIFY(dialog->property("visible").toBool());
        auto *toggle=dialog->findChild<QObject *>("draftWaypointsToggle");
        auto *viewport=dialog->findChild<QQuickItem *>("mapViewport");
        auto *list=dialog->findChild<QQuickItem *>("draftWaypointsList");
        QVERIFY(toggle && viewport && list);
        QSignalSpy nav(&dashboard,&DashboardWidget::navigationRequested);
        QSignalSpy edits(&dashboard,&DashboardWidget::draftWaypointReorderRequested);
        QSignalSpy changes(&dashboard,&DashboardWidget::mapWaypointsChanged);
        const MapPreview::Grid grid{120,60,.1,10.,20.,M_PI_2,QByteArray(7200,char(0))};
        // Two visible nonoverlapping markers, away from the left draft panel.
        const QVector<QPointF> points{{6.,25.},{6.,27.}};
        dashboard.setMapPreview(grid,{}, {},points);
        QVERIFY(toggle->setProperty("checked",true));
        QVERIFY(dialog->setProperty("zoom",2.));
        QTRY_VERIFY(viewport->property("contentWidth").toDouble() > 1.9*viewport->width());
        QVERIFY(viewport->setProperty("contentX",viewport->width()/2));
        QVERIFY(viewport->setProperty("contentY",viewport->height()/2));
        const auto findVisual=[&](const QString &name) {
            QList<QQuickItem*> nodes{dashboard.quickWindow()->contentItem()};
            while (!nodes.isEmpty()) {
                auto *item=nodes.takeLast();
                if (item->objectName()==name) return item;
                nodes.append(item->childItems());
            }
            return static_cast<QQuickItem*>(nullptr);
        };
        QTRY_VERIFY(findVisual("draftWaypointMarker2"));
        auto *marker=findVisual("draftWaypointMarker2");
        const auto at=marker->mapToScene(QPointF(marker->width()/2,marker->height()/2)).toPoint();
        const auto viewPos=viewport->mapFromScene(at);
        QVERIFY(viewPos.x()>240 && viewPos.x()<viewport->width()-24 && viewPos.y()>24);
        const auto pan=viewport->property("contentX");
        QTest::mouseClick(&dashboard,Qt::RightButton,Qt::NoModifier,at);
        QCOMPARE(dialog->property("selectedDraftWaypoint").toInt(),-1);
        QTest::mouseClick(&dashboard,Qt::LeftButton,Qt::NoModifier,at);
        QTRY_COMPARE(list->property("currentIndex").toInt(),1);
        QVERIFY(marker->property("selected").toBool());
        QCOMPARE(viewport->property("contentX"),pan);

        QTest::mousePress(&dashboard,Qt::LeftButton,Qt::NoModifier,at);
        dashboard.setMapPreview(grid,{}, {},{{6.,26.},{6.,27.}});
        QTest::mouseRelease(&dashboard,Qt::LeftButton,Qt::NoModifier,at);
        QCOMPARE(list->property("currentIndex").toInt(),-1);

        // Starting a real left drag on a marker must still move the map.
        QTest::mousePress(&dashboard,Qt::LeftButton,Qt::NoModifier,at);
        for (int dx : {22,44,70,105}) {
            const auto pos=at+QPoint(dx,0);
            QMouseEvent move(QEvent::MouseMove,QPointF(pos),QPointF(dashboard.mapToGlobal(pos)),
                             Qt::NoButton,Qt::LeftButton,Qt::NoModifier);
            QCoreApplication::sendEvent(&dashboard,&move);
            QTest::qWait(20);
        }
        QTest::mouseRelease(&dashboard,Qt::LeftButton,Qt::NoModifier,at+QPoint(105,0));
        QTRY_VERIFY(viewport->property("contentX")!=pan);
        QCOMPARE(list->property("currentIndex").toInt(),-1);
        QCOMPARE(changes.count(),2);
        QCOMPARE(edits.count(),0);
        QCOMPARE(nav.count(),0);
    }

    void draftReorderIsExplicitAndUsesDisplayedRevision()
    {
        DashboardWidget dashboard;
        QCOMPARE(dashboard.status(), QQuickWidget::Ready);
        dashboard.resize(896, 580);
        dashboard.show();
        auto *scene = dashboard.rootObject();
        auto *dialog = scene->findChild<QObject *>("mapPreviewDialog");
        auto *openMap = scene->findChild<QObject *>("navigationButton");
        QVERIFY(dialog && openMap);
        QVERIFY(QMetaObject::invokeMethod(openMap, "clicked"));
        QTRY_VERIFY(dialog->property("visible").toBool());
        auto *toggle = dialog->findChild<QObject *>("draftWaypointsToggle");
        auto *up = dialog->findChild<QQuickItem *>("moveDraftWaypointUp");
        auto *down = dialog->findChild<QQuickItem *>("moveDraftWaypointDown");
        QVERIFY(toggle && up && down);
        const MapPreview::Grid grid{10,10,1.,0.,0.,0.,QByteArray(100,char(0))};
        const QVector<QPointF> draft{{1.,2.},{3.,4.}};
        const QString revision = QStringLiteral("4");
        QSignalSpy edits(&dashboard, &DashboardWidget::draftWaypointReorderRequested);
        auto *remove = dialog->findChild<QQuickItem *>("removeDraftWaypoint");
        QVERIFY(remove);
        QSignalSpy removals(&dashboard, &DashboardWidget::draftWaypointRemoveRequested);
        dashboard.setMapPreview(grid, {}, {}, QVector<QPointF>{{1.,2.}}, revision);
        QVERIFY(toggle->setProperty("checked", true));
        QVERIFY(dialog->setProperty("selectedDraftWaypoint", 0));
        QTRY_VERIFY(remove->isEnabled());
        QVERIFY(!up->isEnabled() && !down->isEnabled());
        dashboard.requestDraftWaypointRemove(1, QStringLiteral("3"));
        dashboard.requestDraftWaypointRemove(2, revision);
        QCOMPARE(removals.size(), 0);
        const auto removeClick = remove->mapToScene(QPointF(remove->width()/2., remove->height()/2.));
        QTest::mouseClick(&dashboard, Qt::LeftButton, Qt::NoModifier, removeClick.toPoint());
        QCOMPARE(removals.size(), 1);
        QCOMPARE(removals.front(), (QList<QVariant>{1,revision}));
        dashboard.setMapPreview(grid, {}, {}, draft, revision);
        QVERIFY(toggle->setProperty("checked", true));
        QVERIFY(dialog->setProperty("selectedDraftWaypoint", 0));
        QTRY_VERIFY(down->isEnabled());
        QVERIFY(!up->isEnabled());
        dashboard.requestDraftWaypointReorder(1, 1, QStringLiteral("3"));
        dashboard.requestDraftWaypointReorder(1, -1, revision);
        QCOMPARE(edits.size(), 0);
        const auto click = down->mapToScene(QPointF(down->width()/2., down->height()/2.));
        QTest::mouseClick(&dashboard, Qt::LeftButton, Qt::NoModifier, click.toPoint());
        QCOMPARE(edits.size(), 1);
        QCOMPARE(edits.front(), (QList<QVariant>{1,1,revision}));
        for (const auto &locked : {QVector<QPointF>(129, QPointF(1.,2.)),
               QVector<QPointF>{{1.,2.},{3.,4.},{std::numeric_limits<double>::infinity(),0.}}}) {
            dashboard.setMapPreview(grid, {}, {}, locked, revision);
            QVERIFY(dialog->setProperty("selectedDraftWaypoint", 0));
            QVERIFY(!down->isEnabled());
            QVERIFY(!remove->isEnabled());
            QVERIFY(QMetaObject::invokeMethod(remove, "clicked"));
            QVERIFY(QMetaObject::invokeMethod(down, "clicked"));
        }
        QCOMPARE(removals.size(), 1);
        dashboard.setMapPreview(grid, {}, {}, draft);
        QCOMPARE(edits.size(), 1);
    }

    void coordinateEditRequiresExplicitCurrentDraftAndMap()
    {
        DashboardWidget dashboard;
        QCOMPARE(dashboard.status(), QQuickWidget::Ready);
        dashboard.resize(900, 600);
        dashboard.show();
        auto *scene = dashboard.rootObject();
        auto *dialog = scene->findChild<QObject *>("mapPreviewDialog");
        auto *openMap = scene->findChild<QObject *>("navigationButton");
        QVERIFY(dialog && openMap);
        QVERIFY(QMetaObject::invokeMethod(openMap, "clicked"));
        QTRY_VERIFY(dialog->property("visible").toBool());
        auto *toggle = dialog->findChild<QObject *>("draftWaypointsToggle");
        auto *edit = dialog->findChild<QQuickItem *>("editDraftCoordinate");
        auto *apply = dialog->findChild<QQuickItem *>("applyDraftCoordinate");
        auto *x = dialog->findChild<QObject *>("draftCoordinateX");
        auto *y = dialog->findChild<QObject *>("draftCoordinateY");
        QVERIFY(toggle && edit && apply && x && y);
        MapPreview::Grid grid{10,10,1.,0.,0.,0.,QByteArray(100,char(0))};
        dashboard.setMapPreview(grid, {}, {}, QVector<QPointF>{{1.,2.}}, QStringLiteral("15"));
        QVERIFY(toggle->setProperty("checked", true));
        QVERIFY(dialog->setProperty("selectedDraftWaypoint", 0));
        const auto openedRevision = dashboard.draftCoordinateRevision();
        QSignalSpy edits(&dashboard, &DashboardWidget::draftWaypointEditRequested);
        QVERIFY(QMetaObject::invokeMethod(edit,"clicked"));
        QTRY_VERIFY(apply->isVisible());
        QCOMPARE(edits.size(),0);
        QVERIFY(x->setProperty("text",QStringLiteral("77")));
        QVERIFY(y->setProperty("text",QStringLiteral("3.5")));
        QVERIFY(QMetaObject::invokeMethod(apply,"clicked"));
        QCOMPARE(edits.size(),0);
        QVERIFY(x->setProperty("text",QStringLiteral("4.5")));
        const auto hit=apply->mapToScene(QPointF(apply->width()/2.,apply->height()/2.));
        QTest::mouseClick(&dashboard, Qt::LeftButton, Qt::NoModifier,hit.toPoint());
        QTRY_COMPARE(edits.size(),1);
        QCOMPARE(edits.front(),(QList<QVariant>{1,4.5,3.5,openedRevision}));
        // A fresh raster may leave the same projected marker and same NavDialog revision.
        QVERIFY(QMetaObject::invokeMethod(edit,"clicked"));
        QTRY_VERIFY(apply->isVisible());
        grid.cells[8] = char(1);
        dashboard.setMapPreview(grid, {}, {}, QVector<QPointF>{{1.,2.}}, QStringLiteral("15"));
        QTRY_VERIFY(!apply->isVisible());
        dashboard.requestDraftWaypointEdit(1,5.,5.,QStringLiteral("14"));
        const auto current = dashboard.draftCoordinateRevision();
        QVERIFY(current != openedRevision);
        QVERIFY(!dashboard.requestDraftWaypointEdit(1,5.,5.,openedRevision));
        dashboard.requestDraftWaypointEdit(1,qQNaN(),5.,current);
        dashboard.requestDraftWaypointEdit(2,5.,5.,current);
        QCOMPARE(edits.size(),1);
        dashboard.setMapPreview({}, {}, {}, {}, {});
        dashboard.requestDraftWaypointEdit(1,5.,5.,QStringLiteral("15"));
        QCOMPARE(edits.size(),1);
    }

    void coordinateApplyRechecksMapBeforeMutatingSharedDraft()
    {
        auto controls = std::make_shared<Robot::Controls>();
        auto sensors = std::make_shared<Robot::Sensors>();
        auto state = std::make_shared<map_service::GetMapResponse>();
        std::mutex grpcMutex, mapMutex;
        NavDialog widgets(controls, sensors, state, grpcMutex, mapMutex);
        const QVector<QPointF> initial{{1.,2.}};
        QVERIFY(widgets.appendDraftWaypoint(initial.front(), widgets.draftAppendRevision()));
        const auto before = controls->SerializeAsString();
        DashboardWidget dashboard;
        dashboard.resize(900,640);
        dashboard.show();
        auto *root = dashboard.rootObject();
        QVERIFY(root);
        auto *dialog = root->findChild<QObject *>("mapPreviewDialog");
        auto *open = root->findChild<QObject *>("navigationButton");
        QVERIFY(dialog && open);
        MapPreview::Grid grid{10,10,1.,0.,0.,0.,QByteArray(100,char(0))};
        MapPreview::Pose pose;
        auto refresh = [&] {
            dashboard.setMapPreview(grid, pose, {}, widgets.waypointsForPreview(129),
                                    widgets.draftEditRevision(), widgets.draftAppendRevision());
        };
        connect(&dashboard, &DashboardWidget::mapPreviewRefreshRequested, &widgets, refresh);
        bindLocalDraftCoordinate(dashboard, &widgets);
        QVERIFY(QMetaObject::invokeMethod(open,"clicked"));
        QTRY_VERIFY(dialog->property("visible").toBool());
        auto *toggle = dialog->findChild<QObject *>("draftWaypointsToggle");
        auto *edit = dialog->findChild<QQuickItem *>("editDraftCoordinate");
        auto *apply = dialog->findChild<QQuickItem *>("applyDraftCoordinate");
        auto *x = dialog->findChild<QObject *>("draftCoordinateX");
        QVERIFY(toggle && edit && apply && x);
        QVERIFY(toggle->setProperty("checked",true));
        QVERIFY(dialog->setProperty("selectedDraftWaypoint",0));
        QVERIFY(QMetaObject::invokeMethod(edit,"clicked"));
        QTRY_VERIFY(apply->isVisible());
        auto revision = dashboard.draftCoordinateRevision();
        pose = {true,2.,2.,true,0.};
        refresh();
        QCOMPARE(dashboard.draftCoordinateRevision(),revision);
        QVERIFY(apply->isVisible());
        QVERIFY(x->setProperty("text",QStringLiteral("4.5")));
        grid.cells[8] = char(1); // Source changed, visible snapshot has not been refreshed.
        QVERIFY(apply->isVisible());
        QVERIFY(QMetaObject::invokeMethod(apply,"clicked"));
        QCOMPARE(widgets.waypointsForPreview(129),initial);
        QCOMPARE(controls->SerializeAsString(),before);
        QVERIFY(dashboard.draftCoordinateRevision() != revision);
        QTRY_VERIFY(!apply->isVisible());
        QVERIFY(QMetaObject::invokeMethod(edit,"clicked"));
        QTRY_VERIFY(apply->isVisible());
        QVERIFY(x->setProperty("text",QStringLiteral("4.5")));
        QVERIFY(QMetaObject::invokeMethod(apply,"clicked"));
        const QVector<QPointF> edited{{4.5,2.}};
        QCOMPARE(widgets.waypointsForPreview(129),edited);
        QCOMPARE(controls->SerializeAsString(),before);
        QVERIFY(QMetaObject::invokeMethod(&widgets,"undoGoals"));
        QCOMPARE(widgets.waypointsForPreview(129),initial);
        QCOMPARE(controls->SerializeAsString(),before);
    }

    void nativeAppendUsesEmptyDraftAndRejectsChangedMap()
    {
        DashboardWidget dashboard;
        dashboard.resize(900,600);
        dashboard.show();
        auto *scene=dashboard.rootObject();
        QVERIFY(scene);
        auto *dialog=scene->findChild<QObject *>("mapPreviewDialog");
        auto *open=scene->findChild<QObject *>("navigationButton");
        QVERIFY(dialog && open && QMetaObject::invokeMethod(open,"clicked"));
        QTRY_VERIFY(dialog->property("visible").toBool());
        auto *toggle=dialog->findChild<QObject *>("draftWaypointsToggle");
        auto *add=dialog->findChild<QQuickItem *>("appendDraftWaypoint");
        auto *apply=dialog->findChild<QQuickItem *>("applyDraftCoordinate");
        auto *x=dialog->findChild<QObject *>("draftCoordinateX");
        auto *y=dialog->findChild<QObject *>("draftCoordinateY");
        QVERIFY(toggle && add && apply && x && y);
        MapPreview::Grid grid{10,10,1.,0.,0.,0.,QByteArray(100,char(0))};
        dashboard.setMapPreview(grid, {}, {}, {}, {}, QStringLiteral("22"));
        QVERIFY(toggle->setProperty("checked",true));
        QTRY_VERIFY(add->isVisible() && add->isEnabled());
        QSignalSpy added(&dashboard,&DashboardWidget::draftWaypointAppendRequested);
        const auto stale=dashboard.draftAppendRevision();
        QVERIFY(QMetaObject::invokeMethod(add,"clicked"));
        QTRY_VERIFY(apply->isVisible());
        grid.x=1.;
        dashboard.setMapPreview(grid, {}, {}, {}, {}, QStringLiteral("22"));
        QTRY_VERIFY(!apply->isVisible());
        QVERIFY(!dashboard.requestDraftWaypointAppend(2.,4.,stale));
        const auto current=dashboard.draftAppendRevision();
        QVERIFY(!dashboard.requestDraftWaypointAppend(11.,4.,current));
        QVERIFY(!dashboard.requestDraftWaypointAppend(qQNaN(),4.,current));
        QCOMPARE(added.size(),0);
        const auto hit=add->mapToScene(QPointF(add->width()/2.,add->height()/2.));
        QTest::mouseClick(&dashboard,Qt::LeftButton,Qt::NoModifier,hit.toPoint());
        QTRY_VERIFY(apply->isVisible());
        QVERIFY(x->setProperty("text",QStringLiteral("2.5")));
        QVERIFY(y->setProperty("text",QStringLiteral("4.25")));
        QVERIFY(QMetaObject::invokeMethod(apply,"clicked"));
        QTRY_COMPARE(added.size(),1);
        QCOMPARE(added.front(),(QList<QVariant>{2.5,4.25,current}));
        QVector<QPointF> full(MapPreview::WaypointPreviewLimit,QPointF(2.,2.));
        dashboard.setMapPreview(grid, {}, {}, full, QStringLiteral("23"), QStringLiteral("23"));
        QVERIFY(dashboard.draftAppendRevision().isEmpty());
        QVERIFY(!dashboard.requestDraftWaypointAppend(2.,4.,current));
        QCOMPARE(added.size(),1);
    }

    void mapHoverCoordinatesArePassiveAndCurrent()
    {
        DashboardWidget dashboard;
        dashboard.resize(900,650);
        dashboard.show();
        auto *scene = dashboard.rootObject();
        QVERIFY(scene);
        auto *dialog = scene->findChild<QObject *>("mapPreviewDialog");
        auto *open = scene->findChild<QObject *>("navigationButton");
        QVERIFY(dialog && open && QMetaObject::invokeMethod(open,"clicked"));
        auto *raster = dialog->findChild<QQuickItem *>("occupancyImage");
        auto *readout = dialog->findChild<QQuickItem *>("mapCursorCoordinates");
        auto *viewport = dialog->findChild<QQuickItem *>("mapViewport");
        QVERIFY(raster && readout && viewport);
        MapPreview::Grid grid{20,5,.5,10.,-5.,std::acos(-1.)/2.,QByteArray(100,char(0))};
        dashboard.setMapPreview(grid,{});
        QTRY_COMPARE(raster->property("status").toInt(),1);
        const auto at = [&](double u, double v) {
            const double w = raster->property("paintedWidth").toDouble();
            const double h = raster->property("paintedHeight").toDouble();
            return raster->mapToScene(QPointF((raster->width()-w)/2+u*w,
                                               (raster->height()-h)/2+v*h)).toPoint();
        };
        const auto move = [&](const QPoint &pos) {
            QMouseEvent e(QEvent::MouseMove,pos,dashboard.mapToGlobal(pos),
                          Qt::NoButton,Qt::NoButton,Qt::NoModifier);
            QApplication::sendEvent(&dashboard,&e);
            QCoreApplication::processEvents();
        };
        QSignalSpy appended(&dashboard,&DashboardWidget::draftWaypointAppendRequested);
        QVERIFY(dashboard.draftAppendRevision().isEmpty());
        move(at(.55,.47));
        QTRY_VERIFY(readout->isVisible());
        auto sample = readout->property("sample").toMap();
        QVERIFY(std::abs(sample.value("x").toDouble()-8.675)<.04);
        QVERIFY(std::abs(sample.value("y").toDouble()-.5)<.04);
        // Geometry can change even though the occupancy image bytes do not.
        const auto url = dashboard.mapUrl();
        grid.x += 2.;
        dashboard.setMapPreview(grid,{});
        QCOMPARE(dashboard.mapUrl(),url);
        QTRY_VERIFY(std::abs(readout->property("sample").toMap().value("x").toDouble()-10.675)<.04);
        move(at(.5,-.18));
        QTRY_VERIFY(!readout->isVisible());
        auto *zoom = dialog->findChild<QObject *>("mapZoomIn");
        QVERIFY(zoom && QMetaObject::invokeMethod(zoom,"clicked"));
        QVERIFY(viewport->setProperty("contentX",70.));
        QVERIFY(viewport->setProperty("contentY",45.));
        move(at(.45,.52));
        QTRY_VERIFY(readout->isVisible());
        sample = readout->property("sample").toMap();
        QVERIFY(std::abs(sample.value("x").toDouble()-10.8)<.04);
        QVERIFY(std::abs(sample.value("y").toDouble()+.5)<.04);
        dashboard.setMapPreview({},{});
        QTRY_VERIFY(!readout->isVisible());
        QCOMPARE(appended.size(),0);
    }

    void mapClickFillsOnlyTheCurrentDraftForm()
    {
        DashboardWidget dashboard;
        dashboard.resize(900,650);
        dashboard.show();
        auto *scene=dashboard.rootObject();
        QVERIFY(scene);
        auto *dialog=scene->findChild<QObject *>("mapPreviewDialog");
        auto *open=scene->findChild<QObject *>("navigationButton");
        QVERIFY(dialog && open && QMetaObject::invokeMethod(open,"clicked"));
        auto *toggle=dialog->findChild<QObject *>("draftWaypointsToggle");
        auto *add=dialog->findChild<QQuickItem *>("appendDraftWaypoint");
        auto *apply=dialog->findChild<QQuickItem *>("applyDraftCoordinate");
        auto *raster=dialog->findChild<QQuickItem *>("occupancyImage");
        auto *viewport=dialog->findChild<QQuickItem *>("mapViewport");
        auto *x=dialog->findChild<QObject *>("draftCoordinateX");
        auto *y=dialog->findChild<QObject *>("draftCoordinateY");
        QVERIFY(toggle && add && apply && raster && viewport && x && y);
        MapPreview::Grid grid{20,5,.5,10.,-5.,std::acos(-1.)/2.,QByteArray(100,char(0))};
        dashboard.setMapPreview(grid,{},{},{},{},QStringLiteral("draw"));
        QVERIFY(toggle->setProperty("checked",true));
        QTRY_COMPARE(raster->property("status").toInt(),1);
        const auto hit = [&](double u, double v) {
            const double w=raster->property("paintedWidth").toDouble();
            const double h=raster->property("paintedHeight").toDouble();
            return raster->mapToScene(QPointF((raster->width()-w)/2+u*w,
                                              (raster->height()-h)/2+v*h)).toPoint();
        };
        QSignalSpy appended(&dashboard,&DashboardWidget::draftWaypointAppendRequested);
        QTest::mouseClick(&dashboard,Qt::RightButton,Qt::NoModifier,hit(.5,.5));
        QVERIFY(!apply->isVisible());
        QVERIFY(QMetaObject::invokeMethod(add,"clicked"));
        QTRY_VERIFY(apply->isVisible());
        QTest::mouseClick(&dashboard,Qt::RightButton,Qt::NoModifier,hit(.5,-.15));
        QVERIFY(x->property("text").toString().isEmpty());
        QVERIFY(!apply->isEnabled());
        QTest::mouseClick(&dashboard,Qt::RightButton,Qt::NoModifier,hit(.55,.47));
        QTRY_VERIFY(apply->isEnabled());
        QVERIFY(std::abs(x->property("text").toDouble()-8.675)<.03);
        QVERIFY(std::abs(y->property("text").toDouble()-.5)<.03);
        QCOMPARE(appended.size(),0);
        auto *zoom=dialog->findChild<QObject *>("mapZoomIn");
        QVERIFY(zoom && QMetaObject::invokeMethod(zoom,"clicked"));
        QVERIFY(viewport->setProperty("contentX",70.));
        QVERIFY(viewport->setProperty("contentY",45.));
        QTest::mouseClick(&dashboard,Qt::RightButton,Qt::NoModifier,hit(.45,.52));
        QVERIFY(std::abs(x->property("text").toDouble()-8.8)<.03);
        QVERIFY(std::abs(y->property("text").toDouble()+.5)<.03);
        QCOMPARE(appended.size(),0);
        grid.cells[0]=1;
        dashboard.setMapPreview(grid,{},{},{},{},QStringLiteral("draw"));
        QTRY_VERIFY(!apply->isVisible());
        QCOMPARE(appended.size(),0);
        QVERIFY(QMetaObject::invokeMethod(add,"clicked"));
        QTRY_COMPARE(raster->property("status").toInt(),1);
        QTest::mouseClick(&dashboard,Qt::RightButton,Qt::NoModifier,hit(.45,.52));
        QTRY_VERIFY(apply->isEnabled());
        QVERIFY(QMetaObject::invokeMethod(apply,"clicked"));
        QTRY_COMPARE(appended.size(),1);
        QCOMPARE(appended.front().at(2).toString(),dashboard.draftAppendRevision());
    }

    void nativeDraftHistoryBindsDirectionAndLatestMap()
    {
        DashboardWidget dashboard;
        dashboard.resize(900,600);
        dashboard.show();
        auto *scene=dashboard.rootObject();
        QVERIFY(scene);
        auto *dialog=scene->findChild<QObject *>("mapPreviewDialog");
        auto *open=scene->findChild<QObject *>("navigationButton");
        QVERIFY(dialog && open && QMetaObject::invokeMethod(open,"clicked"));
        QTRY_VERIFY(dialog->property("visible").toBool());
        auto *toggle=dialog->findChild<QObject *>("draftWaypointsToggle");
        auto *undo=dialog->findChild<QQuickItem *>("undoDraftEdit");
        auto *redo=dialog->findChild<QQuickItem *>("redoDraftEdit");
        QVERIFY(toggle && undo && redo);
        MapPreview::Grid grid{10,10,1.,0.,0.,0.,QByteArray(100,char(0))};
        dashboard.setMapPreview(grid, {}, {}, {}, {}, {}, {}, {QStringLiteral("r9"),{{1.,2.}}});
        QVERIFY(toggle->setProperty("checked",true));
        QTRY_VERIFY(redo->isVisible() && redo->isEnabled() && !undo->isEnabled());
        QSignalSpy actions(&dashboard,&DashboardWidget::draftHistoryRequested);
        const auto stale=dashboard.draftRedoRevision();
        grid.cells[17]=char(1);
        dashboard.setMapPreview(grid, {}, {}, {}, {}, {}, {}, {QStringLiteral("r9"),{{1.,2.}}});
        QVERIFY(dashboard.draftRedoRevision()!=stale);
        dashboard.requestDraftHistory(true,stale);
        dashboard.requestDraftHistory(false,dashboard.draftRedoRevision());
        QCOMPARE(actions.size(),0);
        const auto hit=redo->mapToScene(QPointF(redo->width()/2.,redo->height()/2.));
        QTest::mouseClick(&dashboard,Qt::LeftButton,Qt::NoModifier,hit.toPoint());
        QTRY_COMPARE(actions.size(),1);
        QCOMPARE(actions.front(),(QList<QVariant>{true,dashboard.draftRedoRevision()}));
        dashboard.setMapPreview(grid,{},{},{{1.,2.}},QStringLiteral("10"),{},{QStringLiteral("u10"),{}},{});
        QTRY_VERIFY(undo->isEnabled() && !redo->isEnabled());
        const auto current=dashboard.draftUndoRevision();
        dashboard.setMapPreview(grid,{},{},{{1.,2.}},QStringLiteral("10"),{},
                                {QStringLiteral("u10"),{{11.,2.}}},{});
        QVERIFY(!undo->isEnabled());
        dashboard.setMapPreview({},{},{},{},{},{},{QStringLiteral("u10"),{}},{});
        dashboard.requestDraftHistory(false,current);
        QCOMPARE(actions.size(),1);
    }

    void clearDraftRequiresConfirmationBoundToTheCurrentMap()
    {
        DashboardWidget dashboard;
        dashboard.resize(900,640);
        dashboard.show();
        auto *root=dashboard.rootObject();
        QVERIFY(root);
        auto *dialog=root->findChild<QObject *>("mapPreviewDialog");
        auto *open=root->findChild<QObject *>("navigationButton");
        QVERIFY(dialog && open && QMetaObject::invokeMethod(open,"clicked"));
        QTRY_VERIFY(dialog->property("visible").toBool());
        auto *toggle=dialog->findChild<QObject *>("draftWaypointsToggle");
        auto *clear=dialog->findChild<QQuickItem *>("clearDraft");
        auto *confirm=dialog->findChild<QQuickItem *>("confirmClearDraft");
        auto *cancel=dialog->findChild<QQuickItem *>("cancelClearDraft");
        QVERIFY(toggle && clear && confirm && cancel);
        QSignalSpy requests(&dashboard, &DashboardWidget::draftClearRequested);
        auto click=[&](QQuickItem *item) {
            const auto at=item->mapToScene(QPointF(item->width()/2.,item->height()/2.));
            QTest::mouseClick(&dashboard,Qt::LeftButton,Qt::NoModifier,at.toPoint());
        };
        MapPreview::Grid grid{10,10,1.,0.,0.,0.,QByteArray(100,char(0))};
        const QVector<QPointF> points{{1.,2.},{3.,4.}};
        dashboard.setMapPreview(grid,{},{},points,QStringLiteral("21"));
        QVERIFY(toggle->setProperty("checked",true));
        QTRY_VERIFY(clear->isVisible() && clear->isEnabled() && !confirm->isVisible());
        click(clear);
        QTRY_VERIFY(confirm->isVisible() && confirm->isEnabled());
        QCOMPARE(requests.size(),0);
        click(cancel);
        QTRY_VERIFY(!confirm->isVisible() && clear->isVisible());
        QCOMPARE(requests.size(),0);

        click(clear);
        QTRY_VERIFY(confirm->isVisible());
        const auto stale=dashboard.draftClearRevision();
        grid.cells[5]=char(1);
        dashboard.setMapPreview(grid,{},{},points,QStringLiteral("21"));
        QTRY_VERIFY(!confirm->isVisible());
        dashboard.requestDraftClear(stale);
        QCOMPARE(requests.size(),0);

        click(clear);
        QTRY_VERIFY(confirm->isVisible());
        QVERIFY(toggle->setProperty("checked",false));
        QTRY_VERIFY(!confirm->isVisible());
        QVERIFY(toggle->setProperty("checked",true));
        QTRY_VERIFY(clear->isVisible() && !confirm->isVisible());
        click(clear);
        QTRY_VERIFY(confirm->isVisible());
        const auto latest=dashboard.draftClearRevision();
        click(confirm);
        QTRY_COMPARE(requests.size(),1);
        QCOMPARE(requests.front(),QList<QVariant>{latest});
        QCOMPARE(dashboard.draftClearSource(latest),QStringLiteral("21"));
        dashboard.setMapPreview(grid,{},{},{{11.,2.}},QStringLiteral("22"));
        QVERIFY(dashboard.draftClearRevision().isEmpty());
        dashboard.setMapPreview(grid,{},{},QVector<QPointF>(129,QPointF(1.,2.)),QStringLiteral("23"));
        QVERIFY(dashboard.draftClearRevision().isEmpty());
        dashboard.setMapPreview(grid,{},{},points,{});
        QVERIFY(dashboard.draftClearRevision().isEmpty());
        dashboard.requestDraftClear(latest);
        QCOMPARE(requests.size(),1);
    }

    void clearAndHistoryAreSharedAcrossBothViews()
    {
        auto controls = std::make_shared<Robot::Controls>();
        auto sensors = std::make_shared<Robot::Sensors>();
        auto state = std::make_shared<map_service::GetMapResponse>();
        std::mutex grpcMutex, mapMutex;
        NavDialog widgets(controls, sensors, state, grpcMutex, mapMutex);
        const QVector<QPointF> points{{1.,2.},{3.,4.}};
        for (const auto &point : points)
            QVERIFY(widgets.appendDraftWaypoint(point, widgets.draftAppendRevision()));
        const auto idleControls = controls->SerializeAsString();
        DashboardWidget dashboard;
        dashboard.resize(900,640);
        dashboard.show();
        auto *root = dashboard.rootObject();
        QVERIFY(root);
        auto *dialog = root->findChild<QObject *>("mapPreviewDialog");
        auto *open = root->findChild<QObject *>("navigationButton");
        QVERIFY(dialog && open);
        MapPreview::Grid grid{10,10,1.,0.,0.,0.,QByteArray(100,char(0))};
        auto refresh = [&] {
            MapPreview::DraftHistoryChoice undo, redo;
            undo.revision = widgets.draftHistoryTarget(false, undo.target);
            redo.revision = widgets.draftHistoryTarget(true, redo.target);
            dashboard.setMapPreview(grid, {}, {}, widgets.waypointsForPreview(129),
                                    widgets.draftEditRevision(), widgets.draftAppendRevision(), undo, redo);
        };
        connect(&dashboard, &DashboardWidget::mapPreviewRefreshRequested, &widgets, refresh);
        bindLocalDraftHistory(dashboard, &widgets);
        QVERIFY(QMetaObject::invokeMethod(open,"clicked"));
        QTRY_VERIFY(dialog->property("visible").toBool());
        auto *toggle = dialog->findChild<QObject *>("draftWaypointsToggle");
        auto *clear = dialog->findChild<QQuickItem *>("clearDraft");
        auto *confirm = dialog->findChild<QQuickItem *>("confirmClearDraft");
        auto *redo = dialog->findChild<QQuickItem *>("redoDraftEdit");
        auto *undo = dialog->findChild<QQuickItem *>("undoDraftEdit");
        QVERIFY(toggle && clear && confirm && undo && redo);
        QVERIFY(toggle->setProperty("checked",true));
        auto click = [&](QQuickItem *item) {
            const auto at = item->mapToScene(QPointF(item->width()/2.,item->height()/2.));
            QTest::mouseClick(&dashboard, Qt::LeftButton, Qt::NoModifier, at.toPoint());
        };

        QTRY_VERIFY(clear->isVisible() && clear->isEnabled());
        click(clear);
        QTRY_VERIFY(confirm->isVisible());
        grid.cells[12] = char(1); // Changed since the dialog opened; not refreshed yet.
        click(confirm);
        QCOMPARE(widgets.waypointsForPreview(129), points);
        QCOMPARE(controls->SerializeAsString(), idleControls);
        QTRY_VERIFY(clear->isVisible() && clear->isEnabled() && !confirm->isVisible());

        click(clear);
        QTRY_VERIFY(confirm->isVisible() && confirm->isEnabled());
        click(confirm);
        QTRY_VERIFY(widgets.waypointsForPreview(129).isEmpty());
        QCOMPARE(controls->SerializeAsString(), idleControls);
        // Exercise the same Widgets slot as the Undo button while the legacy
        // editor stays closed; the test never starts polling or any transport.
        QVERIFY(QMetaObject::invokeMethod(&widgets, "undoGoals"));
        QCOMPARE(widgets.waypointsForPreview(129), points);
        QCOMPARE(controls->SerializeAsString(), idleControls);
        refresh();
        QTRY_VERIFY(redo->isEnabled());
        click(redo);
        QTRY_VERIFY(widgets.waypointsForPreview(129).isEmpty());
        QCOMPARE(controls->SerializeAsString(), idleControls);
        QTRY_VERIFY(undo->isEnabled());
        click(undo);
        QTRY_COMPARE(widgets.waypointsForPreview(129), points);
        QCOMPARE(controls->SerializeAsString(), idleControls);
    }

    void movedRowStaysSelectedAndRowsShareWidgetsUndo()
    {
        auto controls = std::make_shared<Robot::Controls>();
        auto sensors = std::make_shared<Robot::Sensors>();
        auto state = std::make_shared<map_service::GetMapResponse>();
        std::mutex grpcMutex, mapMutex;
        NavDialog widgets(controls, sensors, state, grpcMutex, mapMutex);
        const QPointF a(1.,2.), b(3.,4.), c(5.,6.), d(7.,8.);
        const QVector<QPointF> original{a,b,c};
        for (const auto &point : original)
            QVERIFY(widgets.appendDraftWaypoint(point, widgets.draftAppendRevision()));
        const auto idle = controls->SerializeAsString();
        DashboardWidget dashboard;
        dashboard.resize(900,640);
        dashboard.show();
        auto *root = dashboard.rootObject();
        QVERIFY(root);
        auto *dialog = root->findChild<QObject *>("mapPreviewDialog");
        auto *open = root->findChild<QObject *>("navigationButton");
        QVERIFY(dialog && open);
        const MapPreview::Grid grid{10,10,1.,0.,0.,0.,QByteArray(100,char(0))};
        auto refresh = [&] {
            dashboard.setMapPreview(grid,{},{},widgets.waypointsForPreview(129),
                                    widgets.draftEditRevision(),widgets.draftAppendRevision());
        };
        connect(&dashboard,&DashboardWidget::mapPreviewRefreshRequested,&widgets,refresh);
        bindLocalDraftRows(dashboard,&widgets);
        QVERIFY(QMetaObject::invokeMethod(open,"clicked"));
        QTRY_VERIFY(dialog->property("visible").toBool());
        auto *toggle = dialog->findChild<QObject *>("draftWaypointsToggle");
        auto *down = dialog->findChild<QQuickItem *>("moveDraftWaypointDown");
        auto *up = dialog->findChild<QQuickItem *>("moveDraftWaypointUp");
        auto *remove = dialog->findChild<QQuickItem *>("removeDraftWaypoint");
        QVERIFY(toggle && up && down && remove);
        QVERIFY(toggle->setProperty("checked",true));
        QVERIFY(dialog->setProperty("selectedDraftWaypoint",0));
        auto click = [&](QQuickItem *item) {
            const auto at = item->mapToScene(QPointF(item->width()/2.,item->height()/2.));
            QTest::mouseClick(&dashboard,Qt::LeftButton,Qt::NoModifier,at.toPoint());
        };
        auto selected = [&] { return dialog->property("selectedDraftWaypoint").toInt(); };
        QTRY_VERIFY(down->isVisible() && down->isEnabled());
        click(down);
        QCOMPARE(widgets.waypointsForPreview(129),(QVector<QPointF>{b,a,c}));
        QCOMPARE(selected(),1);
        QCOMPARE(controls->SerializeAsString(),idle);
        QVERIFY(down->isEnabled());
        click(down);
        QCOMPARE(widgets.waypointsForPreview(129),(QVector<QPointF>{b,c,a}));
        QCOMPARE(selected(),2);
        QVERIFY(!down->isEnabled() && up->isEnabled());
        QCOMPARE(controls->SerializeAsString(),idle);

        // The underlying Widgets draft now differs from the displayed revision.
        QVERIFY(widgets.appendDraftWaypoint(d,widgets.draftAppendRevision()));
        click(up);
        click(remove);
        QCOMPARE(widgets.waypointsForPreview(129),(QVector<QPointF>{b,c,a,d}));
        QCOMPARE(controls->SerializeAsString(),idle);
        refresh();
        QCOMPARE(selected(),-1);
        QVERIFY(dialog->setProperty("selectedDraftWaypoint",2));
        QVERIFY(remove->isEnabled());
        click(remove);
        QCOMPARE(widgets.waypointsForPreview(129),(QVector<QPointF>{b,c,d}));
        QCOMPARE(selected(),-1);
        QCOMPARE(controls->SerializeAsString(),idle);
        QVERIFY(QMetaObject::invokeMethod(&widgets,"undoGoals"));
        QCOMPARE(widgets.waypointsForPreview(129),(QVector<QPointF>{b,c,a,d}));
        QVERIFY(QMetaObject::invokeMethod(&widgets,"undoGoals"));
        QCOMPARE(widgets.waypointsForPreview(129),(QVector<QPointF>{b,c,a}));
        QVERIFY(QMetaObject::invokeMethod(&widgets,"undoGoals"));
        QCOMPARE(widgets.waypointsForPreview(129),(QVector<QPointF>{b,a,c}));
        QVERIFY(QMetaObject::invokeMethod(&widgets,"undoGoals"));
        QCOMPARE(widgets.waypointsForPreview(129),original);
        QCOMPARE(controls->SerializeAsString(),idle);
    }

    void draftWaypointsAreBoundedAndKeepLegacyOrdinal()
    {
        const MapPreview::Grid grid{2,2,1.,0.,0.,0.,QByteArray(4,char(0))};
        QVector<QPointF> draft(130,QPointF(1.,1.));
        draft[0]=QPointF(0.,std::numeric_limits<double>::infinity());
        const auto snapshot=MapPreview::projectWaypoints(grid,draft);
        const auto points=snapshot.value("points").toList();
        QVERIFY(snapshot.value("more").toBool());
        QCOMPARE(points.size(),127);
        QCOMPARE(points.front().toMap().value("ordinal").toInt(),2);
        QCOMPARE(points.back().toMap().value("ordinal").toInt(),128);
    }

    void nativeZoneLayersAreIndependent()
    {
        DashboardWidget dashboard;
        QCOMPARE(dashboard.status(),QQuickWidget::Ready);
        dashboard.resize(896,580);
        dashboard.show();
        auto *scene=dashboard.rootObject();
        auto *dialog=scene->findChild<QObject *>("mapPreviewDialog");
        auto *openMap=scene->findChild<QObject *>("navigationButton");
        QVERIFY(dialog && openMap);
        QSignalSpy nav(&dashboard,&DashboardWidget::navigationRequested);
        QSignalSpy invites(&dashboard,&DashboardWidget::discoveryInviteRequested);
        QSignalSpy video(&dashboard,&DashboardWidget::videoSourceRequested);
        QSignalSpy layersChanged(&dashboard,&DashboardWidget::mapLayersChanged);
        QVERIFY(QMetaObject::invokeMethod(openMap,"clicked"));
        QTRY_VERIFY(dialog->property("visible").toBool());
        // Rotated 10m × 10m grid, world (-localY+10, localX+20).
        MapPreview::Grid grid{10,10,1.,10.,20.,M_PI_2,QByteArray(100,char(0))};
        const quint64 idA=9007199254740992ULL, idB=idA+1;
        const auto polygon=[](QVector<QPointF> points) { return QPolygonF(points); };
        MapPreview::Zone a{idA,QStringLiteral("Alpha"),QColor("#329c65"),
            polygon({{9,21},{9,24},{6,24},{6,21}}),QPointF(7.5,22.5),
            {{idB,polygon({{8,24},{7,24}})},{idA,polygon({{8,22}})},{quint64(9007199254740994ULL),polygon({{8,22}})}}};
        MapPreview::Zone b{idB,QStringLiteral("Beta"),QColor("#5c65cb"),
            polygon({{9,24},{9,28},{6,28},{6,24}}),QPointF(7.5,26),{}};
        dashboard.setMapPreview(grid,{},{a,b});
        const auto model=dashboard.property("mapLayers").toMap();
        const auto zones=model.value("zones").toList(), passages=model.value("passages").toList();
        QCOMPARE(zones.size(),2);
        QCOMPARE(zones[0].toMap().value("id").toString(),QString::number(idA));
        QCOMPARE(zones[1].toMap().value("id").toString(),QString::number(idB));
        QCOMPARE(passages.size(),1);
        QCOMPARE(passages[0].toMap().value("targetId").toString(),QString::number(idB));
        const auto first=zones[0].toMap().value("polygon").toList().front().toPointF();
        QVERIFY(std::abs(first.x()-.1)<1e-12 && std::abs(first.y()-.9)<1e-12);
        QCOMPARE(layersChanged.size(),1);
        dashboard.setMapPreview(grid,{true,7.0,22.0,true,0.},{a,b});
        QCOMPARE(layersChanged.size(),1); // A pose tick does not repaint contours.

        auto *pane=dialog->findChild<QQuickItem *>("mapViewport");
        auto *panel=dialog->findChild<QObject *>("zoneLayerPanel");
        auto *expander=dialog->findChild<QObject *>("zoneLayerToggle");
        auto *overlay=dialog->findChild<QQuickItem *>("mapZoneOverlay");
        QVERIFY(pane && panel && expander && overlay);
        QVERIFY(!panel->property("visible").toBool());
        QVERIFY(dialog->setProperty("zoom",2.0));
        QVERIFY(expander->setProperty("checked",true));
        QTRY_VERIFY(panel->property("visible").toBool());
        QTRY_VERIFY(overlay->isVisible());
        QCoreApplication::processEvents();
        const auto transform=[&] {
            return QVariantList{dialog->property("zoom"),pane->property("contentX"),pane->property("contentY"),
                                overlay->property("mapRect")};
        };
        const QStringList controls{QStringLiteral("zoneContours"),QStringLiteral("zoneFill"),
                                   QStringLiteral("zoneNames"),QStringLiteral("zonePassages")};
        const QStringList visibleProps{QStringLiteral("showContours"),QStringLiteral("showFill"),
                                       QStringLiteral("showNames"),QStringLiteral("showPassages")};
        for (const auto &name:controls) {
            auto *check=panel->findChild<QObject *>(name);
            QVERIFY(check && check->setProperty("checked",false));
        }
        const auto blank=dashboard.grabFramebuffer();
        QVERIFY(!blank.isNull());
        const double scrollY=pane->property("contentHeight").toDouble()-pane->height();
        QVERIFY(scrollY>0.0);
        QVERIFY(pane->setProperty("contentX",std::floor(pane->width()*.50)));
        QVERIFY(pane->setProperty("contentY",std::floor(scrollY*.925)));
        QVERIFY(!dashboard.grabFramebuffer().isNull());
        const auto initial=transform();
        QVERIFY(initial[2].toDouble()>0.0);
        for (int i=0;i<controls.size();++i) {
            auto *check=panel->findChild<QObject *>(controls[i]);
            QVERIFY(check->setProperty("checked",true));
            for (int j=0;j<visibleProps.size();++j)
                QCOMPARE(overlay->property(visibleProps[j].toLatin1().constData()).toBool(),i==j);
            QCOMPARE(transform(),initial);
            // Turn the popover off for the pixel comparison; it covers part of the viewport.
            QVERIFY(expander->setProperty("checked",false));
            const auto local=QRectF(overlay->mapToScene(QPointF(0,0)),QSizeF(overlay->width(),overlay->height())).toRect();
            const auto image=dashboard.grabFramebuffer().copy(local);
            QVERIFY(check->setProperty("checked",false));
            QTRY_VERIFY(dashboard.grabFramebuffer().copy(local)!=image);
            QCOMPARE(transform(),initial);
            QVERIFY(expander->setProperty("checked",true));
        }
        QCOMPARE(nav.size(),0);
        QCOMPARE(invites.size(),0);
        QCOMPARE(video.size(),0);
        dashboard.setMapPreview({}, {}, {a,b});
        QVERIFY(dashboard.property("mapLayers").toMap().value("zones").toList().isEmpty());
        QTRY_VERIFY(!overlay->isVisible());
    }

    void corruptZoneGeometryDoesNotInventPassages()
    {
        const MapPreview::Grid grid{16,16,1.,0.,0.,0.,QByteArray(256,char(0))};
        const auto polygon=[](QVector<QPointF> points) { return QPolygonF(points); };
        const QPolygonF region=polygon({{1,1},{5,1},{5,2},{2,2},{2,5},{1,5}});
        const MapPreview::Zone ok{11,QStringLiteral("Concave"),QColor(Qt::green),region,
            QPointF(4,4),{{12,polygon({{2,2},{2,3}})}}};
        MapPreview::Zone corrupt{12,QStringLiteral("Broken"),QColor(Qt::red),
            polygon({{8,2},{9,2},{9,std::numeric_limits<double>::quiet_NaN()}}),std::nullopt,{}};
        auto snapshot=MapPreview::projectZones(grid,{ok,corrupt});
        const auto visible=snapshot.value("zones").toList();
        QCOMPARE(visible.size(),1);
        QVERIFY(snapshot.value("passages").toList().isEmpty());
        const auto label=visible.front().toMap().value("labelAt").toPointF();
        QVERIFY(region.containsPoint({label.x()*16.,(1.-label.y())*16.},Qt::OddEvenFill));
        corrupt.polygon=polygon({{8,2},{9,2},{9,3}});
        snapshot=MapPreview::projectZones(grid,{ok,corrupt,corrupt});
        QCOMPARE(snapshot.value("zones").toList().size(),1);
        QVERIFY(snapshot.value("passages").toList().isEmpty());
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

    void compactBaseDetailsRemainsReachable()
    {
        DashboardWidget dashboard;
        QCOMPARE(dashboard.status(), QQuickWidget::Ready);
        dashboard.resize(540, 440);
        dashboard.show();
        dashboard.setTelemetry(QStringLiteral("Test robot"), QStringLiteral("Base: stopped"),
                               QStringLiteral("Velocity frame: base_link"), QStringLiteral("—"),
                               0, false, QString());
        QSignalSpy videoRequests(&dashboard, &DashboardWidget::videoSourceRequested);
        auto *root = dashboard.rootObject();
        auto *button = root->findChild<QQuickItem *>("baseDetailsButton");
        auto *dialog = root->findChild<QObject *>("baseDetailsDialog");
        QVERIFY(button && dialog);
        const auto inside = [&](QQuickItem *item) {
            const auto r = item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
            return !r.isEmpty() && QRectF(0, 0, dashboard.width(), dashboard.height()).contains(r);
        };
        for (const auto &status : {QString(), QStringLiteral("Executing a local route")}) {
            dashboard.setNavigationStatus(status);
            QTRY_VERIFY(inside(button));
            QTest::mouseClick(&dashboard, Qt::LeftButton, Qt::NoModifier,
                              button->mapToScene(QPointF(button->width()/2, button->height()/2)).toPoint());
            QTRY_VERIFY(dialog->property("visible").toBool());
            QVERIFY(QMetaObject::invokeMethod(dialog, "close"));
            QTRY_VERIFY(!dialog->property("visible").toBool());
        }
        const auto *connectButton = root->findChild<QQuickItem *>("connectionButton");
        const auto *infoButton = root->findChild<QQuickItem *>("robotInfoButton");
        const auto *mapButton = root->findChild<QQuickItem *>("navigationButton");
        QVERIFY(connectButton && infoButton && mapButton);
        for (const int width : {619, 620, 940, 540}) {
            dashboard.resize(width, width == 940 ? 600 : 440);
            QTRY_COMPARE(root->size().toSize(), dashboard.size());
            QTRY_VERIFY(inside(button));
            QTRY_VERIFY(std::abs(connectButton->y() - mapButton->y()) < 0.5);
            if (width < 620)
                QTRY_VERIFY(infoButton->y() > connectButton->y());
            else
                QTRY_VERIFY(std::abs(connectButton->y() - infoButton->y()) < 0.5);
        }
        const auto navigatesTo = [&](Qt::KeyboardModifier modifier, int key) {
            auto *battery = root->findChild<QQuickItem *>("batteryButton");
            if (!battery)
                return false;
            battery->forceActiveFocus();
            dashboard.setFocus(Qt::OtherFocusReason);
            for (int i = 0; i < 20; ++i) {
                if (button->hasActiveFocus())
                    return true;
                QTest::keyClick(&dashboard, static_cast<Qt::Key>(key), modifier);
                QCoreApplication::processEvents();
            }
            return false;
        };
        QVERIFY(navigatesTo(Qt::NoModifier, Qt::Key_Tab));
        QVERIFY(navigatesTo(Qt::ShiftModifier, Qt::Key_Backtab));
        QTest::keyClick(&dashboard, Qt::Key_Space);
        QTRY_VERIFY(dialog->property("visible").toBool());
        QCOMPARE(videoRequests.count(), 0);
    }

    void baseDetailsStayCurrentWhileOpen()
    {
        DashboardWidget dashboard;
        QCOMPARE(dashboard.status(), QQuickWidget::Ready);
        dashboard.resize(540, 440);
        dashboard.show();
        auto *scene = dashboard.rootObject();
        auto *button = scene->findChild<QQuickItem *>("baseDetailsButton");
        auto *dialog = scene->findChild<QObject *>("baseDetailsDialog");
        QVERIFY(button && dialog);
        const auto showStatus = [&](const QString &status, const QString &details) {
            dashboard.setTelemetry(QStringLiteral("Test robot"), status, details,
                                   QStringLiteral("—"), 0, false, QString());
        };
        const auto velocity = QStringLiteral("Base: moving | v: 0.25 0.00 0.00 m/s");
        const auto diagnostics = QStringLiteral("Base: moving\nNot control permission\nVelocity frame: base_link");
        showStatus(velocity, diagnostics);
        QTRY_VERIFY(button->isVisible() && button->width() > 0);
        const auto click = button->mapToScene(QPointF(button->width()/2, button->height()/2));
        QTest::mouseClick(&dashboard, Qt::LeftButton, Qt::NoModifier, click.toPoint());
        QTRY_VERIFY(dialog->property("visible").toBool());
        auto *content = dialog->findChild<QObject *>("detailsText");
        QVERIFY(content && content->property("readOnly").toBool());
        QTRY_COMPARE(content->property("text").toString(),
                     velocity + QStringLiteral("\nNot control permission\nVelocity frame: base_link"));
        showStatus(QStringLiteral("Base: telemetry stale"), QStringLiteral("No new telemetry"));
        QTRY_COMPARE(content->property("text").toString(),
                     QStringLiteral("Base: telemetry stale\nNo new telemetry"));
        showStatus(QStringLiteral("Base: no odometry"), QStringLiteral("No current odometry"));
        QTRY_COMPARE(content->property("text").toString(),
                     QStringLiteral("Base: no odometry\nNo current odometry"));
        showStatus(QStringLiteral("Base: disconnected"), QString());
        QTRY_COMPARE(content->property("text").toString(), QStringLiteral("Base: disconnected"));
        QVERIFY(QMetaObject::invokeMethod(dialog, "close"));
        QTRY_VERIFY(!dialog->property("visible").toBool());
    }

    void robotInfoPreviewRequiresCurrentDescriptor()
    {
        Robot::Sensors sensors;
        using namespace std::chrono_literals;
        const auto now = Telemetry::Clock::now();
        Telemetry::Receipt r{now, "local", true, true};
        QVERIFY(!RobotInfoPreview::current(r, sensors, now, true));
        sensors.mutable_robot_info()->set_robot_id("first");
        QVERIFY(!RobotInfoPreview::current({}, sensors, now, true));
        QVERIFY(!RobotInfoPreview::current(r, sensors, now - 1ms, true));
        QVERIFY(!RobotInfoPreview::current(r, sensors, now + 3001ms, true));
        QCOMPARE(RobotInfoPreview::current(r, sensors, now, true), &sensors.robot_info());
        r.authenticated = false;
        QVERIFY(!RobotInfoPreview::current(r, sensors, now, true));
        QCOMPARE(RobotInfoPreview::current(r, sensors, now, false), &sensors.robot_info());
        sensors.clear_robot_info();
        QVERIFY(!RobotInfoPreview::current(r, sensors, now, false));
    }

    void openRobotInfoRefreshesUntilClosed()
    {
        DashboardWidget dashboard;
        QCOMPARE(dashboard.status(), QQuickWidget::Ready);
        dashboard.resize(860, 540);
        dashboard.show();
        auto *scene = dashboard.rootObject();
        auto *button = scene->findChild<QObject *>("robotInfoButton");
        auto *dialog = scene->findChild<QObject *>("robotDetailsDialog");
        QVERIFY(button && dialog);
        QString received = QStringLiteral("First robot");
        int requests = 0;
        connect(&dashboard, &DashboardWidget::robotInfoRequested, [&] {
            ++requests;
            dashboard.setRobotDetails(received);
        });
        QVERIFY(QMetaObject::invokeMethod(button, "clicked"));
        QTRY_VERIFY(dialog->property("visible").toBool());
        auto *content = dialog->findChild<QObject *>("detailsText");
        QVERIFY(content);
        QCOMPARE(content->property("text").toString(), received);
        received = QStringLiteral("No v2 robot descriptor received");
        QTRY_COMPARE_WITH_TIMEOUT(content->property("text").toString(), received, 1500);
        received = QStringLiteral("Second robot");
        QTRY_COMPARE_WITH_TIMEOUT(content->property("text").toString(), received, 1500);
        QVERIFY(QMetaObject::invokeMethod(dialog, "close"));
        QTRY_VERIFY(!dialog->property("visible").toBool());
        const int closedCount = requests;
        QTest::qWait(650);
        QCOMPARE(requests, closedCount);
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
