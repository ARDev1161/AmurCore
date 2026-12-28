#include <cmath>
#include <stdexcept>
#include <QDir>
#include "amurcore.h"
#include "network/tls_credentials.h"
#include <chrono>
#include "logic/batteryindicator.h"
#include "logic/basestatus.h"
#include "logic/speechwidget.h"
#include "logic/chatwidget.h"
#include "logic/robotaudiowidget.h"
#include <QDockWidget>
#include "ui_AmurCore.h"

AmurCore::AmurCore(QWidget *parent) :
    QMainWindow(parent),
    ui(new Ui::AmurCore)
{
    ui->setupUi(this);

    config = std::make_unique<ConfigProcessor>(configName); // Load config file
    fillFieldsByConfig(); // Fill fields by config file

    this->initialize();
}

AmurCore::~AmurCore()
{
    delete amurLogic;          // uses controls/sensors and the server mutex
    delete joystickController;
    if (captureState) {
        captureState->stop.store(true);
    }
    capture.release();
    delete ui;
}

void AmurCore::fillFieldsByConfig()
{
    std::string ip ;
    // int result = config->searchString("Amur.Network.address", ip);
    // if(ip != ""){
    //     this->address = ip;
    // }
}

void AmurCore::initialize()
{
    controls = std::make_shared<Controls>();
    sensors = std::make_shared<Sensors>();
    map = std::make_shared<map_service::GetMapResponse>();

    camHolder = std::make_shared<CamSettingsHolder>();
    joyState = std::make_shared<JoyState>();
    joystickDialog = new JoystickDialog(joyState, this);

    repo = std::make_shared<RobotRepository>("myRobots.db");
    if (!repo->openDatabase()) {
        throw std::runtime_error("Cannot open myRobots.db; check permissions and SQLite driver");
    }

    network = std::make_shared<NetworkController>(controls, sensors, map); // TODO - add robot id & &<vector> of robots id
    try {
        const auto tls = rc::transport::loadTlsMaterial(*config);
        authenticatedNetwork_ = tls.has_value();
        insecureControl_ = !authenticatedNetwork_;
        if (auto &server = network->getServerInstance())
            server->setInsecureControl(insecureControl_);
        if (insecureControl_)
            qWarning() << "INSECURE: no TLS configured; plaintext robots may be driven and navigated";
        // Mixed fleet: with TLS configured, plaintext robots are served on a second port
        // (Amur.Network.insecure_port, default grpcPort+1, 0 = disabled). Discovery tells each
        // robot which port to use, so robots need no configuration.
        int insecurePort = grpcPort + 1;
        config->searchInt("Amur.Network.insecure_port", insecurePort);
        std::vector<NetworkController::Listener> listeners;
        if (tls) {
            listeners.emplace_back(address_mask, rc::transport::makeTlsServerCredentials(*tls));
            if (insecurePort > 0) {
                listeners.emplace_back("0.0.0.0:" + std::to_string(insecurePort),
                                       grpc::InsecureServerCredentials());
                network->setInsecurePort(insecurePort);
                insecureControl_ = true;
                if (auto &server = network->getServerInstance())
                    server->setInsecureControl(true);
                qWarning() << "Plaintext robots accepted on port" << insecurePort;
            }
        } else {
            listeners.emplace_back(address_mask, grpc::InsecureServerCredentials());
        }
        if (network->runServer(listeners) == 0)
            network->runArpingService(arpPort, grpcPort, arpHeader);
    } catch (const std::exception &error) {
        qCritical() << "Network configuration rejected:" << error.what();
    }
    connect(network.get(), &NetworkController::sensorsUpdated, this, &AmurCore::onSensorsUpdated);
    connectDialog = new ConnectDialog(this, network, repo);
    statusLabel = new QLabel(statusMessage, this);
    ui->statusbar->addPermanentWidget(statusLabel);
    batteryIndicator = new BatteryIndicator(this);
    ui->statusbar->addPermanentWidget(batteryIndicator);
    baseStatusLabel = new QLabel(this);
    baseStatusLabel->setObjectName("baseStatusLabel");
    baseStatusLabel->setText(BaseStatus::present(BaseStatus::Availability::Disconnected).text);
    ui->statusbar->addPermanentWidget(baseStatusLabel);
    videoFormatLabel = new QLabel(this);
    videoFormatLabel->setObjectName("videoFormatLabel");
    videoFormatLabel->hide();
    ui->statusbar->addPermanentWidget(videoFormatLabel);

    std::mutex& mapMutex = network->getServerInstance()->getMapMutex(); // MapStream mutex
    grpcMutex = &network->getServerInstance()->getMutex(); // DataStreamExchange mutex

    int deadmanButton = -1;
    if (config->searchInt("Amur.Logic.deadman_button", deadmanButton) != EXIT_SUCCESS)
        deadmanButton = -1;
    amurLogic = new Logic(joyState, controls, sensors, *grpcMutex,
                        network->getServerInstance()->getTeleopIntent(), deadmanButton);
    navigationDialog = new NavDialog(controls, sensors, map, *grpcMutex, mapMutex, this);
    robotInfoDialog = new RobotInfoDialog(this);  // child: closing the main window quits

    // Operator text spoken by the active robot (TTS), docked under the video.
    speechWidget = new SpeechWidget(controls, sensors, *grpcMutex, this);
    speechDock = new QDockWidget(tr("Speech"), this);
    speechDock->setObjectName("speechDock");
    speechDock->setWidget(speechWidget);
    addDockWidget(Qt::BottomDockWidgetArea, speechDock);
    ui->action_Speech->setCheckable(true);
    ui->action_Speech->setChecked(true);
    connect(ui->action_Speech, &QAction::toggled, speechDock, &QDockWidget::setVisible);
    connect(speechDock, &QDockWidget::visibilityChanged, ui->action_Speech, [this](bool visible) {
        if (!isMinimized()) ui->action_Speech->setChecked(visible);
    });

    // Text dialogue with the active robot (e.g. robot_planner nl_goal + LLM).
    chatWidget = new ChatWidget(controls, sensors, *grpcMutex, this);
    chatDock = new QDockWidget(tr("Chat"), this);
    chatDock->setObjectName("chatDock");
    chatDock->setWidget(chatWidget);
    addDockWidget(Qt::BottomDockWidgetArea, chatDock);
    // Side by side with Speech (not tabbed): both can be open at once.
    splitDockWidget(speechDock, chatDock, Qt::Horizontal);
    ui->action_Chat->setCheckable(true);
    ui->action_Chat->setChecked(true);
    connect(ui->action_Chat, &QAction::toggled, chatDock, &QDockWidget::setVisible);
    connect(chatDock, &QDockWidget::visibilityChanged, ui->action_Chat, [this](bool visible) {
        if (!isMinimized()) ui->action_Chat->setChecked(visible);
    });

    // Robot microphone: Listen on/off and the local playback volume, under Speech.
    robotAudioWidget = new RobotAudioWidget(controls, sensors, *grpcMutex, this);
    robotAudioDock = new QDockWidget(tr("Robot audio"), this);
    robotAudioDock->setObjectName("robotAudioDock");
    robotAudioDock->setWidget(robotAudioWidget);
    addDockWidget(Qt::BottomDockWidgetArea, robotAudioDock);
    splitDockWidget(speechDock, robotAudioDock, Qt::Vertical);
    ui->action_RobotAudio->setCheckable(true);
    ui->action_RobotAudio->setChecked(true);
    connect(ui->action_RobotAudio, &QAction::toggled, robotAudioDock, &QDockWidget::setVisible);
    connect(robotAudioDock, &QDockWidget::visibilityChanged, ui->action_RobotAudio, [this](bool visible) {
        if (!isMinimized()) ui->action_RobotAudio->setChecked(visible);
    });

    connMenu();
    setupVideoControls();
    if (!sensorsUpdateTimer) {
        sensorsUpdateTimer = new QTimer(this);
        sensorsUpdateTimer->setInterval(200);
        connect(sensorsUpdateTimer, &QTimer::timeout, this, [this]() {
            // Poll the monotonic receipt age even when the transport goes silent.
            updateBatteryStatus();
            updateBaseStatus();
            if (!sensorsUpdatePending.exchange(false)) {
                return;
            }
            if (!sensors) {
                return;
            }
            std::string pipeline;
            if (grpcMutex) {
                std::unique_lock<std::mutex> lock(*grpcMutex);
                pipeline = sensors->video_stream().pipeline();
            } else {
                pipeline = sensors->video_stream().pipeline();
            }
            if (pipeline != videoStreamPipeline) {
                videoStreamPipeline = pipeline;
                startCap();
            }
            updateVideoSources();
        });
        sensorsUpdateTimer->start();
    }
    startTimer();
    startCap();
}

