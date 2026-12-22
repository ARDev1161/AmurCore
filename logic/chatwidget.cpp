#include "chatwidget.h"

#include <QDateTime>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QStyle>
#include <QTextBrowser>
#include <QTime>
#include <QTimer>
#include <QUuid>
#include <QVBoxLayout>

#include <vector>

namespace {
constexpr std::size_t kSeenIds = 512;

QString newId()
{
    return QUuid::createUuid().toString(QUuid::WithoutBraces);
}
}  // namespace

ChatWidget::ChatWidget(std::shared_ptr<Robot::Controls> controls,
                       std::shared_ptr<Robot::Sensors> sensors,
                       std::mutex &grpcMutex,
                       QWidget *parent)
    : QWidget(parent),
      controls_(std::move(controls)),
      sensors_(std::move(sensors)),
      grpcMutex_(grpcMutex),
      conversationId_(newId())
{
    setObjectName("chatWidget");
    history_ = new QTextBrowser(this);
    history_->setObjectName("chatHistory");
    history_->setOpenLinks(false);
    history_->setMinimumHeight(history_->fontMetrics().lineSpacing() * 6);

    input_ = new QLineEdit(this);
    input_->setObjectName("chatInput");
    input_->setPlaceholderText(tr("Message to the robot, e.g. \"Go to the kitchen\""));

    sendButton_ = new QPushButton(tr("Send"), this);
    sendButton_->setObjectName("chatSend");
    sendButton_->setIcon(style()->standardIcon(QStyle::SP_ArrowForward));
    sendButton_->setDefault(true);
    clearButton_ = new QPushButton(tr("Clear"), this);
    clearButton_->setObjectName("chatClear");
    clearButton_->setToolTip(tr("Clear the conversation shown here"));

    statusLabel_ = new QLabel(this);
    statusLabel_->setObjectName("chatStatus");

    auto *inputRow = new QHBoxLayout;
    inputRow->addWidget(input_, 1);
    inputRow->addWidget(sendButton_);
    inputRow->addWidget(clearButton_);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(history_, 1);
    layout->addLayout(inputRow);
    layout->addWidget(statusLabel_);

    robotTimer_ = new QTimer(this);
    robotTimer_->setInterval(200);
    connect(robotTimer_, &QTimer::timeout, this, &ChatWidget::refreshRobot);
    robotTimer_->start();

    connect(sendButton_, &QPushButton::clicked, this, &ChatWidget::send);
    connect(input_, &QLineEdit::returnPressed, this, &ChatWidget::send);
    connect(clearButton_, &QPushButton::clicked, this, &ChatWidget::clearHistory);
    refreshRobot();
}

QString ChatWidget::transcript() const
{
    return history_->toPlainText();
}

void ChatWidget::send()
{
    const QString text = input_->text().trimmed();
    if (!available_ || text.isEmpty() || !controls_) {
        return;
    }
    {
        std::lock_guard<std::mutex> lock(grpcMutex_);
        auto *message = controls_->add_chat();
        message->set_message_id(newId().toStdString());
        message->set_conversation_id(conversationId_.toStdString());
        message->set_sender("operator");
        message->set_text(text.toStdString());
        auto *chat = controls_->mutable_chat();
        if (chat->size() > kOutgoingHistory) {
            chat->DeleteSubrange(0, chat->size() - kOutgoingHistory);
        }
    }
    append(tr("You"), text, true, false);
    input_->clear();
    lastSentMs_ = QDateTime::currentMSecsSinceEpoch();
    awaitingReply_ = true;
    updateStatus();
}

void ChatWidget::clearHistory()
{
    history_->clear();
    awaitingReply_ = false;
    updateStatus();
}

void ChatWidget::refreshRobot()
{
    QString robotId;
    QString robotName;
    bool available = false;
    struct Incoming { std::string id; QString text; bool detail; };
    std::vector<Incoming> incoming;
    if (sensors_) {
        std::lock_guard<std::mutex> lock(grpcMutex_);
        if (sensors_->has_robot_info()) {
            const auto &info = sensors_->robot_info();
            robotId = QString::fromStdString(info.robot_id());
            robotName = QString::fromStdString(info.display_name());
            for (const auto &capability : info.capabilities()) {
                if (capability.id() == kCapability) {
                    available = true;
                    break;
                }
            }
        }
        for (const auto &message : sensors_->chat()) {
            if (message.message_id().empty() || message.sender() != "robot" ||
                message.content_case() != rc::api::v2::ChatMessage::kText ||
                seenRobotIds_.count(message.message_id())) {
                continue;
            }
            incoming.push_back({message.message_id(), QString::fromStdString(message.text()),
                                message.detail()});
        }
    }
    if (robotId != robotId_) {
        // Messages queued for the previous robot must not reach the new one.
        if (controls_) {
            std::lock_guard<std::mutex> lock(grpcMutex_);
            controls_->clear_chat();
        }
        if (!robotId.isEmpty() && !robotId_.isEmpty()) {
            append(QString(), tr("— connected to %1 —").arg(robotName.isEmpty() ? robotId : robotName),
                   false, true);
        }
        awaitingReply_ = false;
    }
    robotId_ = robotId;
    robotName_ = robotName;
    available_ = available;
    for (const auto &message : incoming) {
        seenRobotIds_.insert(message.id);
        seenOrder_.push_back(message.id);
        while (seenOrder_.size() > kSeenIds) {
            seenRobotIds_.erase(seenOrder_.front());
            seenOrder_.pop_front();
        }
        append(robotName_.isEmpty() ? tr("Robot") : robotName_, message.text, false, message.detail);
        if (!message.detail) {
            awaitingReply_ = false;
        }
    }
    sendButton_->setEnabled(available);
    input_->setEnabled(available);
    updateStatus();
}

void ChatWidget::append(const QString &who, const QString &text, bool operatorLine, bool detail)
{
    const QString time = QTime::currentTime().toString("HH:mm:ss");
    QString html;
    if (detail) {
        html = QStringLiteral("<div style='color:gray'><small>%1</small> <code>%2</code></div>")
                   .arg(time, text.toHtmlEscaped());
    } else {
        html = QStringLiteral("<div><small style='color:gray'>%1</small> <b style='color:%2'>%3:</b> %4</div>")
                   .arg(time, operatorLine ? QStringLiteral("#2a6fdb") : QStringLiteral("#2e8b57"),
                        who.toHtmlEscaped(), text.toHtmlEscaped());
    }
    history_->append(html);
    history_->verticalScrollBar()->setValue(history_->verticalScrollBar()->maximum());
}

void ChatWidget::updateStatus()
{
    QString status;
    if (robotId_.isEmpty()) {
        status = tr("No robot connected");
    } else if (!available_) {
        status = tr("Robot has no chat (%1)").arg(kCapability);
    } else if (awaitingReply_) {
        const qint64 waited = (QDateTime::currentMSecsSinceEpoch() - lastSentMs_) / 1000;
        if (waited >= kReplyTimeoutS) {
            // The dialogue node may be down or restarting: say so instead of counting forever.
            awaitingReply_ = false;
            append(QString(), tr("— no reply from the robot in %1 s —").arg(kReplyTimeoutS), false, true);
            status = tr("No reply");
        } else {
            status = tr("Waiting for the robot… %1 s").arg(waited);
        }
    } else {
        status = tr("Ready");
    }
    statusLabel_->setText(status);
}
