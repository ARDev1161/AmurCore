// Offscreen Qt5 test for the operator chat widget (Controls.chat / Sensors.chat).
#include "logic/chatwidget.h"

#include <QApplication>
#include <QLineEdit>
#include <QPushButton>

#include <iostream>
#include <mutex>
#include <stdexcept>
#include <string>

namespace {
void require(bool ok, const char *message) {
    if (!ok) throw std::runtime_error(message);
}

void robotSays(Robot::Sensors &sensors, const std::string &id, const std::string &text, bool detail = false) {
    auto *m = sensors.add_chat();
    m->set_message_id(id);
    m->set_sender("robot");
    m->set_text(text);
    m->set_detail(detail);
}
}  // namespace

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    try {
        auto controls = std::make_shared<Robot::Controls>();
        auto sensors = std::make_shared<Robot::Sensors>();
        std::mutex mutex;
        ChatWidget widget(controls, sensors, mutex);
        auto *input = widget.findChild<QLineEdit *>("chatInput");
        auto *send = widget.findChild<QPushButton *>("chatSend");
        require(input && send, "chat widget controls missing");
        widget.show();

        // No robot / no capability: nothing can be sent.
        require(!send->isEnabled(), "Send enabled without a robot");
        input->setText("Поезжай на кухню");
        widget.send();
        require(controls->chat_size() == 0, "chat sent without the capability");

        auto *info = sensors->mutable_robot_info();
        info->set_robot_id("beerbot");
        info->set_display_name("BeerBot");
        info->add_capabilities()->set_id("chat.text");
        widget.refreshRobot();
        require(send->isEnabled(), "Send disabled with chat.text");

        widget.send();
        require(controls->chat_size() == 1, "message not queued");
        const auto &first = controls->chat(0);
        require(first.sender() == "operator" && first.text() == "Поезжай на кухню" &&
                !first.message_id().empty(), "operator message fields");
        require(input->text().isEmpty(), "input not cleared");

        // Quick second message: both stay in the history, the robot dedups by id.
        input->setText("на базу");
        widget.send();
        require(controls->chat_size() == 2 && controls->chat(0).message_id() != controls->chat(1).message_id(),
                "second message lost");
        for (int i = 0; i < ChatWidget::kOutgoingHistory + 3; ++i) {
            input->setText(QString("m%1").arg(i));
            widget.send();
        }
        require(controls->chat_size() == ChatWidget::kOutgoingHistory, "outgoing history not bounded");

        // Robot reply and detail are shown once each, even when resent.
        robotSays(*sensors, "r-1", "(and (at robot1 zone_3))", true);
        robotSays(*sensors, "r-2", "Выполняю.");
        widget.refreshRobot();
        widget.refreshRobot();
        const QString text = widget.transcript();
        require(text.count("Выполняю.") == 1, "robot reply not shown exactly once");
        require(text.count("(and (at robot1 zone_3))") == 1, "detail not shown exactly once");
        require(text.contains("BeerBot:"), "robot name missing");

        // Another robot: queued operator messages are dropped.
        info->set_robot_id("other");
        widget.refreshRobot();
        require(controls->chat_size() == 0, "queued messages leaked to another robot");

        std::cout << "chat widget smoke OK" << std::endl;
        return 0;
    } catch (const std::exception &e) {
        std::cerr << "FAIL: " << e.what() << std::endl;
        return 1;
    }
}
