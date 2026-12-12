#pragma once
#include <QString>
#include <QVector>
#include <array>
#include <cstdlib>

namespace joystick {

/**
 * Joystick-to-robot velocity mapping, stored per joystick profile.
 *
 * Six robot DoF in rc_api_v2 VelocityAxis order (LINEAR_X..ANGULAR_Z = 1..6). Each one takes a
 * processed (calibrated, dead-zoned, rate-shaped) SDL axis, optionally inverted, or is off. Only
 * the axes the robot advertises in robot_info.base.axis_limits are ever commanded; the rest stay
 * zero. The mapping changes no safety gate: deadman, lease, TTL and watchdog apply unchanged.
 *
 * custom == false keeps the built-in automatic mapping (left stick Y -> linear.x, left stick X ->
 * angular.z; on bases with linear.y: left X -> linear.y, right X -> angular.z).
 */
enum MotionDof { LinearX, LinearY, LinearZ, AngularX, AngularY, AngularZ, MotionDofCount };

struct MotionAxisBinding {
    bool enabled = false;
    int source = -1;   ///< SDL axis index; -1 = none.
    bool inverted = false;
    bool operator==(const MotionAxisBinding &o) const
    {
        return enabled == o.enabled && source == o.source && inverted == o.inverted;
    }
    bool operator!=(const MotionAxisBinding &o) const { return !(*this == o); }
};

struct MotionMapping {
    bool custom = false;
    std::array<MotionAxisBinding, MotionDofCount> axes{};
    bool operator==(const MotionMapping &o) const { return custom == o.custom && axes == o.axes; }
    bool operator!=(const MotionMapping &o) const { return !(*this == o); }
};

inline QString motionDofKey(int dof)
{
    static const char *keys[MotionDofCount] = {"linear.x", "linear.y", "linear.z",
                                               "angular.x", "angular.y", "angular.z"};
    return dof >= 0 && dof < MotionDofCount ? QString::fromLatin1(keys[dof]) : QString{};
}

inline int motionDofFromKey(const QString &key)
{
    for (int i = 0; i < MotionDofCount; ++i)
        if (motionDofKey(i) == key) return i;
    return -1;
}

/** Starting point for a custom mapping: the automatic differential-drive layout made explicit. */
inline MotionMapping defaultCustomMapping()
{
    MotionMapping m;
    m.custom = true;
    m.axes[LinearX] = {true, 1, true};   // SDL Y is negative when pushed forward.
    m.axes[AngularZ] = {true, 0, true};  // Stick left = positive (counter-clockwise) yaw.
    m.axes[LinearY] = {false, 0, true};
    m.axes[LinearZ] = {false, -1, false};
    m.axes[AngularX] = {false, -1, false};
    m.axes[AngularY] = {false, -1, false};
    return m;
}

/** True when every enabled DoF names an existing axis of a device with `axes` axes. */
inline bool motionValid(const MotionMapping &m, int axes)
{
    if (!m.custom) return true;
    for (const auto &b : m.axes) {
        if (b.source < -1 || b.source >= axes) return false;
        if (b.enabled && b.source < 0) return false;
    }
    return true;
}

/** Signed processed value (−32767..32767) for one DoF, or 0 when off / out of range. */
inline int motionValue(const MotionAxisBinding &b, const QVector<int> &processedAxes)
{
    if (!b.enabled || b.source < 0 || b.source >= processedAxes.size()) return 0;
    const int v = processedAxes[b.source];
    return b.inverted ? -v : v;
}

/** Any enabled DoF deflected beyond its dead zone (custom mappings only). */
inline bool motionDeflected(const MotionMapping &m, const QVector<int> &processedAxes)
{
    for (const auto &b : m.axes)
        if (motionValue(b, processedAxes) != 0) return true;
    return false;
}

} // namespace joystick