void AmurCore::connMenu()
{

    // File menu
    connect(ui->action_Joystick, SIGNAL(triggered()), this, SLOT(joystickDialogOpen()));
    connect(ui->actionE_xit, SIGNAL(triggered(bool)), this, SLOT(close()));

    // Robot menu
    connect(ui->action_Connect, SIGNAL(triggered()), this, SLOT(connectDialogOpen()));
    connect(ui->action_Reboot, SIGNAL(triggered()), this, SLOT(robotReboot()));
    connect(ui->action_Halt, SIGNAL(triggered()), this, SLOT(robotHalt()));
    connect(ui->actionCamera, SIGNAL(triggered()), this, SLOT(calibDialogOpen()));
    connect(ui->action_Navigation, SIGNAL(triggered()), this, SLOT(mapDialogOpen()));
    connect(ui->actionRobot_Info, SIGNAL(triggered()), this, SLOT(robotInfoDialogOpen()));
}

void AmurCore::joystickDialogOpen()
{
    // Do not teleoperate while the operator moves sticks for calibration.
    if (joystickController) joystickController->stop();
    joystickDialog->exec();
    // Both OK and Cancel require a fresh sample/deadman release.
    fetchJoystickId();
}

void AmurCore::connectDialogOpen()
{
//    if(tcpThread == nullptr){
//       tcpThread = new TCP(controls, sensors, hostName);
//       tcpThread->addThread();
//    }

    // Non-modal: on Wayland a modal dialog can end up minimized or behind the main
    // window (no QWindow::requestActivate), and the main window then ignores the mouse.
    connectDialog->show();
    connectDialog->raise();
    connectDialog->activateWindow();
}

