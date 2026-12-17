#pragma once
#include <chrono>
#include <cstdint>

// Local only, guarded by the same mutex as Controls and Sensors.
struct TeleopIntent {
    using Clock = std::chrono::steady_clock;
    Clock::time_point sample_time{};
    bool deadman_released = false;
    // Display-only: binds the evaluated deadman reading to the input profile/device.
    std::uint64_t input_generation = 0;
    // Also the velocity command TTL (valid_for_ms = max_age - sample age).
    // rc_agent revokes the lease when one DataStream round trip reaches the
    // TTL; with 250 ms an operator behind a VPN and a robot on Wi-Fi
    // (RTT 100-160 ms) lost the lease after the first command. The robot's
    // cmd_vel_guard still zeroes the base 500 ms after the last command.
    static constexpr auto max_age = std::chrono::milliseconds(500);
};
