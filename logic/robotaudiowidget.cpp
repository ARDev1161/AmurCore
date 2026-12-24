#include "robotaudiowidget.h"

#include <QCheckBox>
#include <QDateTime>
#include <QHBoxLayout>
#include <QLabel>
#include <QProgressBar>
#include <QSettings>
#include <QSlider>
#include <QStyle>
#include <QTimer>

#include <algorithm>
#include <cmath>

namespace {
// Same store as the joystick profiles: ~/.config/AmurCore/RobotAudio.ini
int loadVolume()
{
    QSettings settings(QSettings::IniFormat, QSettings::UserScope, "AmurCore", "RobotAudio");
    return std::clamp(settings.value("volume", 100).toInt(), 0, 200);
}

void saveVolume(int percent)
{
    QSettings settings(QSettings::IniFormat, QSettings::UserScope, "AmurCore", "RobotAudio");
    settings.setValue("volume", percent);
}

QString codecName(int codec)
{
    switch (codec) {
    case rc::api::v2::AUDIO_CODEC_L16: return QStringLiteral("PCM");
    case rc::api::v2::AUDIO_CODEC_PCMU: return QStringLiteral("G.711");
    case rc::api::v2::AUDIO_CODEC_OPUS: return QStringLiteral("Opus");
    default: return QStringLiteral("?");
    }
}
}  // namespace

RobotAudioWidget::RobotAudioWidget(std::shared_ptr<Robot::Controls> controls,
                                   std::shared_ptr<Robot::Sensors> sensors,
                                   std::mutex &grpcMutex,
                                   QWidget *parent,
                                   const QString &sink)
    : QWidget(parent),
      controls_(std::move(controls)),
      sensors_(std::move(sensors)),
      grpcMutex_(grpcMutex),
      receiver_(sink.toStdString())
{
    setObjectName("robotAudioWidget");
    listenCheck_ = new QCheckBox(tr("Listen"), this);
    listenCheck_->setObjectName("robotAudioListen");
    listenCheck_->setIcon(style()->standardIcon(QStyle::SP_MediaVolume));
    listenCheck_->setToolTip(tr("Stream the robot microphone to this workstation"));

    volumeSlider_ = new QSlider(Qt::Horizontal, this);
    volumeSlider_->setObjectName("robotAudioVolume");
    volumeSlider_->setRange(0, 200);
    volumeSlider_->setPageStep(10);
    volumeSlider_->setToolTip(tr("Playback volume on this workstation"));
    volumeSlider_->setMinimumWidth(120);
    volumeLabel_ = new QLabel(this);
    volumeLabel_->setObjectName("robotAudioVolumeLabel");
    volumeLabel_->setMinimumWidth(volumeLabel_->fontMetrics().horizontalAdvance("200 %") + 4);

    levelBar_ = new QProgressBar(this);
    levelBar_->setObjectName("robotAudioLevel");
    levelBar_->setRange(0, 60);  // -60..0 dBFS
    levelBar_->setTextVisible(false);
    levelBar_->setMaximumHeight(10);
    levelBar_->setMinimumWidth(80);
    levelBar_->setToolTip(tr("Level of the received sound"));

    statusLabel_ = new QLabel(this);
    statusLabel_->setObjectName("robotAudioStatus");

    auto *layout = new QHBoxLayout(this);
    layout->addWidget(listenCheck_);
    layout->addSpacing(8);
    layout->addWidget(new QLabel(tr("Volume"), this));
    layout->addWidget(volumeSlider_, 1);
    layout->addWidget(volumeLabel_);
    layout->addSpacing(8);
    layout->addWidget(levelBar_);
    layout->addSpacing(8);
    layout->addWidget(statusLabel_, 1);

    volumeSlider_->setValue(loadVolume());
    receiver_.setVolume(volumeSlider_->value() / 100.0);
    volumeLabel_->setText(QStringLiteral("%1 %").arg(volumeSlider_->value()));

    connect(volumeSlider_, &QSlider::valueChanged, this, [this](int value) {
        receiver_.setVolume(value / 100.0);
        volumeLabel_->setText(QStringLiteral("%1 %").arg(value));
        saveVolume(value);
    });
    connect(listenCheck_, &QCheckBox::toggled, this, [this](bool) {
        retryAfterMs_ = 0;
        refresh();
    });

    timer_ = new QTimer(this);
    timer_->setInterval(200);
    connect(timer_, &QTimer::timeout, this, &RobotAudioWidget::refresh);
    timer_->start();
    refresh();
}

