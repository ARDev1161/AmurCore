#ifndef JOYSTICK_H
#define JOYSTICK_H

#include "getstatebyjoy.h"
#include "joystickdialog.h"

class Joystick: public QObject
{
    Q_OBJECT

    std::shared_ptr<JoyState> joyState;
    std::unique_ptr<GetStateByJoystick> controller_;
public:
    explicit Joystick(const std::shared_ptr<JoyState> state, QObject *parent = nullptr);
    ~Joystick();

    void start();
    void stop();
};

#endif // JOYSTICK_H
