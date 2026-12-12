#include "joystick.h"

Joystick::Joystick(const std::shared_ptr<JoyState> state, QObject *parent)
    : QObject(parent), joyState(state)
{
}

Joystick::~Joystick()
{
    stop();
}

void Joystick::start()
{
    stop();
    std::uint64_t generation;
    {
        std::lock_guard<std::mutex> lock(*joyState->mutex);
        generation = joyState->generation;
    }
    controller_ = std::make_unique<GetStateByJoystick>(joyState, generation);
}

void Joystick::stop()
{
    controller_.reset();
}
