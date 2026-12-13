#pragma once

#include <chrono>
#include <string>
#include <unordered_map>
#include <algorithm>
#include <cstddef>
#include "network/protobuf/robot.pb.h"

namespace Telemetry {
using Clock = std::chrono::steady_clock;
inline constexpr auto maxReceiptAge = std::chrono::seconds(3);

// This is the age of the complete Sensors packet, not a sensor sample.
struct Receipt {
    Clock::time_point updated{};
    std::string peer;
    bool authenticated = false; // trusted session: mutual TLS, or plaintext with insecure control
    bool tls = false;           // the session really is mutual TLS

    bool received() const { return updated != Clock::time_point{}; }
    bool stale(Clock::time_point now) const
    { return received() && now - updated > maxReceiptAge; }
};

inline std::string discoveryAddress(const std::string &peer)
{
    // Discovery uses IPv4. gRPC may represent it as an IPv4-mapped IPv6 peer.
    const std::string v4 = "ipv4:";
    const std::string mapped = "ipv6:[::ffff:";
    if (peer.compare(0, v4.size(), v4) == 0) {
        const auto end = peer.find(':', v4.size());
        if (end != std::string::npos) return peer.substr(v4.size(), end - v4.size());
    }
    if (peer.compare(0, mapped.size(), mapped) == 0) {
        const auto end = peer.find("]:", mapped.size());
        if (end != std::string::npos) return peer.substr(mapped.size(), end - mapped.size());
    }
    return {};
}

struct BatterySnapshot {
    Receipt receipt;
    bool hasBattery = false;
    Power::BatteryState battery;
    const void *stream = nullptr; // identity only; never dereferenced
};

// Legacy peers have no authenticated identity. Isolate battery display by
// discovery address without changing the shared control/transport contract.
// Caller holds the server mutex. Keep memory bounded for unknown peers.
class LegacyBatteryCache {
public:
    static constexpr std::size_t maxPeers = 32;

    void record(const Receipt &receipt, const Robot::Sensors &sensors, const void *stream)
    {
        const auto address = discoveryAddress(receipt.peer);
        if (receipt.authenticated || address.empty()) return;
        if (entries_.find(address) == entries_.end() && entries_.size() >= maxPeers) {
            const auto oldest = std::min_element(entries_.begin(), entries_.end(),
                [](const auto &a, const auto &b) {
                    return a.second.receipt.updated < b.second.receipt.updated;
                });
            entries_.erase(oldest);
        }
        auto &entry = entries_[address];
        entry.receipt = receipt;
        entry.hasBattery = sensors.has_batterystate();
        entry.battery.Clear();
        if (entry.hasBattery) entry.battery.CopyFrom(sensors.batterystate());
        entry.stream = stream;
    }

    const BatterySnapshot *find(const std::string &address) const
    {
        const auto it = entries_.find(address);
        return it == entries_.end() ? nullptr : &it->second;
    }

    bool disconnect(const void *stream)
    {
        if (!stream) return false;
        bool removed = false;
        for (auto it = entries_.begin(); it != entries_.end();) {
            if (it->second.stream == stream) {
                it = entries_.erase(it);
                removed = true;
            } else ++it;
        }
        return removed;
    }

    void clear() { entries_.clear(); }

private:
    std::unordered_map<std::string, BatterySnapshot> entries_;
};
} // namespace Telemetry
