#include "joystick/joystickdialog.h"
#include "joystick/joystick.h"
#include <QApplication>
#include <QComboBox>
#include <QElapsedTimer>
#include <QPushButton>
#include <QThread>
#include <QTemporaryDir>
#include <QSettings>
#include <QSpinBox>
#include <QTableWidget>
#include <QToolButton>
#include <QLabel>
#include <QHBoxLayout>
#include <QPixmap>
#include <QInputDialog>
#include <QTimer>
#include "joystick/joystickprofile.h"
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
    const int index = SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER, 7, 16, 1);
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
    QTemporaryDir profiles;
    require(profiles.isValid(), "Cannot isolate settings");
    qputenv("XDG_CONFIG_HOME", profiles.path().toUtf8());
    QApplication app(argc, argv);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, profiles.path());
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
    auto *table = dialog.findChild<QTableWidget *>("axisTable");
    require(table != nullptr, "Missing axis table");
    require(table->columnCount() == 7, "Missing centered/deadzone/output stages");
    auto *centerCell = table->cellWidget(0, 2);
    auto *deadzoneCell = table->cellWidget(0, 3);
    require(centerCell && deadzoneCell, "Missing calibration cells");
    auto *center = centerCell->findChild<QSpinBox *>("axisCenter0");
    auto *capture = centerCell->findChild<QToolButton *>("axisCapture0");
    auto *deadzone = deadzoneCell->findChild<QSpinBox *>("axisDeadzone0");
    auto *sign = deadzoneCell->findChild<QLabel *>("axisDeadzoneSign0");
    require(center && capture && deadzone && sign, "Missing calibration fields");
    require(deadzone->prefix().isEmpty() && sign->text() == QString::fromUtf8("±"),
            "Deadzone sign must be outside numeric input");
    require(centerCell->layout()->itemAt(0)->widget() == capture &&
            centerCell->layout()->itemAt(1)->widget() == center,
            "Capture must be immediately before manual center input");
    auto *calibrationHandle = SDL_JoystickOpen(indexFor(selected));
    require(calibrationHandle != nullptr, "Could not open virtual device for calibration");
    require(SDL_JoystickSetVirtualAxis(calibrationHandle, 0, -1234) == 0, SDL_GetError());
    waitFor([&] { return table->item(0, 1)->text() == "-1234"; }, "Raw preview did not update");
    capture->click();
    require(center->value() == -1234, "Capture center did not use raw value");
    SDL_JoystickClose(calibrationHandle);
    auto *legend = dialog.findChild<QLabel *>("ratesLegend");
    auto *graph = dialog.findChild<QWidget *>("axisCurves");
    require(legend && graph, "Missing multi-axis graph or legend");
    for (int i = 0; i < 7; ++i)
        require(legend->text().contains(QString("Axis %1").arg(i)), "Legend missing axis");
    require(!graph->grab().isNull(), "Graph failed to render");
    center->setValue(1000);
    deadzone->setValue(90);
    auto *shiftedHandle = SDL_JoystickOpen(indexFor(selected));
    require(shiftedHandle != nullptr, "Could not open shifted test device");
    for (int raw : {910, 950, 1000, 1050, 1090, 1100, 900, 0}) {
        require(SDL_JoystickSetVirtualAxis(shiftedHandle, 0, raw) == 0, SDL_GetError());
        waitFor([&] { return table->item(0, 1)->text().toInt() == raw; }, "Raw preview not updated");
        const int delta = raw - 1000;
        const int after = std::max(0, std::abs(delta) - 90) * (delta < 0 ? -1 : 1);
        require(table->item(0, 4)->text().toInt() == delta, "Wrong centered preview");
        require(table->item(0, 5)->text().toInt() == after, "Deadzone preview not centered");
        require(table->item(0, 6)->text().toInt() == joystick::output(raw, {1000, 90, 100, 100, 0}),
                "Wrong final preview output");
    }
    SDL_JoystickClose(shiftedHandle);
    auto *rateAxis = dialog.findChild<QComboBox *>("rateAxis");
    auto *maxRate = dialog.findChild<QSpinBox *>("maxRate");
    auto *centerRate = dialog.findChild<QSpinBox *>("centerRate");
    auto *expo = dialog.findChild<QSpinBox *>("expo");
    require(rateAxis && maxRate && centerRate && expo && rateAxis->count() == 7, "Missing per-axis rates");
    rateAxis->setCurrentIndex(6);
    maxRate->setValue(80);
    centerRate->setValue(30);
    expo->setValue(60);
    rateAxis->setCurrentIndex(0);
    require(maxRate->value() == 100, "Rates leaked between axes");
    auto *save = dialog.findChild<QPushButton *>("saveProfileButton");
    auto *profileCombo = dialog.findChild<QComboBox *>("profileComboBox");
    require(save && profileCombo && save->isEnabled(), "Missing named profile controls");
    require(profileCombo->currentText().endsWith(" *"), "Unsaved edit was not marked");
    QTimer::singleShot(0, [] {
        auto *prompt = qobject_cast<QInputDialog *>(QApplication::activeModalWidget());
        require(prompt != nullptr, "Save did not ask for profile name");
        prompt->setTextValue("Test calibration");
        prompt->accept();
    });
    save->click();
    require(profileCombo->currentText().contains("Test calibration") &&
            !profileCombo->currentText().endsWith(" *"), "Save did not update profile selection");
    require(combo->currentText().contains("Test calibration"), "Device label missing profile name");
    require(state->joyId == -1 && state->axisResponses.isEmpty(), "Save armed control");
    const auto presetId = profileCombo->currentData().toString();
    require(!presetId.isEmpty(), "Missing saved profile ID");
    dialog.accept();
    require(state->joyId == selected && state->profileId == presetId, "Wrong device or profile committed");
    require(state->axisResponses.value(0).center == 1000 && state->axisResponses.value(0).deadzone == 90,
            "Calibration not committed");
    require(state->axisResponses.size() == 7 && state->axisResponses[6].maxRate == 80
            && state->axisResponses[6].centerRate == 30 && state->axisResponses[6].expo == 60,
            "Rates not committed independently");
    Joystick controller(state);
    controller.start();
    waitFor([&] { return state->connected; }, "Selected joystick was not sampled");

    auto *handle = SDL_JoystickOpen(indexFor(selected));
    require(handle != nullptr, "Failed to open virtual joystick for input");
    for (int raw : {1050, 910, 1090, 1100, 0}) {
        require(SDL_JoystickSetVirtualAxis(handle, 0, raw) == 0, SDL_GetError());
        waitFor([&] { return state->rawAxes.value(0) == raw &&
            state->joystickXaxis == joystick::output(raw, {1000, 90, 100, 100, 0}); },
            "Applied control does not match shifted deadzone preview");
    }
    require(SDL_JoystickSetVirtualAxis(handle, 0, 12345) == 0, SDL_GetError());
    require(SDL_JoystickSetVirtualButton(handle, 0, 1) == 0, SDL_GetError());
    require(SDL_JoystickSetVirtualAxis(handle, 6, 32767) == 0, SDL_GetError());
    waitFor([&] { return state->joystickXaxis == joystick::output(12345, state->axisResponses[0]) && state->rawAxes.value(0) == 12345 && !state->buttonVector.isEmpty() && state->buttonVector[0]; },
            "Teleoperation did not receive live samples");

    waitFor([&] { return state->processedAxes.value(6) == 26214; }, "Seventh axis rate not applied");
    dialog.show();
    center = table->cellWidget(0, 2)->findChild<QSpinBox *>("axisCenter0");
    require(center && center->value() == 1000, "Applied profile not loaded");
    center->setValue(-10000);
    dialog.reject();
    require(state->axisResponses.value(0).center == 1000, "Cancel changed active profile");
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
    center = table->cellWidget(0, 2)->findChild<QSpinBox *>("axisCenter0");
    require(center && center->value() == 1000, "Profile not restored after reconnect");
    require(profileCombo->currentData().toString() == presetId, "Default profile not restored");
    require(combo->currentText().contains("Test calibration"), "Default profile missing in joystick name");
    dialog.accept();
    require(state->joyId == reconnected, "Explicit reconnect failed");
    controller.start();
    waitFor([&] { return state->connected; }, "Explicit reconnect was not sampled");
    controller.stop();
    detach(reconnected);
    return 0;
}
