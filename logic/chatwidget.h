#ifndef CHATWIDGET_H
#define CHATWIDGET_H

#include <deque>
#include <memory>
#include <mutex>
#include <set>
#include <string>

#include <QString>
#include <QWidget>

#include "network/protobuf/robot.pb.h"

class QLabel;
class QLineEdit;
class QPushButton;
class QTextBrowser;
class QTimer;

/**
 * @brief Text dialogue with the active robot (capability "chat.text").
 *
 * Send appends a rc.api.v2.ChatMessage (sender "operator", new message_id) to
 * Controls.chat, which keeps the last kOutgoingHistory messages so two quick
 * messages are not lost between exchanges; the robot acts once per message_id.
 * Robot messages arrive the same way in Sensors.chat and are shown once per
 * message_id: replies as chat lines, detail messages (e.g. the planner goal)
 * as secondary monospace lines.
 */
class ChatWidget : public QWidget
{
    Q_OBJECT
public:
    static constexpr const char *kCapability = "chat.text";
    static constexpr int kOutgoingHistory = 8;
    static constexpr int kReplyTimeoutS = 30;

    ChatWidget(std::shared_ptr<Robot::Controls> controls,
               std::shared_ptr<Robot::Sensors> sensors,
               std::mutex &grpcMutex,
               QWidget *parent = nullptr);

    /// Plain text of the conversation shown so far (for tests).
    QString transcript() const;

public slots:
    void send();
    /// Re-read the robot capability and new robot messages (also polled by a timer).
    void refreshRobot();
    void clearHistory();

private:
    void append(const QString &who, const QString &text, bool operatorLine, bool detail);
    void updateStatus();

    std::shared_ptr<Robot::Controls> controls_;
    std::shared_ptr<Robot::Sensors> sensors_;
    std::mutex &grpcMutex_;

    QTextBrowser *history_ = nullptr;
    QLineEdit *input_ = nullptr;
    QPushButton *sendButton_ = nullptr;
    QPushButton *clearButton_ = nullptr;
    QLabel *statusLabel_ = nullptr;
    QTimer *robotTimer_ = nullptr;

    QString robotId_;
    QString robotName_;
    QString conversationId_;
    bool available_ = false;
    std::set<std::string> seenRobotIds_;
    std::deque<std::string> seenOrder_;
    qint64 lastSentMs_ = 0;
    bool awaitingReply_ = false;
};

#endif // CHATWIDGET_H
