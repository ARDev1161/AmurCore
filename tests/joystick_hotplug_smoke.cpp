#include "joystick/joystickdialog.h"
#include "joystick/joystick.h"
#include <QApplication>
#include <QComboBox>
#include <QElapsedTimer>
#include <QPushButton>
#include <QThread>
#include <functional>

static void require(bool ok, const char *message)
{
    if (!ok) qFatal("%s", message);
}

static void waitFor(const std::function<bool()> &condition, const char *message)
{
    QElapsedTimer timer;
    timer.start();
    while (!condition() && timer.elapsed() < 1500) {
        QCoreApplication::processEvents();
        QThread::msleep(5);
    }
    require(condition(), message);
}

static int indexFor(SDL_JoystickID id)
{
    const int count = SDL_NumJoysticks();
    for (int i = 0; i < count; ++i)
        if (SDL_JoystickGetDeviceInstanceID(i) == id) return i;
    return -1;
}

static SDL_JoystickID attach()
{
    const int index = SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER, 6, 16, 1);
    require(index >= 0, SDL_GetError());
    const auto id = SDL_JoystickGetDeviceInstanceID(index);
    require(id >= 0, "Virtual joystick instance ID missing");
    return id;
}

static void detach(SDL_JoystickID id)
{
    const int index = indexFor(id);
    require(index >= 0, "Virtual joystick index missing");
    require(SDL_JoystickDetachVirtual(index) == 0, SDL_GetError());
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    auto state = std::make_shared<JoyState>();
    JoystickDialog dialog(state);
    auto *combo = dialog.findChild<QComboBox *>("joystickComboBox");
    auto *connectButton = dialog.findChild<QPushButton *>("connectPushButton");
    auto *rescan = dialog.findChild<QPushButton *>("rescanPushButton");
    require(combo && connectButton && rescan, "Missing joystick UI controls");
    dialog.show();

    const auto first = attach();
    const auto selected = attach();
    waitFor([&] { return combo->findData(first) >= 0 && combo->findData(selected) >= 0; },
            "Hotplug did not update an idle dialog");
    combo->setCurrentIndex(combo->findData(selected));
    detach(first);
    waitFor([&] { return combo->findData(first) < 0; }, "Removed device still listed");
    require(combo->currentData().toInt() == selected, "Selection changed after index shift");
    rescan->click();
    require(combo->currentData().toInt() == selected, "Rescan lost instance selection");

    connectButton->click();
    dialog.accept();
    require(state->joyId == selected, "Wrong device committed");
    Joystick controller(state);
    controller.start();
    waitFor([&] { return state->connected; }, "Selected joystick was not sampled");

    auto *handle = SDL_JoystickOpen(indexFor(selected));
    require(handle != nullptr, "Failed to open virtual joystick for input");
    require(SDL_JoystickSetVirtualAxis(handle, 0, 12345) == 0, SDL_GetError());
    require(SDL_JoystickSetVirtualButton(handle, 0, 1) == 0, SDL_GetError());
    waitFor([&] { return state->joystickXaxis == 12345 && !state->buttonVector.isEmpty() && state->buttonVector[0]; },
            "Teleoperation did not receive live samples");

    dialog.show();
    detach(selected);
    waitFor([&] { return !state->connected && combo->findData(selected) < 0; },
            "Unplug did not invalidate control or remove list entry");
    require(state->joyId == -1 && state->sample_time == std::chrono::steady_clock::time_point{}
            && state->joystickXaxis == 0 && state->buttonVector.isEmpty(),
            "Unplug retained active command data");
    SDL_JoystickClose(handle);

    const auto reconnected = attach();
    waitFor([&] { return combo->findData(reconnected) >= 0; }, "Reconnect was not detected");
    require(!state->connected && state->joyId == -1, "Reconnect rearmed control automatically");
    combo->setCurrentIndex(combo->findData(reconnected));
    connectButton->click();
    dialog.accept();
    require(state->joyId == reconnected, "Explicit reconnect failed");
    controller.start();
    waitFor([&] { return state->connected; }, "Explicit reconnect was not sampled");
    controller.stop();
    detach(reconnected);
    return 0;
}