bool RobotAudioWidget::listening() const { return listenCheck_->isChecked(); }

void RobotAudioWidget::setListening(bool on) { listenCheck_->setChecked(on); }

int RobotAudioWidget::volumePercent() const { return volumeSlider_->value(); }

void RobotAudioWidget::setVolumePercent(int percent) { volumeSlider_->setValue(percent); }

void RobotAudioWidget::writeRequest(bool enabled)
{
    if (!controls_) return;
    std::lock_guard<std::mutex> lock(grpcMutex_);
    if (enabled) controls_->mutable_audio()->set_enabled(true);
    else controls_->clear_audio();
}

void RobotAudioWidget::refresh()
{
    bool connected = false;
    bool available = false;
    bool hasStatus = false;
    rc::api::v2::AudioStatus status;
    if (sensors_) {
        std::lock_guard<std::mutex> lock(grpcMutex_);
        if (sensors_->has_robot_info()) {
            connected = true;
            for (const auto &capability : sensors_->robot_info().capabilities()) {
                if (capability.id() == kCapability) {
                    available = true;
                    break;
                }
            }
        }
        hasStatus = sensors_->has_audio();
        if (hasStatus) status = sensors_->audio();
    }
    const bool want = listenCheck_->isChecked() && available;
    writeRequest(want);
    listenCheck_->setEnabled(available || listenCheck_->isChecked());

    // Follow the robot's sender: play while it streams, in its format.
    if (want && hasStatus && status.streaming()) {
        AudioReceiver::Format format;
        format.codec = status.codec();
        format.sampleRate = static_cast<int>(status.sample_rate());
        format.channels = static_cast<int>(status.channels());
        format.port = static_cast<int>(status.port());
        format.payloadType = static_cast<int>(status.payload_type());
        const long long now = QDateTime::currentMSecsSinceEpoch();
        if ((!receiver_.running() || receiver_.format() != format) && now >= retryAfterMs_) {
            if (receiver_.start(format)) {
                receiverError_.clear();
            } else {
                receiverError_ = QString::fromStdString(receiver_.error());
                retryAfterMs_ = now + 3000;
            }
        }
    } else if (receiver_.running()) {
        receiver_.stop();
    }
    if (receiver_.running() && !receiver_.poll()) {
        receiverError_ = QString::fromStdString(receiver_.error());
        retryAfterMs_ = QDateTime::currentMSecsSinceEpoch() + 3000;
    }

    const double db = receiver_.running() ? receiver_.levelDb() : -100.0;
    levelBar_->setValue(static_cast<int>(std::lround(std::clamp(db + 60.0, 0.0, 60.0))));

    QString text;
    if (!connected) {
        text = tr("No robot connected");
    } else if (!available) {
        text = tr("Robot has no microphone (%1)").arg(kCapability);
    } else if (!listenCheck_->isChecked()) {
        text = hasStatus ? tr("Off (%1, %2 kHz)").arg(codecName(status.codec()))
                               .arg(status.sample_rate() / 1000.0)
                         : tr("Off");
    } else if (hasStatus && !status.error().empty()) {
        text = tr("Robot: %1").arg(QString::fromStdString(status.error()));
    } else if (!receiverError_.isEmpty()) {
        text = receiverError_;
    } else if (!hasStatus || !status.streaming()) {
        text = tr("Waiting for the robot...");
    } else if (receiver_.running()) {
        const long long silent = receiver_.msSinceAudio();
        text = (silent < 0 || silent > 1500)
                   ? tr("No sound arriving on UDP %1 (firewall?)").arg(status.port())
                   : tr("Listening (%1, %2 kHz)").arg(codecName(status.codec()))
                         .arg(status.sample_rate() / 1000.0);
    }
    statusLabel_->setText(text);
}