void AmurCore::calibDialogOpen()
{
    CamCalibrate *calibDialog;
    calibDialog = new CamCalibrate(&sourceMat, camHolder, this);

    connect(this, &AmurCore::timeout, calibDialog, &CamCalibrate::frameUpdate);
    connect(calibDialog, &CamCalibrate::finished, calibDialog, &CamCalibrate::deleteLater);

    // Collect calibration images without the current undistortion, but keep
    // the previous calibration if the dialog is closed without a new run.
    const bool wasReady = camHolder->getReady();
    if (wasReady)
        camHolder->setReady(false);

    calibDialog->exec();
    if (wasReady && !calibDialog->calibrationStarted())
        camHolder->setReady(true);
}

void AmurCore::mapDialogOpen()
{
    navigationDialog->show(); // Немодальное открытие
}

void AmurCore::robotInfoDialogOpen()
{
    rc::api::v2::RobotInfo info;
    if (sensors) {
        std::unique_lock<std::mutex> lock;
        if (grpcMutex) {
            lock = std::unique_lock<std::mutex>(*grpcMutex);
        }
        if (sensors->has_robot_info()) {
            info.CopyFrom(sensors->robot_info());
        }
    }
    robotInfoDialog->setRobotInfo(info);
    robotInfoDialog->show(); // Немодальное открытие
}

void AmurCore::resizeEvent(QResizeEvent *event)
{    
    QMainWindow::resizeEvent(event);
    outMat(outputMat);
    if (videoSourceCombo && !updatingVideoSources) {
        if (!videoConfigTimer) {
            videoConfigTimer = new QTimer(this);
            videoConfigTimer->setSingleShot(true);
            connect(videoConfigTimer, &QTimer::timeout, this, &AmurCore::applyVideoSelection);
        }
        videoConfigTimer->start(250);
    }
}

void AmurCore::robotHalt()
{
    std::unique_lock<std::mutex> lock;
    if (grpcMutex) {
        lock = std::unique_lock<std::mutex>(*grpcMutex);
    }
    controls->mutable_system()->set_haltflag(true);
}

