#pragma once

#include "network/telemetry_receipt.h"
#include <QCoreApplication>

namespace LeaseObservation {
enum class State { Unavailable, Stale, NotReported, ReportedGrant, ReportedDenial };

// Call with the receipt and Sensors from the same locked stream snapshot.
// A reported grant is historical telemetry, not permission or a countdown.
inline State classify(const Telemetry::Receipt &receipt, const Robot::Sensors &sensors,
                      Telemetry::Clock::time_point now)
{
    if (!receipt.received() || !receipt.authenticated || receipt.updated > now ||
        !sensors.has_robot_info() || sensors.robot_info().robot_id().empty())
        return State::Unavailable;
    if (receipt.stale(now)) return State::Stale;
    if (!sensors.has_velocity_lease()) return State::NotReported;
    const auto &lease = sensors.velocity_lease();
    if (lease.robot_id() != sensors.robot_info().robot_id() || lease.session_id().empty())
        return State::NotReported;
    if (lease.granted())
        return lease.lease_id().empty() ? State::NotReported : State::ReportedGrant;
    return lease.rejection_reason().empty() ? State::NotReported : State::ReportedDenial;
}

inline QString text(State state)
{
    switch (state) {
    case State::Stale: return QCoreApplication::translate("LeaseObservation", "Drive lease report: telemetry stale");
    case State::NotReported: return QCoreApplication::translate("LeaseObservation", "Drive lease report: not reported");
    case State::ReportedGrant: return QCoreApplication::translate("LeaseObservation", "Last drive lease report: granted");
    case State::ReportedDenial: return QCoreApplication::translate("LeaseObservation", "Last drive lease report: declined");
    default: return QCoreApplication::translate("LeaseObservation", "Drive lease report: no trusted telemetry");
    }
}
}
