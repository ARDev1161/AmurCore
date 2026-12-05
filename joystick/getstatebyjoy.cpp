#include "getstatebyjoy.h"
#include <algorithm>

GetStateByJoystick::GetStateByJoystick(const std::shared_ptr<JoyState> state,
                                       std::uint64_t generation, QObject *parent)
    : QObject(parent), generation_(generation), joyState(state)
{
    int id = -1;
    {
        std::lock_guard<std::mutex> lock(*joyState->mutex);
        if (joyState->generation == generation_) id = joyState->joyId;
    }
    joyAdapter = JoystickFactory::createAdapter();
    if (id >= 0 && joyAdapter && joyAdapter->open(id)) {
        pollTimer = new QTimer(this);
        connect(pollTimer, &QTimer::timeout, this, &GetStateByJoystick::poll);
        connect(joyAdapter.get(), &VJoystickAdapter::disconnected, this, [this] {
            pollTimer->stop();
            invalidate(true);
        });
        pollTimer->start(LoopTime);
        poll();
    } else {
        invalidate(true);
    }
}

GetStateByJoystick::~GetStateByJoystick()
{
    stop();
}

void GetStateByJoystick::invalidate(bool clearSelection)
{
    std::lock_guard<std::mutex> lock(*joyState->mutex);
    if (joyState->generation != generation_) return;
    if (clearSelection) joyState->joyId = -1;
    joyState->connected = false;
    joyState->sample_time = {};
    joyState->buttonVector.clear();
    joyState->rawAxes.clear();
    joyState->processedAxes.clear();
    joyState->joystickXaxis = joyState->joystickYaxis = joyState->joystickXrotation = 0;
    joyState->joystickYrotation = joyState->joystickZLTaxis = joyState->joystickZRTaxis = 0;
    joyState->joystickPOV0 = 0;
}

void GetStateByJoystick::stop()
{
    if (pollTimer) pollTimer->stop();
    invalidate();
    if (joyAdapter) joyAdapter->close();
}

void GetStateByJoystick::poll()
{
    // Read current device state, not cached events. A stationary stick is
    // still a fresh sample; an unplugged device cannot refresh the deadman.
    if (!joyAdapter || !joyAdapter->isConnected()) {
        invalidate(true);
        if (pollTimer) pollTimer->stop();
        if (joyAdapter) joyAdapter->close();
        return;
    }
    const auto now = std::chrono::steady_clock::now();
    const int n = std::clamp(joyAdapter->getJoystickNumButtons(), 0, int(MAX_JOYSTICK_BUTTONS));
    QVector<bool> buttons(n);
    for (int i = 0; i < n; ++i) buttons[i] = joyAdapter->button(i);
    QVector<int> rawAxes;
    const int axes = joyAdapter->getJoystickNumAxes();
    for (int i = 0; i < axes; ++i) rawAxes.append(joyAdapter->axis(i));
    if (!joyAdapter->isConnected()) { invalidate(true); return; }
    std::lock_guard<std::mutex> lock(*joyState->mutex);
    if (joyState->generation != generation_) return;
    QVector<int> processed;
    for (int i = 0; i < rawAxes.size(); ++i) {
        const auto c = joyState->axisResponses.value(i, joystick::defaultResponse(i));
        processed.append(joystick::output(rawAxes[i], c));
    }
    joyState->rawAxes = rawAxes;
    joyState->processedAxes = processed;
    const int x = processed.value(0), y = -processed.value(1);
    const int lt = processed.value(2), rx = processed.value(3);
    const int ry = -processed.value(4), rt = processed.value(5);
    joyState->buttonVector = buttons;
    joyState->joystickXaxis = x;
    joyState->joystickYaxis = y;
    joyState->joystickZLTaxis = lt;
    joyState->joystickXrotation = rx;
    joyState->joystickYrotation = ry;
    joyState->joystickZRTaxis = rt;
    joyState->connected = true;
    joyState->sample_time = now;
}