void AmurCore::robotReboot()
{
    std::unique_lock<std::mutex> lock;
    if (grpcMutex) {
        lock = std::unique_lock<std::mutex>(*grpcMutex);
    }
    controls->mutable_system()->set_restartflag(true);
}

void AmurCore::onSensorsUpdated()
{
    sensorsUpdatePending.store(true);
}

void AmurCore::fetchJoystickId()
{
    {
        std::lock_guard<std::mutex> lock(*joyState->mutex);
        ++joyState->generation;
        joyState->connected = false;
        joyState->sample_time = {};
    }
    delete joystickController;
    joystickController = new Joystick(joyState, this);
    joystickController->start();
}

void AmurCore::startTimer()
{
    tmrTimer = new QTimer(this);
    connect(tmrTimer,SIGNAL(timeout()),this,SLOT(frameUpdate()));
    connect(tmrTimer, &QTimer::timeout, this, &AmurCore::timeout);
    tmrTimer->start(loopTime); //msec
}

void AmurCore::startCap()
{
    capture.release();
    if (captureState) {
        captureState->stop.store(true);
        captureState.reset();
    }
    // Do not display or calibrate a stale frame after a stream change.
    sourceMat.release();
    undistortedMat.release();
    const QString assets = qEnvironmentVariable("AMURCORE_ASSET_DIR", "data");
    outputMat = imread(QDir(assets).filePath("images/no_picture.jpeg").toStdString());
    outMat(outputMat);
    if (videoStreamPipeline.empty()) {
        return;
    }

    // cv::VideoCapture::open cannot be interrupted, and some GStreamer sources
    // (udpsrc without data) ignore CAP_PROP_OPEN_TIMEOUT_MSEC. Each hung open
    // keeps one thread and its pipeline; cap them instead of adding one per
    // pipeline change.
    static std::atomic<int> liveCaptureThreads{0};
    constexpr int kMaxCaptureThreads = 3;
    if (liveCaptureThreads.load() >= kMaxCaptureThreads) {
        static bool warned = false;
        if (!warned) {
            qWarning() << "Video: previous capture pipelines are still opening; will retry";
            warned = true;
        }
        // Not applied: the sensors timer sees a changed pipeline again and retries.
        videoStreamPipeline.clear();
        return;
    }

    const std::string pipeline = videoStreamPipeline;
    auto state = std::make_shared<CaptureState>();
    captureState = state;

    ++liveCaptureThreads;
    std::thread([state, pipeline]() {
        struct Live { ~Live() { --liveCaptureThreads; } } live;
        cv::VideoCapture localCapture;
        localCapture.set(cv::CAP_PROP_OPEN_TIMEOUT_MSEC, 2000);
        localCapture.set(cv::CAP_PROP_READ_TIMEOUT_MSEC, 200);

        // A stream the robot just switched on (e.g. the OAK-D's own H.265, which
        // needs a key frame first) may not deliver within the open timeout: keep
        // trying while this pipeline is still the selected one.
        while (!localCapture.open(pipeline, cv::CAP_GSTREAMER)) {
            if (state->stop.load()) return;
            std::this_thread::sleep_for(std::chrono::milliseconds(300));
            if (state->stop.load()) return;
        }

        cv::Mat frame;
        while (!state->stop.load()) {
            if (localCapture.read(frame)) {
                std::lock_guard<std::mutex> lock(state->mutex);
                frame.copyTo(state->latest);
            } else {
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
        }

        localCapture.release();
    }).detach();
}

void AmurCore::frameUpdate()
{
    Mat frame;
    auto state = captureState;
    if (state) {
        std::lock_guard<std::mutex> lock(state->mutex);
        if (!state->latest.empty()) {
            state->latest.copyTo(frame);
        }
    }

    if(!frame.empty()){
        sourceMat = frame;
    //    cv::resize(sourceMat, sourceMat, Size(320, 240));
        undistortMat(sourceMat, undistortedMat);
        amurLogic->setSrcMat(&undistortedMat);
        outputMat = amurLogic->getOutMat();
        outMat(sourceMat);
    }

    worker();
}

void AmurCore::outMat(Mat &toOut)
{
    if (toOut.empty()) {
        ui->OutLabel->clear();
        return;
    }
    Mat rgb;
    if (toOut.channels() == 3) {
        cv::cvtColor(toOut, rgb, cv::COLOR_BGR2RGB);
    } else {
        rgb = toOut;
    }
    QImage qimgOut((uchar*) rgb.data, rgb.cols, rgb.rows, rgb.step, QImage::Format_RGB888);

    ui->OutLabel->setPixmap(QPixmap::fromImage(qimgOut).scaled(
                                this->width() - 16,
                                this->height() - 60
                                ));
}

void AmurCore::undistortMat(Mat &inMat, Mat &outMat)
{
    if(camHolder->getReady())
        outMat = camHolder->remap(inMat);
    else
        outMat = inMat;
}

void AmurCore::updateBatteryStatus()
{
    if (!batteryIndicator || !network || !sensors || !grpcMutex) return;
    auto state = BatteryReading::Disconnected;
    Power::BatteryState battery;
    {
        std::lock_guard<std::mutex> lock(*grpcMutex);
        const auto &server = network->getServerInstance();
        const auto now = Telemetry::Clock::now();
        // A trusted session (TLS, or plaintext with insecure control) carries
        // the robot's battery in its own Sensors snapshot.
        if (authenticatedNetwork_ || insecureControl_) {
            const auto &receipt = server->telemetryReceiptLocked();
            const bool connected = receipt.received() && receipt.authenticated &&
                                   sensors->has_robot_info() && !sensors->robot_info().robot_id().empty();
            state = batteryReadingState(connected, receipt.stale(now), sensors->has_batterystate(),
                                        sensors->has_batterystate() && sensors->batterystate().present());
            if (state == BatteryReading::Live) battery.CopyFrom(sensors->batterystate());
        } else {
            const auto *sample = server->legacyBatteryLocked(currentRobotAddress.toStdString());
            if (sample) {
                state = batteryReadingState(true, sample->receipt.stale(now), sample->hasBattery,
                                            sample->hasBattery && sample->battery.present());
                if (state == BatteryReading::Live) battery.CopyFrom(sample->battery);
            }
        }
    }
    batteryIndicator->setReading(state, battery);
}

void AmurCore::updateBaseStatus()
{
    if (!baseStatusLabel || !network || !sensors || !grpcMutex) return;
    using BaseStatus::Availability;
    auto availability = Availability::Disconnected;
    rc::api::v2::BaseState state;
    {
        std::lock_guard<std::mutex> lock(*grpcMutex);
        const auto &receipt = network->getServerInstance()->telemetryReceiptLocked();
        availability = BaseStatus::classify(authenticatedNetwork_ || insecureControl_, receipt,
                                            *sensors, Telemetry::Clock::now());
        if (availability == Availability::Live) state.CopyFrom(sensors->base_state());
    }
    const auto view = BaseStatus::present(availability, state);
    if (baseStatusLabel->text() != view.text) baseStatusLabel->setText(view.text);
    if (baseStatusLabel->toolTip() != view.details) baseStatusLabel->setToolTip(view.details);
}

void AmurCore::updateStatusMessage()
{
    if (authenticatedNetwork_ || insecureControl_) {
        rc::api::v2::RobotInfo info;
        bool sessionTls = false;
        if (grpcMutex && sensors) {
            std::lock_guard<std::mutex> lock(*grpcMutex);
            if (sensors->has_robot_info()) info = sensors->robot_info();
            if (network && network->getServerInstance())
                sessionTls = network->getServerInstance()->telemetryReceiptLocked().tls;
        }
        currentRobotId = QString::fromStdString(info.robot_id());
        QString message;
        // Mixed fleet: what the connected session actually uses, not what
        // discovery guessed (invited or re-flashed robots have no machine id).
        const bool robotInsecure = !sessionTls;
        if (currentRobotId.isEmpty())
            message = (authenticatedNetwork_ && !insecureControl_) ? tr("No authenticated robot connected")
                                                                   : tr("No robot connected");
        else if (!robotInsecure)
            message = tr("Connected to %1 (%2) via TLS")
                .arg(QString::fromStdString(info.display_name()), currentRobotId);
        else
            message = tr("Connected to %1 (%2) — INSECURE: no TLS, commands are not protected")
                .arg(QString::fromStdString(info.display_name()), currentRobotId);
        if (message != statusMessage) {
            statusMessage = message;
            statusLabel->setText(message);
            statusLabel->setStyleSheet(robotInsecure && !currentRobotId.isEmpty()
                                           ? QStringLiteral("color: #c62828; font-weight: bold;")
                                           : QString());
        }
        return;
    }
    const RobotList robots = network->getRobots();
    if (robots.isEmpty()) {
        currentRobotId.clear();
        if (!currentRobotAddress.isEmpty()) {
            currentRobotAddress.clear();
            updateBatteryStatus();
        }
        if (statusMessage != "No robot connected") {
            statusMessage = "No robot connected";
            statusLabel->setText(statusMessage);
        }
        return;
    }

    RobotEntryPtr activeRobot;
    for (const auto &robot : robots) {
        if (!robot) {
            continue;
        }

        // Prefer robots with a human-friendly name, otherwise use the first available.
        if (!robot->name().isEmpty()) {
            activeRobot = robot;
            break;
        }

        if (!activeRobot) {
            activeRobot = robot;
        }
    }

    if (!activeRobot) {
        currentRobotId.clear();
        if (!currentRobotAddress.isEmpty()) {
            currentRobotAddress.clear();
            updateBatteryStatus();
        }
        if (statusMessage != "No robot connected") {
            statusMessage = "No robot connected";
            statusLabel->setText(statusMessage);
        }
        return;
    }

    const QString machineId = activeRobot->machineID();

    // Try to pull a stored name from the repo once per machine ID.
    if (activeRobot->name().isEmpty() && machineId != currentRobotId && !machineId.isEmpty()) {
        RobotList known = repo->searchRobots(nullptr, machineId);
        if (!known.isEmpty() && known.first()) {
            activeRobot->setName(known.first()->name());
        }
    }

    currentRobotId = machineId;
    const auto address = activeRobot->address().toString();
    if (currentRobotAddress != address) {
        currentRobotAddress = address;
        updateBatteryStatus();
    }

    QString displayName = activeRobot->name();
    if (displayName.isEmpty()) {
        displayName = machineId.isEmpty() ? QString("Unknown robot") : machineId;
    }

    const QString newMessage = QString("Connected to %1 (%2:%3)")
                                   .arg(displayName, activeRobot->address().toString())
                                   .arg(activeRobot->port());

    if (newMessage != statusMessage) {
        statusMessage = newMessage;
        statusLabel->setText(statusMessage);
    }
}

void AmurCore::setupVideoControls()
{
    videoSourceCombo = new QComboBox(ui->menubar);
    videoSourceCombo->setMinimumWidth(220);
    videoSourceCombo->addItem("Video source");
    ui->menubar->setCornerWidget(videoSourceCombo, Qt::TopRightCorner);

    connect(videoSourceCombo,
            static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged),
            this,
            &AmurCore::applyVideoSelection);
}

