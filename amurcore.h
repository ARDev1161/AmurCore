/*
 *  Copyright (c) 2020 ARDev1161 <radtarasov@gmail.com>
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301, USA.
 */

#ifndef AmurCore_H
#define AmurCore_H

#undef main
#include "pch.h"
#ifdef AMURCORE_QML_UI
#include "qml/capturedframepending.h"
#endif
#include <atomic>
#include <chrono>
#include <mutex>
#include <thread>
#include <QTimer>
#include <QComboBox>
#include <QLabel>

#define NO_PICTURE "./data/images/no_picture.jpeg"
#define SOURCE_STREAM 0
//#define SOURCE_STREAM "udpsrc port=5000 ! application/x-rtp, encoding-name=H264 ! rtph264depay ! h264parse ! avdec_h264 ! videoconvert ! appsink"
//#define SOURCE_STREAM "udpsrc port=5000 ! application/x-rtp, encoding-name=H265 ! rtph265depay ! queue ! avdec_h265 ! videoconvert ! appsink"


using namespace Robot;

class BatteryIndicator;
#ifdef AMURCORE_QML_UI
class DashboardWidget;
#endif

namespace Ui {
    class AmurCore;
}

class AmurCore : public QMainWindow
{
    Q_OBJECT

    Ui::AmurCore *ui;

    QTimer *tmrTimer;
    QTimer *sensorsUpdateTimer = nullptr;
    QString *hostName;
    QString statusMessage = "No robot connected";
    QString currentRobotId;
    QString currentRobotAddress;

    const char *configName = "AmurCore.cfg";
    std::unique_ptr<ConfigProcessor> config;

    int arpPort = 11111;
    int grpcPort = 7777;
    QString arpHeader = "AMUR";
    std::string address_mask = "0.0.0.0:" + std::to_string(grpcPort);
    // TODO - add vector with robots id
    std::shared_ptr<NetworkController> network;
    std::shared_ptr<RobotRepository> repo;

    ConnectDialog *connectDialog;
    JoystickDialog *joystickDialog;
    NavDialog *navigationDialog;
    RobotInfoDialog *robotInfoDialog = nullptr;
    QLabel *statusLabel;
    BatteryIndicator *batteryIndicator = nullptr;
    QLabel *baseStatusLabel = nullptr;
    QLabel *videoFormatLabel = nullptr;
    bool authenticatedNetwork_ = false;
    // Plaintext server: robots without certificates may be controlled, and
    // the session is shown as insecure.
    bool insecureControl_ = false;
    QComboBox *videoSourceCombo = nullptr;
    bool updatingVideoSources = false;
    int videoBitrateKbps = 800;
    int lastVideoWidth = 0;
    int lastVideoHeight = 0;
    int lastVideoSourceType = 0;
    QString lastVideoSourceName;
    QString lastVideoSourcesSignature;
    int lastVideoActiveType = 0;
    QString lastVideoActiveName;
    QTimer *videoConfigTimer = nullptr;
    std::atomic<bool> sensorsUpdatePending{false};

    std::shared_ptr<Controls> controls;
    std::shared_ptr<Sensors> sensors;
    std::shared_ptr<map_service::GetMapResponse> map;
    std::mutex *grpcMutex = nullptr;

    Joystick *joystickController = nullptr;
    std::shared_ptr<JoyState> joyState;
    Logic *amurLogic = nullptr;

    std::shared_ptr<CamSettingsHolder> camHolder;
    VideoCapture capture;
    std::string videoStreamPipeline;
    struct CaptureState {
        std::mutex mutex;
        std::atomic<bool> stop{false};
        Mat latest;
#ifdef AMURCORE_QML_UI
        std::chrono::steady_clock::time_point receivedAt; // Under mutex, never refreshed by rendering.
        QmlCameraPreview::CapturedFramePending dashboardFramePending;
#endif
    };
    std::shared_ptr<CaptureState> captureState;

    Mat sourceMat;
    Mat undistortedMat;
    Mat outputMat;

    int loopTime = 50;
#ifdef AMURCORE_QML_UI
    DashboardWidget *dashboard_ = nullptr;
    void setupDashboard();
    void syncDashboard();
    void syncDashboardVideoSources();
#endif
public:
    explicit AmurCore(QWidget *parent = nullptr, bool qml = false);
    ~AmurCore();

protected:
    void resizeEvent(QResizeEvent *e) override;

private slots:
    void frameUpdate();

    void connectDialogOpen();
    void joystickDialogOpen();
    void calibDialogOpen();
    void mapDialogOpen();
    void robotInfoDialogOpen();

    void fetchJoystickId();

    void robotHalt();
    void robotReboot();
    void onSensorsUpdated();

private:
    rc::api::v2::RobotInfo robotInfoSnapshot() const;
    void fillFieldsByConfig();
    void startCap();
    void startTimer();
    void initialize();
    void connMenu();
    void worker();
    void updateStatusMessage();
    void updateBatteryStatus();
    void updateBaseStatus();
    void outMat(Mat &toOut);
    void undistortMat(Mat &inMat, Mat &outMat);
    void setupVideoControls();
    void updateVideoSources();
    void applyVideoSelection();

signals:
    void timeout();

};

#endif // AmurCore_H
