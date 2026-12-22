#include "speechwidget.h"

#include <QCheckBox>
#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QStyle>
#include <QTime>
#include <QTimer>
#include <QUuid>
#include <QVBoxLayout>

SpeechWidget::SpeechWidget(std::shared_ptr<Robot::Controls> controls,
                           std::shared_ptr<Robot::Sensors> sensors,
                           std::mutex &grpcMutex,
                           QWidget *parent)
    : QWidget(parent),
      controls_(std::move(controls)),
      sensors_(std::move(sensors)),
      grpcMutex_(grpcMutex)
{
    setObjectName("speechWidget");
    textEdit_ = new QPlainTextEdit(this);
    textEdit_->setObjectName("speechText");
    textEdit_->setPlaceholderText(tr("Text for the robot to say"));
    textEdit_->setFixedHeight(textEdit_->fontMetrics().lineSpacing() * 3 + 12);

    playButton_ = new QPushButton(tr("Play"), this);
    playButton_->setObjectName("speechPlay");
    playButton_->setIcon(style()->standardIcon(QStyle::SP_MediaPlay));
    stopButton_ = new QPushButton(tr("Stop"), this);
    stopButton_->setObjectName("speechStop");
    stopButton_->setIcon(style()->standardIcon(QStyle::SP_MediaStop));

    repeatCheck_ = new QCheckBox(tr("Repeat"), this);
    repeatCheck_->setObjectName("speechRepeat");
    repeatBox_ = new QWidget(this);
    intervalSpin_ = new QSpinBox(repeatBox_);
    intervalSpin_->setObjectName("speechInterval");
    intervalSpin_->setRange(1, 3600);
    intervalSpin_->setValue(30);
    unitCombo_ = new QComboBox(repeatBox_);
    unitCombo_->setObjectName("speechUnit");
    unitCombo_->addItem(tr("sec"), 1000);
    unitCombo_->addItem(tr("min"), 60000);
    auto *repeatLayout = new QHBoxLayout(repeatBox_);
    repeatLayout->setContentsMargins(0, 0, 0, 0);
    repeatLayout->addWidget(new QLabel(tr("every"), repeatBox_));
    repeatLayout->addWidget(intervalSpin_);
    repeatLayout->addWidget(unitCombo_);
    repeatBox_->setVisible(false);

    statusLabel_ = new QLabel(this);
    statusLabel_->setObjectName("speechStatus");

    auto *buttons = new QHBoxLayout;
    buttons->addWidget(playButton_);
    buttons->addWidget(stopButton_);
    buttons->addSpacing(12);
    buttons->addWidget(repeatCheck_);
    buttons->addWidget(repeatBox_);
    buttons->addStretch(1);
    buttons->addWidget(statusLabel_);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(textEdit_);
    layout->addLayout(buttons);

    repeatTimer_ = new QTimer(this);
    connect(repeatTimer_, &QTimer::timeout, this, [this]() { send(false, repeatText_); });
    countdownTimer_ = new QTimer(this);
    countdownTimer_->setInterval(1000);
    connect(countdownTimer_, &QTimer::timeout, this, &SpeechWidget::updateStatus);
    robotTimer_ = new QTimer(this);
    robotTimer_->setInterval(500);
    connect(robotTimer_, &QTimer::timeout, this, &SpeechWidget::refreshRobot);
    robotTimer_->start();

    connect(playButton_, &QPushButton::clicked, this, &SpeechWidget::play);
    connect(stopButton_, &QPushButton::clicked, this, &SpeechWidget::stop);
    connect(repeatCheck_, &QCheckBox::toggled, this, [this](bool on) {
        repeatBox_->setVisible(on);
        if (!on) {
            repeatTimer_->stop();   // the current phrase is finished by the robot
            countdownTimer_->stop();
        }
        updateStatus();
    });
    auto restartRepeat = [this]() {
        if (repeatTimer_->isActive()) {
            repeatTimer_->start(repeatIntervalMs());
            updateStatus();
        }
    };
    connect(intervalSpin_, QOverload<int>::of(&QSpinBox::valueChanged), this, restartRepeat);
    connect(unitCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, restartRepeat);
    refreshRobot();
}

int SpeechWidget::repeatIntervalMs() const
{
    return intervalSpin_->value() * unitCombo_->currentData().toInt();
}

bool SpeechWidget::repeating() const
{
    return repeatTimer_->isActive();
}

void SpeechWidget::play()
{
    const QString text = textEdit_->toPlainText().trimmed();
    if (!available_ || text.isEmpty()) {
        return;
    }
    send(false, text);
    if (repeatCheck_->isChecked()) {
        repeatText_ = text;
        repeatTimer_->start(repeatIntervalMs());
        countdownTimer_->start();
    }
    updateStatus();
}

void SpeechWidget::stop()
{
    repeatTimer_->stop();
    countdownTimer_->stop();
    if (available_) {
        send(true, QString());
    }
    updateStatus();
}

void SpeechWidget::send(bool stopRequest, const QString &text)
{
    if (!controls_) {
        return;
    }
    {
        std::lock_guard<std::mutex> lock(grpcMutex_);
        auto *speech = controls_->mutable_speech();
        speech->Clear();
        speech->set_request_id(QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString());
        speech->set_stop(stopRequest);
        if (!stopRequest) {
            speech->set_text(text.toStdString());
        }
    }
    lastSent_ = (stopRequest ? tr("stopped at %1") : tr("sent at %1"))
                    .arg(QTime::currentTime().toString("HH:mm:ss"));
}

void SpeechWidget::refreshRobot()
{
    QString robotId;
    bool available = false;
    if (sensors_) {
        std::lock_guard<std::mutex> lock(grpcMutex_);
        if (sensors_->has_robot_info()) {
            const auto &info = sensors_->robot_info();
            robotId = QString::fromStdString(info.robot_id());
            for (const auto &capability : info.capabilities()) {
                if (capability.id() == kCapability) {
                    available = true;
                    break;
                }
            }
        }
    }
    // Repeating belongs to the robot it was started for.
    if (robotId != robotId_ || !available) {
        repeatTimer_->stop();
        countdownTimer_->stop();
    }
    robotId_ = robotId;
    available_ = available;
    playButton_->setEnabled(available);
    stopButton_->setEnabled(available);
    updateStatus();
}

void SpeechWidget::updateStatus()
{
    QString status;
    if (robotId_.isEmpty()) {
        status = tr("No robot connected");
    } else if (!available_) {
        status = tr("Robot has no speech (%1)").arg(kCapability);
    } else if (repeatTimer_->isActive()) {
        const int left = (repeatTimer_->remainingTime() + 999) / 1000;
        status = tr("Repeating, next in %1 s").arg(left);
    } else {
        status = lastSent_;
    }
    statusLabel_->setText(status);
}
