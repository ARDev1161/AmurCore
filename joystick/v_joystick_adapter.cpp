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

#include "v_joystick_adapter.h"

#include <QCoreApplication>
#include <QDebug>
#include <QPointer>
#include <QThread>
#include <QTimer>
#include <algorithm>

namespace {
joystick::DeviceIdentity identityFor(SDL_Joystick *handle)
{
    joystick::DeviceIdentity d;
    if (!handle) return d;
    char guid[33] = {};
    SDL_JoystickGetGUIDString(SDL_JoystickGetGUID(handle), guid, sizeof(guid));
    d.guid = QString::fromLatin1(guid);
    d.name = QString::fromUtf8(SDL_JoystickName(handle));
    d.vendorId = SDL_JoystickGetVendor(handle);
    d.productId = SDL_JoystickGetProduct(handle);
#if SDL_VERSION_ATLEAST(2, 0, 14)
    d.serial = QString::fromUtf8(SDL_JoystickGetSerial(handle));
#endif
    d.axes = SDL_JoystickNumAxes(handle);
    d.buttons = SDL_JoystickNumButtons(handle);
    d.hats = SDL_JoystickNumHats(handle);
    return d;
}
}

// One SDL lifetime and one event pump for preview and teleoperation.
// All SDL access runs on the Qt application thread.
class SdlJoystickService : public QObject
{
public:
    explicit SdlJoystickService(QObject *parent) : QObject(parent)
    {
        SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
        if (SDL_InitSubSystem(SDL_INIT_JOYSTICK) != 0) {
            qWarning() << "SDL joystick initialization failed:" << SDL_GetError();
            return;
        }
        ready_ = true;
        SDL_JoystickEventState(SDL_ENABLE);
        QObject::connect(&timer_, &QTimer::timeout, this, [this] { pump(); });
        timer_.start(10);
        pump();
    }

    ~SdlJoystickService() override
    {
        timer_.stop();
        if (ready_) SDL_QuitSubSystem(SDL_INIT_JOYSTICK);
    }

    void add(VJoystickAdapter *adapter) { adapters_.append(QPointer<VJoystickAdapter>(adapter)); }
    void remove(VJoystickAdapter *adapter)
    {
        adapters_.erase(std::remove_if(adapters_.begin(), adapters_.end(),
            [adapter](const QPointer<VJoystickAdapter> &p) { return p.isNull() || p.data() == adapter; }),
            adapters_.end());
    }

    bool ready() const { return ready_; }
    QVector<JoystickDevice> devices() const { return devices_; }

    void pump()
    {
        if (!ready_ || pumping_) return;
        pumping_ = true;
        SDL_PumpEvents();
        SDL_JoystickUpdate();

        // Drain the SDL queue once and fan out events to matching handles.
        SDL_Event events[64];
        int count;
        do {
            count = SDL_PeepEvents(events, 64, SDL_GETEVENT, SDL_FIRSTEVENT, SDL_LASTEVENT);
            for (int i = 0; i < count; ++i) {
                const auto adapters = adapters_;
                for (const auto &adapter : adapters)
                    if (adapter) adapter->dispatch(events[i]);
            }
        } while (count == 64);

        QVector<JoystickDevice> next;
        SDL_LockJoysticks();
        const int n = SDL_NumJoysticks();
        for (int i = 0; i < n; ++i) {
            const auto id = SDL_JoystickGetDeviceInstanceID(i);
            if (id < 0) continue;
            const auto previous = std::find_if(devices_.cbegin(), devices_.cend(),
                [id](const JoystickDevice &d) { return d.id == id; });
            if (previous != devices_.cend()) {
                next.append(*previous);
                continue;
            }
            // Query capabilities once per attachment for the default-profile
            // label. This does not select or arm a controller.
            SDL_Joystick *handle = SDL_JoystickOpen(i);
            const auto identity = identityFor(handle);
            if (handle) SDL_JoystickClose(handle);
            next.append(JoystickDevice{id, QString::fromUtf8(SDL_JoystickNameForIndex(i)), identity});
        }
        SDL_UnlockJoysticks();

        const bool changed = devices_ != next;
        devices_ = next;
        const auto adapters = adapters_;
        for (const auto &adapter : adapters) {
            if (adapter && adapter->m_joystick && !adapter->isConnected()) {
                adapter->close();
                emit adapter->disconnected();
            }
            if (adapter && changed) emit adapter->devicesChanged();
        }
        pumping_ = false;
    }

private:
    bool ready_ = false;
    bool pumping_ = false;
    QTimer timer_;
    QVector<QPointer<VJoystickAdapter>> adapters_;
    QVector<JoystickDevice> devices_;
};

