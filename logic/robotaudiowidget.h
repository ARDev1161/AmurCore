#ifndef ROBOTAUDIOWIDGET_H
#define ROBOTAUDIOWIDGET_H

#include <memory>
#include <mutex>

#include <QString>
#include <QWidget>

#include "logic/audioreceiver.h"
#include "network/protobuf/robot.pb.h"

class QCheckBox;
class QLabel;
class QProgressBar;
class QSlider;
class QTimer;

/**
 * @brief Listen to the active robot's microphone (capability "audio.microphone").
 *
 * Listen writes Controls.audio.enabled; the robot then streams RTP to this
 * workstation in the format of Sensors.audio, which AudioReceiver plays. The
 * volume slider only changes local playback (0..200 %); the microphone gain is
 * robot config. Listening stops with the robot connection or capability and
 * comes back by itself when they return while Listen stays checked.
 */
class RobotAudioWidget : public QWidget
{
    Q_OBJECT
public:
    static constexpr const char *kCapability = "audio.microphone";

    /// @param sink GStreamer audio sink, "fakesink" in tests.
    RobotAudioWidget(std::shared_ptr<Robot::Controls> controls,
                     std::shared_ptr<Robot::Sensors> sensors,
                     std::mutex &grpcMutex,
                     QWidget *parent = nullptr,
                     const QString &sink = QStringLiteral("autoaudiosink"));

    bool listening() const;
    void setListening(bool on);
    /// Playback volume in percent (slider value).
    int volumePercent() const;
    void setVolumePercent(int percent);
    const AudioReceiver &receiver() const { return receiver_; }

public slots:
    /// Re-read the robot state, write the request and follow the stream (timer, 200 ms).
    void refresh();

private:
    void writeRequest(bool enabled);

    std::shared_ptr<Robot::Controls> controls_;
    std::shared_ptr<Robot::Sensors> sensors_;
    std::mutex &grpcMutex_;
    AudioReceiver receiver_;

    QCheckBox *listenCheck_ = nullptr;
    QSlider *volumeSlider_ = nullptr;
    QLabel *volumeLabel_ = nullptr;
    QProgressBar *levelBar_ = nullptr;
    QLabel *statusLabel_ = nullptr;
    QTimer *timer_ = nullptr;
    QString receiverError_;
    long long retryAfterMs_ = 0;
};

#endif // ROBOTAUDIOWIDGET_H
