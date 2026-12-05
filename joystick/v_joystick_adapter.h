/*
 *  Copyright (c) 2011 Evgeny Proydakov <lord.tiran@gmail.com>
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301, USA.
 */

#ifndef __V_JOYSTICK_ADAPTER_H
#define __V_JOYSTICK_ADAPTER_H

#include <QObject>
#include <QString>
#include <QVector>
#include <SDL2/SDL.h>
#include <SDL2/SDL_joystick.h>
#include <SDL2/SDL_haptic.h>

class SdlJoystickService;

struct JoystickDevice
{
    SDL_JoystickID id;
    QString name;
    bool operator==(const JoystickDevice &other) const { return id == other.id && name == other.name; }
    bool operator!=(const JoystickDevice &other) const { return !(*this == other); }
};

class VJoystickAdapter : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY(VJoystickAdapter)

public:
    enum HatPosition
    {
        JOYSTICK_HAT_CENTERED = SDL_HAT_DOWN,
        JOYSTICK_HAT_UP = SDL_HAT_UP,
        JOYSTICK_HAT_UP_RIGHT = SDL_HAT_RIGHT,
        JOYSTICK_HAT_RIGHT = SDL_HAT_RIGHT,
        JOYSTICK_HAT_RIGHT_DOWN = SDL_HAT_RIGHTDOWN,
        JOYSTICK_HAT_DOWN = SDL_HAT_DOWN,
        JOYSTICK_HAT_DOWN_LEFT = SDL_HAT_LEFTDOWN,
        JOYSTICK_HAT_LEFT = SDL_HAT_LEFT,
        JOYSTICK_HAT_LEFT_UP = SDL_HAT_LEFTUP
    };

public:
    explicit VJoystickAdapter(QObject *parent = 0);
    ~VJoystickAdapter();

    // The ID is an SDL instance ID, not a transient device index.
    bool open(SDL_JoystickID id);
    void close();
    bool isConnected() const
    {
        return m_joystick && SDL_JoystickGetAttached(m_joystick);
    }

    inline int getJoystickId() const
    {
        return m_joystick ? SDL_JoystickInstanceID(m_joystick) : -1;
    }
    inline QString getJoystickName() const
    {
        return m_joystick ? QString(SDL_JoystickName(m_joystick)) : QString();
    }
    inline int getJoystickNumAxes() const
    {
        return m_joystick ? SDL_JoystickNumAxes(m_joystick) : 0;
    }
    inline int getJoystickNumHats() const
    {
        return m_joystick ? SDL_JoystickNumHats(m_joystick) : 0;
    }
    inline int getJoystickNumBalls() const
    {
        return m_joystick ? SDL_JoystickNumBalls(m_joystick) : 0;
    }
    inline int getJoystickNumButtons() const
    {
        return m_joystick ? SDL_JoystickNumButtons(m_joystick) : 0;
    }

    int axis(int index) const {
        return index >= 0 && index < getJoystickNumAxes() ? SDL_JoystickGetAxis(m_joystick, index) : 0;
    }
    bool button(int index) const {
        return index >= 0 && index < getJoystickNumButtons() && SDL_JoystickGetButton(m_joystick, index);
    }

    QString profileKey() const {
        if (!m_joystick) return {};
        char guid[33] = {};
        SDL_JoystickGetGUIDString(SDL_JoystickGetGUID(m_joystick), guid, sizeof(guid));
        return QString::fromLatin1(guid) + QStringLiteral("_") + QString::number(getJoystickNumAxes());
    }
    int hat(int index) const {
        return index >= 0 && index < getJoystickNumHats() ? SDL_JoystickGetHat(m_joystick, index) : 0;
    }

    int test_haptic();
    static void refreshDevices();
    static QVector<JoystickDevice> availableDevices();

signals:
    void devicesChanged();
    void disconnected();
    void sigButtonChanged(int id, bool state);
    void sigAxisChanged(int id, int state);
    void sigHatChanged(int id, int state);
    void sigBallChanged(int id, int stateX, int stateY);

private:
    friend class SdlJoystickService;
    void dispatch(const SDL_Event &event);
    SDL_Joystick *m_joystick = nullptr;
};

#endif // __V_JOYSTICK_ADAPTER_H
