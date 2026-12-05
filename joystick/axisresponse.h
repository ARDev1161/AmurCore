#pragma once
#include <algorithm>
#include <cmath>

namespace joystick {
constexpr int rawMin = -32768;
constexpr int rawMax = 32767;
constexpr int outputMax = 32767;

// Actual Rates-style curve, expressed as a fraction of the robot's
// configured command limit, not as an angular rate in degrees/s.
struct AxisResponse {
    int center = 0;
    int deadzone = 0;
    int centerRate = 100; // percent of full output per unit input at center
    int maxRate = 100;    // percent of full output at the endpoint
    int expo = 0;        // percent
};

inline AxisResponse defaultResponse(int axis)
{
    AxisResponse c;
    // Preserve the former base-control 6% deadzone as a visible default.
    if (axis == 0 || axis == 1 || axis == 3) c.deadzone = 1966;
    return c;
}

inline AxisResponse sanitized(AxisResponse c)
{
    c.center = std::clamp(c.center, rawMin, rawMax);
    c.deadzone = std::clamp(c.deadzone, 0, rawMax - rawMin);
    c.maxRate = std::clamp(c.maxRate, 0, 100);
    c.centerRate = std::clamp(c.centerRate, 0, c.maxRate);
    c.expo = std::clamp(c.expo, 0, 100);
    return c;
}

// All stages use raw SDL counts. Subtract the configured center exactly
// once, before applying the symmetric deadzone. Use int, not Sint16:
// a centered axis can span up to 65535 counts.
struct CenteredInput {
    int delta = 0;
    int afterDeadzone = 0;
    int remainingSpan = 0;
};

inline CenteredInput centeredInput(int raw, AxisResponse c)
{
    c = sanitized(c);
    const int delta = std::clamp(raw, rawMin, rawMax) - c.center;
    const int span = delta >= 0 ? rawMax - c.center : c.center - rawMin;
    const int magnitude = std::max(0, std::abs(delta) - c.deadzone);
    return {delta, delta < 0 ? -magnitude : magnitude,
        std::max(0, span - c.deadzone)};
}

inline double normalizedInput(int raw, AxisResponse c)
{
    const auto input = centeredInput(raw, c);
    if (input.afterDeadzone == 0 || input.remainingSpan == 0) return 0.0;
    return std::clamp(double(input.afterDeadzone) / input.remainingSpan, -1.0, 1.0);
}

inline double response(int raw, AxisResponse c)
{
    c = sanitized(c);
    const double x = normalizedInput(raw, c);
    const double a = std::abs(x), e = c.expo / 100.0;
    const double center = c.centerRate / 100.0, maximum = c.maxRate / 100.0;
    const double shaped = a * (a*a*a*a*a * e + a * (1.0 - e));
    return std::copysign(center * a + (maximum - center) * shaped, x);
}

inline int output(int raw, AxisResponse c)
{
    return int(std::lround(outputMax * response(raw, c)));
}
} // namespace joystick
