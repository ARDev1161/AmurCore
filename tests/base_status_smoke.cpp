#include <QCoreApplication>
#include <array>
#include <limits>
#include "logic/basestatus.h"

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    using BaseStatus::Availability;
    using State = rc::api::v2::BaseState;
    const auto check = [](Availability availability, const char *text) {
        return BaseStatus::present(availability).text == QString::fromUtf8(text);
    };
    if (!check(Availability::Disconnected, "Base: disconnected") ||
        !check(Availability::StaleTransport, "Base: telemetry stale") ||
        !check(Availability::NoBase, "Base: not advertised") ||
        !check(Availability::NoOdometry, "Base: no odometry"))
        return 1;

    // Exercise the same classifier used by AmurCore, with a deterministic clock.
    Robot::Sensors sensors;
    const auto now = Telemetry::Clock::now();
    Telemetry::Receipt receipt;
    const auto view = [&](bool tls, Telemetry::Clock::time_point time) {
        const auto availability = BaseStatus::classify(tls, receipt, sensors, time);
        return BaseStatus::present(availability, sensors.base_state()).text;
    };
    if (view(true, now) != "Base: disconnected") return 6;
    receipt = {now, "ipv4:127.0.0.1:1234", true};
    sensors.mutable_robot_info()->set_robot_id("test");
    if (view(false, now) != "Base: disconnected" || view(true, now) != "Base: not advertised") return 7;
    sensors.mutable_robot_info()->mutable_base();
    if (view(true, now) != "Base: no odometry") return 8;
    sensors.mutable_base_state()->set_status(State::MOVING);
    if (view(true, now + std::chrono::seconds(3)) != "Base: moving" ||
        view(true, now + std::chrono::milliseconds(3001)) != "Base: telemetry stale") return 9;
    receipt.updated = now + std::chrono::seconds(4);
    sensors.clear_base_state();
    if (view(true, receipt.updated) != "Base: no odometry") return 10;
    sensors.mutable_base_state()->set_status(State::STOPPED);
    if (view(true, receipt.updated) != "Base: stopped") return 11;
    receipt = {};
    if (view(true, now + std::chrono::seconds(5)) != "Base: disconnected") return 12;
    receipt = {now + std::chrono::seconds(6), "ipv4:127.0.0.1:2345", true};
    sensors.mutable_base_state()->set_status(State::READY);
    if (view(true, receipt.updated) != "Base: ready") return 13;

    State state;
    const std::array<State::Status, 5> states{
        State::READY, State::MOVING, State::STOPPED, State::ERROR, State::STATUS_UNKNOWN};
    const std::array<const char *, 5> labels{
        "Base: ready", "Base: moving", "Base: stopped", "Base: error", "Base: unknown"};
    for (std::size_t i = 0; i < states.size(); ++i) {
        state.set_status(states[i]);
        const auto value = BaseStatus::present(Availability::Live, state);
        if (value.text != QString::fromUtf8(labels[i]) ||
            !value.details.contains(QStringLiteral("Measured velocity unavailable")))
            return 2;
    }

    state.set_status(State::MOVING);
    state.set_stamp_ns(42); // Simulation clock: not a wall-clock freshness signal.
    auto *twist = state.mutable_velocity();
    twist->mutable_linear()->set_x(0.125);
    twist->mutable_angular()->set_z(-0.25);
    twist->set_frame_id("base_link");
    const auto live = BaseStatus::present(Availability::Live, state);
    if (!live.text.startsWith(QStringLiteral("Base: moving | v:")) ||
        !live.text.contains(QStringLiteral("-0.25 rad/s")) ||
        !live.details.contains(QStringLiteral("Velocity frame: base_link")) ||
        !live.details.contains(QStringLiteral("ROS clock): 42 ns")))
        return 3;
    const auto stale = BaseStatus::present(Availability::StaleTransport, state);
    if (stale.text.contains(QStringLiteral("moving")) || stale.text.contains(QStringLiteral("v:")))
        return 4;
    twist->mutable_linear()->set_y(std::numeric_limits<double>::quiet_NaN());
    if (BaseStatus::present(Availability::Live, state).text != QStringLiteral("Base: moving"))
        return 5;
    return 0;
}
