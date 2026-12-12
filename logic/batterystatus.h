#pragma once

#include <cmath>
#include <QString>
#include "network/protobuf/power.pb.h"

// Protocol fraction is 0..1; NaN and out-of-range values are unknown.
inline double batteryChargeFraction(const Power::BatteryState &battery)
{
    const double value = battery.percentage();
    return battery.present() && std::isfinite(value) && value >= 0.0 && value <= 1.0 ? value : -1.0;
}

// Pure presentation policy. Never confuse absent telemetry with an empty pack.
// Keep it independent of the Qt widget lifecycle for offscreen regression tests.
inline QString batteryStatusText(const Power::BatteryState &battery)
{
    if (!battery.present()) {
        return {};
    }
    QString result = QStringLiteral("Battery: unknown");
    const double percentage = batteryChargeFraction(battery);
    if (percentage >= 0.0) {
        result = QStringLiteral("Battery: %1%").arg(qRound(percentage * 100.0));
    }
    if (battery.power_supply_status() == Power::BatteryState::CHARGING) {
        result += QStringLiteral(" (charging)");
    }
    return result;
}
