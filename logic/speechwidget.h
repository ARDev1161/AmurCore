#ifndef SPEECHWIDGET_H
#define SPEECHWIDGET_H

#include <memory>
#include <mutex>

#include <QString>
#include <QWidget>

#include "network/protobuf/robot.pb.h"

class QCheckBox;
class QComboBox;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QTimer;

/**
 * @brief Operator text the active robot speaks with its TTS (capability "speech.tts").
 *
 * Play writes a rc.api.v2.SpeechRequest with a new request_id into Controls.speech;
 * Stop writes one with stop = true. With Repeat checked the same text is sent again
 * every N seconds or minutes (a new request_id each time) until Stop, until Repeat
 * is unchecked, or until the robot disconnects or loses the capability.
 */
class SpeechWidget : public QWidget
{
    Q_OBJECT
public:
    static constexpr const char *kCapability = "speech.tts";

    SpeechWidget(std::shared_ptr<Robot::Controls> controls,
                 std::shared_ptr<Robot::Sensors> sensors,
                 std::mutex &grpcMutex,
                 QWidget *parent = nullptr);

    /// Repeat period in milliseconds from the spin box and the unit selector.
    int repeatIntervalMs() const;
    bool repeating() const;

public slots:
    void play();
    void stop();
    /// Re-read the robot capability (also polled by a timer).
    void refreshRobot();

private:
    void send(bool stopRequest, const QString &text);
    void updateStatus();

    std::shared_ptr<Robot::Controls> controls_;
    std::shared_ptr<Robot::Sensors> sensors_;
    std::mutex &grpcMutex_;

    QPlainTextEdit *textEdit_ = nullptr;
    QPushButton *playButton_ = nullptr;
    QPushButton *stopButton_ = nullptr;
    QCheckBox *repeatCheck_ = nullptr;
    QWidget *repeatBox_ = nullptr;
    QSpinBox *intervalSpin_ = nullptr;
    QComboBox *unitCombo_ = nullptr;
    QLabel *statusLabel_ = nullptr;
    QTimer *repeatTimer_ = nullptr;
    QTimer *robotTimer_ = nullptr;
    QTimer *countdownTimer_ = nullptr;

    QString repeatText_;
    QString robotId_;
    bool available_ = false;
    QString lastSent_;
};

#endif // SPEECHWIDGET_H