void AmurCore::updateVideoSources()
{
    if (!videoSourceCombo || !sensors) {
        return;
    }

    video::VideoStatus status;
    {
        std::unique_lock<std::mutex> lock;
        if (grpcMutex) {
            lock = std::unique_lock<std::mutex>(*grpcMutex);
        }
        status = sensors->video_stream().status();
    }

    // Format may change independently of camera inventory or active source.
    if (videoFormatLabel) {
        const auto &format = status.format();
        const bool confirmed = status.has_format() && status.has_active_source() &&
            !status.active_source().name().empty() && format.width() > 0 && format.height() > 0 &&
            std::isfinite(format.fps()) && format.fps() > 0 && format.bitrate_kbps() > 0;
        const auto description = confirmed ? tr("Video: %1×%2 @ %3 fps")
            .arg(format.width()).arg(format.height()).arg(format.fps(), 0, 'g', 3) : QString{};
        videoFormatLabel->setToolTip(confirmed
            ? tr("Encoder target: %1 kbps. This is not measured network throughput.")
                .arg(format.bitrate_kbps())
            : QString{});
        if (videoFormatLabel->text() != description) videoFormatLabel->setText(description);
        videoFormatLabel->setVisible(confirmed);
    }

    if (status.sources_size() == 0) {
        // No cached request may suppress a new request for the next session.
        lastVideoSourceName.clear();
    }

    QStringList signature_parts;
    signature_parts.reserve(status.sources_size());
    for (int i = 0; i < status.sources_size(); ++i) {
        const auto &src = status.sources(i);
        signature_parts << QString("%1:%2:%3").arg(src.type())
                               .arg(QString::fromStdString(src.name()), QString::fromStdString(src.label()));
    }
    const QString signature = signature_parts.join("|");

    const int active_type = status.active_source().type();
    const QString active_name = QString::fromStdString(status.active_source().name());
    if (signature == lastVideoSourcesSignature &&
        active_type == lastVideoActiveType &&
        active_name == lastVideoActiveName) {
        return;
    }

    QString current_name = videoSourceCombo->currentData(Qt::UserRole + 1).toString();
    int current_type = videoSourceCombo->currentData(Qt::UserRole).toInt();

    updatingVideoSources = true;
    videoSourceCombo->blockSignals(true);
    videoSourceCombo->clear();
    videoSourceCombo->addItem("Video source");

    int active_index = -1;
    for (int i = 0; i < status.sources_size(); ++i) {
        const auto &src = status.sources(i);
        QString label;
        if (!src.label().empty()) {
            label = QString::fromStdString(src.label());  // robot.cfg Amur.API.video.list
        } else if (src.type() == video::V4L2_DEVICE) {
            label = QString("Device: %1").arg(QString::fromStdString(src.name()));
        } else {
            label = QString::fromStdString(src.name());
        }
        videoSourceCombo->addItem(label);
        int index = videoSourceCombo->count() - 1;
        videoSourceCombo->setItemData(index, static_cast<int>(src.type()), Qt::UserRole);
        videoSourceCombo->setItemData(index, QString::fromStdString(src.name()), Qt::UserRole + 1);
        videoSourceCombo->setItemData(index, QString::fromStdString(src.name()), Qt::ToolTipRole);

        if (!status.active_source().name().empty() &&
            status.active_source().name() == src.name() &&
            status.active_source().type() == src.type()) {
            active_index = index;
        }
    }

    if (active_index >= 0) {
        videoSourceCombo->setCurrentIndex(active_index);
    } else {
        for (int i = 1; i < videoSourceCombo->count(); ++i) {
            if (videoSourceCombo->itemData(i, Qt::UserRole).toInt() == current_type &&
                videoSourceCombo->itemData(i, Qt::UserRole + 1).toString() == current_name) {
                videoSourceCombo->setCurrentIndex(i);
                break;
            }
        }
    }

    videoSourceCombo->blockSignals(false);
    updatingVideoSources = false;
    lastVideoSourcesSignature = signature;
    lastVideoActiveType = active_type;
    lastVideoActiveName = active_name;
}