static QPointer<SdlJoystickService> &servicePointer()
{
    static QPointer<SdlJoystickService> instance;
    return instance;
}

static SdlJoystickService *service()
{
    auto *app = QCoreApplication::instance();
    Q_ASSERT(app && QThread::currentThread() == app->thread());
    auto &instance = servicePointer();
    if (!instance) instance = new SdlJoystickService(app);
    return instance.data();
}

VJoystickAdapter::VJoystickAdapter(QObject *parent) : QObject(parent)
{
    service()->add(this);
}

VJoystickAdapter::~VJoystickAdapter()
{
    close();
    if (servicePointer()) servicePointer()->remove(this);
}

bool VJoystickAdapter::open(SDL_JoystickID id)
{
    close();
    auto *manager = service();
    if (id < 0 || !manager->ready()) return false;

    // Resolve the instance ID now: device indices can shift on hotplug.
    SDL_LockJoysticks();
    const int n = SDL_NumJoysticks();
    for (int i = 0; i < n; ++i) {
        if (SDL_JoystickGetDeviceInstanceID(i) != id) continue;
        m_joystick = SDL_JoystickOpen(i);
        break;
    }
    const bool opened = isConnected() && getJoystickId() == id;
    if (!opened && m_joystick) {
        SDL_JoystickClose(m_joystick);
        m_joystick = nullptr;
    }
    SDL_UnlockJoysticks();
    if (!opened) qWarning() << "Cannot open SDL joystick instance" << id << SDL_GetError();
    return opened;
}

joystick::DeviceIdentity VJoystickAdapter::deviceIdentity() const
{
    return identityFor(m_joystick);
}

void VJoystickAdapter::close()
{
    if (m_joystick) {
        SDL_JoystickClose(m_joystick);
        m_joystick = nullptr;
    }
}

void VJoystickAdapter::dispatch(const SDL_Event &event)
{
    if (!isConnected()) return;
    const auto id = getJoystickId();
    switch (event.type) {
    case SDL_JOYAXISMOTION:
        if (event.jaxis.which == id) emit sigAxisChanged(event.jaxis.axis, event.jaxis.value);
        break;
    case SDL_JOYHATMOTION:
        if (event.jhat.which == id) emit sigHatChanged(event.jhat.hat, event.jhat.value);
        break;
    case SDL_JOYBALLMOTION:
        if (event.jball.which == id) emit sigBallChanged(event.jball.ball, event.jball.xrel, event.jball.yrel);
        break;
    case SDL_JOYBUTTONDOWN:
    case SDL_JOYBUTTONUP:
        if (event.jbutton.which == id) emit sigButtonChanged(event.jbutton.button, event.jbutton.state);
        break;
    default:
        break;
    }
}

void VJoystickAdapter::refreshDevices()
{
    service()->pump();
}

QVector<JoystickDevice> VJoystickAdapter::availableDevices()
{
    return service()->devices();
}

int VJoystickAdapter::test_haptic() {
 SDL_Haptic *haptic;
 SDL_HapticEffect effect;
 int effect_id;

 // Open the device
 haptic = SDL_HapticOpenFromJoystick( m_joystick );
 if (haptic == NULL) return -1; // Most likely joystick isn't haptic

 // See if it can do sine waves
 if ((SDL_HapticQuery(haptic) & SDL_HAPTIC_SINE)==0) {
  SDL_HapticClose(haptic); // No sine effect
  return -1;
 }

 // Create the effect
 SDL_memset( &effect, 0, sizeof(SDL_HapticEffect) ); // 0 is safe default
 effect.type = SDL_HAPTIC_SINE;
 effect.periodic.direction.type = SDL_HAPTIC_POLAR; // Polar coordinates
 effect.periodic.direction.dir[0] = 18000; // Force comes from south
 effect.periodic.period = 1000; // 1000 ms
 effect.periodic.magnitude = 20000; // 20000/32767 strength
 effect.periodic.length = 5000; // 5 seconds long
 effect.periodic.attack_length = 1000; // Takes 1 second to get max strength
 effect.periodic.fade_length = 1000; // Takes 1 second to fade away

 // Upload the effect
 effect_id = SDL_HapticNewEffect( haptic, &effect );

 // Test the effect
 SDL_HapticRunEffect( haptic, effect_id, 1 );
 SDL_Delay( 5000); // Wait for the effect to finish

 // We destroy the effect, although closing the device also does this
 SDL_HapticDestroyEffect( haptic, effect_id );

 // Close the device
 SDL_HapticClose(haptic);

 return 0; // Success
}
