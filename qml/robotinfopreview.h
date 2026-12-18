#pragma once

#include "network/telemetry_receipt.h"

namespace RobotInfoPreview {

// The pointer is only valid while the caller holds the snapshot lock.
inline const rc::api::v2::RobotInfo *current(const Telemetry::Receipt &receipt,
                                            const Robot::Sensors &sensors,
                                            Telemetry::Clock::time_point now,
                                            bool requireTrusted)
{
    if (!receipt.received() || receipt.updated > now || receipt.stale(now) ||
        (requireTrusted && !receipt.authenticated) || !sensors.has_robot_info())
        return nullptr;
    return &sensors.robot_info();
}

} // namespace RobotInfoPreview