void AmurCore::applyVideoSelection()
{
    if (updatingVideoSources || !controls || !videoSourceCombo) {
        return;
    }

    int index = videoSourceCombo->currentIndex();
    if (index <= 0) {
        return;
    }

    int type = videoSourceCombo->itemData(index, Qt::UserRole).toInt();
    QString name = videoSourceCombo->itemData(index, Qt::UserRole + 1).toString();
    if (name.isEmpty()) {
        return;
    }

    int width = ui->OutLabel->width();
    int height = ui->OutLabel->height();
    if (type == lastVideoSourceType &&
        name == lastVideoSourceName &&
        width == lastVideoWidth &&
        height == lastVideoHeight) {
        return;
    }

    {
        std::unique_lock<std::mutex> lock;
        if (grpcMutex) {
            lock = std::unique_lock<std::mutex>(*grpcMutex);
        }

        auto config = controls->mutable_video_config();
        auto source = config->mutable_requested_source();
        source->set_type(static_cast<video::VideoSourceType>(type));
        source->set_name(name.toStdString());

        auto format = config->mutable_format();
        format->set_width(width);
        format->set_height(height);
        format->set_fps(static_cast<float>(1000.0 / loopTime));
        format->set_encoding("rgb8");
        format->set_bitrate_kbps(videoBitrateKbps);

        config->set_use_widget_size(true);
    }

    lastVideoSourceType = type;
    lastVideoSourceName = name;
    lastVideoWidth = width;
    lastVideoHeight = height;
}

void AmurCore::worker()
{
    updateStatusMessage();
    amurLogic->process();
}
