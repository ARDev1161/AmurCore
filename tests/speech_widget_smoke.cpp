// Offscreen Qt5 test for the operator speech widget (Controls.speech).
#include "logic/speechwidget.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QElapsedTimer>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>

#include <iostream>
#include <mutex>
#include <stdexcept>
#include <string>

namespace {
void require(bool ok, const char *message) {
    if (!ok) throw std::runtime_error(message);
}

void waitMs(int ms) {
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) QApplication::processEvents(QEventLoop::AllEvents, 20);
}
}  // namespace

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    try {
        auto controls = std::make_shared<Robot::Controls>();
        auto sensors = std::make_shared<Robot::Sensors>();
        std::mutex mutex;
        SpeechWidget widget(controls, sensors, mutex);
        auto *text = widget.findChild<QPlainTextEdit *>("speechText");
        auto *play = widget.findChild<QPushButton *>("speechPlay");
        auto *stop = widget.findChild<QPushButton *>("speechStop");
        auto *repeat = widget.findChild<QCheckBox *>("speechRepeat");
        auto *interval = widget.findChild<QSpinBox *>("speechInterval");
        auto *unit = widget.findChild<QComboBox *>("speechUnit");
        require(text && play && stop && repeat && interval && unit, "speech widget controls missing");
        widget.show();

        // No robot / no capability: nothing can be sent.
        require(!play->isEnabled(), "Play enabled without a robot");
        text->setPlainText("Привет");
        widget.play();
        require(!controls->has_speech(), "speech sent without the capability");

        auto *info = sensors->mutable_robot_info();
        info->set_robot_id("beerbot");
        info->add_capabilities()->set_id("speech.tts");
        widget.refreshRobot();
        require(play->isEnabled() && stop->isEnabled(), "Play/Stop disabled with speech.tts");

        // The interval field appears only with Repeat.
        require(!interval->isVisible(), "interval visible without Repeat");
        repeat->setChecked(true);
        require(interval->isVisible() && unit->isVisible(), "interval hidden with Repeat");
        interval->setValue(2);
        unit->setCurrentIndex(1);
        require(widget.repeatIntervalMs() == 120000, "minutes not applied");
        unit->setCurrentIndex(0);
        interval->setValue(1);
        require(widget.repeatIntervalMs() == 1000, "seconds not applied");

        play->click();
        const std::string first = controls->speech().request_id();
        require(!first.empty() && controls->speech().text() == "Привет" && !controls->speech().stop(),
                "Play did not write the phrase");
        require(widget.repeating(), "Repeat not started");
        waitMs(1300);
        const std::string second = controls->speech().request_id();
        require(second != first && controls->speech().text() == "Привет",
                "repeat did not send a new request");

        stop->click();
        require(controls->speech().stop() && controls->speech().text().empty() &&
                    controls->speech().request_id() != second,
                "Stop did not write a stop request");
        require(!widget.repeating(), "Stop did not end repeating");

        // Repeating stops when the robot goes away.
        play->click();
        require(widget.repeating(), "Repeat not restarted");
        sensors->clear_robot_info();
        widget.refreshRobot();
        require(!widget.repeating() && !play->isEnabled(), "repeat kept after robot disconnect");
    } catch (const std::exception &error) {
        std::cerr << error.what() << std::endl;
        return 1;
    }
    std::cout << "speech widget OK" << std::endl;
    return 0;
}
