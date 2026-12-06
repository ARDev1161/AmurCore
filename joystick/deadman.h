#pragma once
#include "axisresponse.h"
#include <QString>
#include <QVector>

namespace joystick {

/**
 * Operator enable ("deadman") source for robot base motion, stored per joystick profile.
 *
 * The binding only decides whether the operator currently holds the enable input. All
 * transport gates stay in force: a release must be observed before a velocity lease is
 * requested, leases exist only on the authenticated stream, commands carry a TTL and the
 * robot-side watchdog stops on silence. Disabled means no motion from this profile.
 */
struct DeadmanBinding {
    enum class Mode { Disabled, Button, AxisRange, DriveStick };
    Mode mode = Mode::Disabled;
    int index = -1;   ///< Button index (Button) or SDL axis index (AxisRange).
    int min = 16384;  ///< Inclusive raw SDL range that counts as held (AxisRange).
    int max = rawMax;

    bool operator==(const DeadmanBinding &o) const
    {
        return mode == o.mode && index == o.index && min == o.min && max == o.max;
    }
    bool operator!=(const DeadmanBinding &o) const { return !(*this == o); }
};

inline QString deadmanModeKey(DeadmanBinding::Mode mode)
{
    switch (mode) {
    case DeadmanBinding::Mode::Button: return QStringLiteral("button");
    case DeadmanBinding::Mode::AxisRange: return QStringLiteral("axis_range");
    case DeadmanBinding::Mode::DriveStick: return QStringLiteral("drive_stick");
    case DeadmanBinding::Mode::Disabled: break;
    }
    return QStringLiteral("disabled");
}

inline bool deadmanModeFromKey(const QString &key, DeadmanBinding::Mode &mode)
{
    for (auto m : {DeadmanBinding::Mode::Disabled, DeadmanBinding::Mode::Button,
                   DeadmanBinding::Mode::AxisRange, DeadmanBinding::Mode::DriveStick}) {
        if (deadmanModeKey(m) == key) { mode = m; return true; }
    }
    return false;
}

/** True when the binding is complete for a device with the given input counts. */
inline bool deadmanValid(const DeadmanBinding &b, int axes, int buttons)
{
    switch (b.mode) {
    case DeadmanBinding::Mode::Disabled:
    case DeadmanBinding::Mode::DriveStick:
        return true;
    case DeadmanBinding::Mode::Button:
        return b.index >= 0 && b.index < buttons;
    case DeadmanBinding::Mode::AxisRange:
        return b.index >= 0 && b.index < axes && b.min >= rawMin && b.max <= rawMax && b.min <= b.max;
    }
    return false;
}

/**
 * Whether the operator holds the enable input in this sample. AxisRange uses the raw
 * (uncalibrated) axis so a switch reported as an axis keeps its physical positions.
 * DriveStick: any processed drive-axis deflection (after the profile dead zone) is held.
 */
inline bool deadmanHeld(const DeadmanBinding &b, const QVector<bool> &buttons,
                        const QVector<int> &rawAxes, bool driveDeflected)
{
    switch (b.mode) {
    case DeadmanBinding::Mode::Button:
        return b.index >= 0 && b.index < buttons.size() && buttons[b.index];
    case DeadmanBinding::Mode::AxisRange:
        if (b.index < 0 || b.index >= rawAxes.size() || b.min > b.max) return false;
        return rawAxes[b.index] >= b.min && rawAxes[b.index] <= b.max;
    case DeadmanBinding::Mode::DriveStick:
        return driveDeflected;
    case DeadmanBinding::Mode::Disabled:
        break;
    }
    return false;
}

} // namespace joystick
