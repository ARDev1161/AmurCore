#pragma once

#include <QCoreApplication>
#include <QString>
#include <QStringList>
#include <cmath>

#include "network/telemetry_receipt.h"
#include "network/protobuf/rc_api_v2.pb.h"

namespace BaseStatus {
enum class Availability { Disconnected, StaleTransport, NoBase, NoOdometry, Live };

// Pure snapshot classification; caller holds the server mutex while reading.
inline Availability classify(bool authenticatedNetwork, const Telemetry::Receipt &receipt,
                             const Robot::Sensors &sensors, Telemetry::Clock::time_point now)
{
    if (!authenticatedNetwork || !receipt.authenticated || !receipt.received() ||
        !sensors.has_robot_info() || sensors.robot_info().robot_id().empty())
        return Availability::Disconnected;
    if (receipt.stale(now)) return Availability::StaleTransport;
    if (!sensors.robot_info().has_base()) return Availability::NoBase;
    if (!sensors.has_base_state()) return Availability::NoOdometry;
    return Availability::Live;
}

struct Presentation {
    QString text;
    QString details;
};

inline Presentation present(Availability availability,
                            const rc::api::v2::BaseState &state = {})
{
    const auto tr = [](const char *text) {
        return QCoreApplication::translate("BaseStatus", text);
    };
    switch (availability) {
    case Availability::Disconnected:
        return {tr("Base: disconnected"), tr("No authenticated robot telemetry")};
    case Availability::StaleTransport:
        return {tr("Base: telemetry stale"), tr("No new robot telemetry received for more than 3 s")};
    case Availability::NoBase:
        return {tr("Base: not advertised"), tr("The robot does not advertise a controllable base")};
    case Availability::NoOdometry:
        return {tr("Base: no odometry"), tr("No current base odometry reported by the robot")};
    case Availability::Live:
        break;
    }
    using State = rc::api::v2::BaseState;
    QString text;
    switch (state.status()) {
    case State::READY: text = tr("Base: ready"); break;
    case State::MOVING: text = tr("Base: moving"); break;
    case State::STOPPED: text = tr("Base: stopped"); break;
    case State::ERROR: text = tr("Base: error"); break;
    default: text = tr("Base: unknown"); break;
    }

    QStringList details{text, tr("Reported base state; not a manual-control permission")};
    const auto &v = state.velocity();
    const auto finite = [](const rc::api::v2::Vector3 &p) {
        return std::isfinite(p.x()) && std::isfinite(p.y()) && std::isfinite(p.z());
    };
    if (state.has_velocity() && v.has_linear() && v.has_angular() &&
        finite(v.linear()) && finite(v.angular())) {
        text += tr(" | v: %1 %2 %3 m/s | ω: %4 %5 %6 rad/s")
            .arg(v.linear().x(), 0, 'f', 2).arg(v.linear().y(), 0, 'f', 2)
            .arg(v.linear().z(), 0, 'f', 2).arg(v.angular().x(), 0, 'f', 2)
            .arg(v.angular().y(), 0, 'f', 2).arg(v.angular().z(), 0, 'f', 2);
        if (!v.frame_id().empty())
            details << tr("Velocity frame: %1").arg(QString::fromStdString(v.frame_id()));
    } else {
        details << tr("Measured velocity unavailable");
    }
    if (state.has_pose() && !state.pose().frame_id().empty())
        details << tr("Pose frame: %1").arg(QString::fromStdString(state.pose().frame_id()));
    if (state.stamp_ns() != 0)
        details << tr("Odometry source stamp (ROS clock): %1 ns").arg(qlonglong(state.stamp_ns()));
    return {text, details.join(QLatin1Char('\n'))};
}
} // namespace BaseStatus
