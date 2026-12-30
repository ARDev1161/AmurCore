// Headless gRPC integration test: real AmurCore service, no ROS2 or Qt event loop.
// Covers legacy unary RPC, v2 descriptor on the same wire, streamed controls,
// idle-stream mutex liveness and map update. No physical robot is required.
#include "network/server.h"

#include <atomic>
#include <chrono>
#include <iostream>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>

namespace {
void require(bool value, const char *description) {
    if (!value) {
        throw std::runtime_error(description);
    }
}
}  // namespace

int main() {
    // Deterministic transport-age and independent discovery-address regression.
    {
        Telemetry::LegacyBatteryCache cache;
        const auto now = Telemetry::Clock::now();
        Robot::Sensors pack;
        pack.mutable_batterystate()->set_present(true);
        pack.mutable_batterystate()->set_percentage(0.25f);
        int streamA = 0, streamB = 0, replacement = 0;
        cache.record({now, "ipv4:10.0.0.1:1234", false}, pack, &streamA);
        pack.mutable_batterystate()->set_percentage(0.75f);
        cache.record({now, "ipv6:[::ffff:10.0.0.2]:5678", false}, pack, &streamB);
        require(cache.find("10.0.0.1") && cache.find("10.0.0.2"), "Legacy peer cache lost a robot");
        require(cache.find("10.0.0.1")->battery.percentage() == 0.25f &&
                cache.find("10.0.0.2")->battery.percentage() == 0.75f,
                "Other peer overwrote selected battery");
        require(!cache.find("10.0.0.1")->receipt.stale(now + std::chrono::seconds(3)) &&
                cache.find("10.0.0.1")->receipt.stale(now + std::chrono::milliseconds(3001)),
                "Transport freshness boundary incorrect");
        pack.clear_batterystate();
        cache.record({now + std::chrono::seconds(4), "ipv4:10.0.0.1:4321", false}, pack, &replacement);
        require(!cache.disconnect(&streamA) && cache.find("10.0.0.1") &&
                !cache.find("10.0.0.1")->hasBattery &&
                !cache.find("10.0.0.1")->receipt.stale(now + std::chrono::seconds(4)),
                "Replacement stream or absent battery was not handled");
        require(cache.disconnect(&streamB) && !cache.find("10.0.0.2") && cache.find("10.0.0.1"),
                "Disconnect affected another robot");
        cache.clear();
        require(!cache.find("10.0.0.1"), "Rebind retained stale peer");
    }
    auto controls = std::make_shared<Robot::Controls>();
    auto sensors = std::make_shared<Robot::Sensors>();
    auto map = std::make_shared<map_service::GetMapResponse>();

    grpcServer service;
    service.setProtosPointers(controls, sensors, map);
    std::atomic<int> notifications{0};
    service.setSensorsUpdatedCallback([&notifications]() { ++notifications; });

    {
        std::lock_guard<std::mutex> lock(service.getMutex());
        controls->mutable_basecontrol()->set_linearvelocity(17.5);
        controls->mutable_basecontrol()->set_angularvelocity(-3.0);
    }

    grpc::ServerBuilder builder;
    int port = 0;
    builder.AddListeningPort("127.0.0.1:0", grpc::InsecureServerCredentials(), &port);
    builder.RegisterService(&service);
    auto server = builder.BuildAndStart();
    require(server != nullptr && port != 0, "Cannot start loopback gRPC server");
    auto channel = grpc::CreateChannel("127.0.0.1:" + std::to_string(port),
                                       grpc::InsecureChannelCredentials());
    auto stub = Robot::ClientOnRobot::NewStub(channel);
    try {
        // Legacy sensor telemetry contains no v2 descriptor; existing controls still work.
        {
            Robot::Sensors legacy;
            legacy.mutable_batterystate()->set_percentage(0.5);
            Robot::Controls reply;
            grpc::ClientContext context;
            require(stub->DataExchange(&context, legacy, &reply).ok(),
                    "Legacy unary DataExchange failed");
            require(reply.basecontrol().linearvelocity() == 0.0,
                    "Disconnected or unauthenticated control velocity must be zero");
            std::lock_guard<std::mutex> lock(service.getMutex());
            require(!sensors->has_robot_info(), "Legacy payload invented robot metadata");
        }

        Robot::Sensors modern;
        modern.mutable_batterystate()->set_percentage(0.9);
        auto *info = modern.mutable_robot_info();
        info->set_robot_id("unit-robot");
        info->set_display_name("Test robot");
        info->set_api_major(2);
        auto *cap = info->add_capabilities();
        cap->set_id("manual.velocity");
        cap->add_velocity_axes("linear.x");
        cap->add_velocity_axes("angular.z");

        {
            Robot::Controls reply;
            grpc::ClientContext context;
            require(stub->DataExchange(&context, modern, &reply).ok(),
                    "New unary DataExchange failed");
            std::lock_guard<std::mutex> lock(service.getMutex());
            require(sensors->robot_info().robot_id() == "unit-robot",
                    "Robot ID was not retained by workstation");
            require(sensors->robot_info().capabilities(0).velocity_axes_size() == 2,
                    "Velocity axes were not retained");
        }

        {
            grpc::ClientContext context;
            context.set_deadline(std::chrono::system_clock::now() + std::chrono::seconds(5));
            auto stream = stub->DataStreamExchange(&context);
            require(stream && stream->Write(modern), "Could not send v2 stream snapshot");
            Robot::Controls reply;
            require(stream->Read(&reply), "Could not read streamed controls");
            require(reply.basecontrol().linearvelocity() == 0.0 &&
                    reply.basecontrol().angularvelocity() == 0.0,
                    "Unauthenticated streaming controls must not carry motion");

            // A legacy peer may reuse an established stream after a v2
            // snapshot. Each Sensors frame is a complete snapshot: absent
            // descriptor and battery fields must not retain stale values.
            Robot::Sensors legacy_on_stream;
            require(stream->Write(legacy_on_stream),
                    "Could not send legacy snapshot on active v2 stream");
            require(stream->Read(&reply),
                    "No controls reply to legacy snapshot on v2 stream");
            {
                std::lock_guard<std::mutex> lock(service.getMutex());
                require(!sensors->has_robot_info(),
                        "Legacy stream snapshot retained stale v2 descriptor");
                require(!sensors->has_batterystate(),
                        "Legacy stream snapshot retained stale battery");
            }
            Robot::Sensors zero_battery;
            zero_battery.mutable_robot_info()->set_robot_id("unit-robot");
            zero_battery.mutable_batterystate()->set_present(true);
            zero_battery.mutable_batterystate()->set_percentage(0.0f);
            require(stream->Write(zero_battery),
                    "Could not restore v2 snapshot on active stream");
            require(stream->Read(&reply),
                    "No controls reply to restored v2 snapshot");
            {
                std::lock_guard<std::mutex> lock(service.getMutex());
                require(sensors->robot_info().robot_id() == "unit-robot",
                        "Restored stream snapshot lost robot identity");
                require(sensors->has_batterystate() && sensors->batterystate().present(),
                        "Zero-percent battery was confused with missing battery");
                require(sensors->batterystate().percentage() == 0.0f,
                        "Zero-percent battery value was not preserved");
            }

            // Give the server time to enter its next blocking Read. Otherwise
            // an old implementation could briefly release the lock and make a
            // race-dependent false positive in this regression test.
            std::this_thread::sleep_for(std::chrono::milliseconds(40));
            // GUI/control mutex must remain available while the peer is idle.
            bool unlocked_during_idle = false;
            for (int i = 0; i != 40; ++i) {
                if (service.getMutex().try_lock()) {
                    service.getMutex().unlock();
                    unlocked_during_idle = true;
                    break;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }
            context.TryCancel();
            stream->Finish();
            require(unlocked_during_idle, "Idle stream blocks workstation mutex");
            require(notifications.load() > 0, "Stream did not notify observer");
        }

        // Ending an older stream must not clear the most recent sender's
        // battery receipt. Ending that sender must remove it immediately.
        {
            grpc::ClientContext oldContext;
            grpc::ClientContext currentContext;
            const auto deadline = std::chrono::system_clock::now() + std::chrono::seconds(5);
            oldContext.set_deadline(deadline);
            currentContext.set_deadline(deadline);
            auto oldStream = stub->DataStreamExchange(&oldContext);
            auto currentStream = stub->DataStreamExchange(&currentContext);
            Robot::Sensors sample;
            sample.mutable_batterystate()->set_present(true);
            sample.mutable_batterystate()->set_percentage(0.5);
            Robot::Controls reply;
            require(oldStream && oldStream->Write(sample) && oldStream->Read(&reply),
                    "Old battery stream did not deliver");
            sample.mutable_batterystate()->set_percentage(0.75);
            require(currentStream && currentStream->Write(sample) && currentStream->Read(&reply),
                    "Current battery stream did not deliver");
            oldStream->WritesDone();
            require(oldStream->Finish().ok(), "Old battery stream did not finish");
            {
                std::lock_guard<std::mutex> lock(service.getMutex());
                const auto &receipt = service.telemetryReceiptLocked();
                require(!receipt.peer.empty() && !receipt.authenticated &&
                            receipt.updated != std::chrono::steady_clock::time_point{},
                        "Current sender's battery receipt was lost");
                require(sensors->has_batterystate() && sensors->batterystate().percentage() == 0.75,
                        "Old sender's disconnect affected the current battery");
                const auto *cached = service.legacyBatteryLocked("127.0.0.1");
                require(cached && cached->hasBattery && cached->battery.percentage() == 0.75,
                        "Current loopback peer was not retained in battery cache");
            }
            currentStream->WritesDone();
            require(currentStream->Finish().ok(), "Current battery stream did not finish");
            {
                std::lock_guard<std::mutex> lock(service.getMutex());
                require(service.telemetryReceiptLocked().updated == std::chrono::steady_clock::time_point{} &&
                            !sensors->has_batterystate(),
                        "Disconnected peer's battery did not clear");
                require(!service.legacyBatteryLocked("127.0.0.1"), "Disconnected peer remained cached");
            }
        }

        // The same workstation session can transition from a v2 peer to a
        // legacy peer. Unknown-field fallback must never leave the previous
        // robot's capabilities visible in the next Sensors snapshot.
        {
            Robot::Sensors legacy_after_v2;
            legacy_after_v2.mutable_batterystate()->set_percentage(0.25);
            Robot::Controls reply;
            grpc::ClientContext context;
            require(stub->DataExchange(&context, legacy_after_v2, &reply).ok(),
                    "Legacy unary reconnect after v2 stream failed");
            require(reply.basecontrol().linearvelocity() == 0.0,
                    "Disconnected or unauthenticated control velocity must be zero");
            std::lock_guard<std::mutex> lock(service.getMutex());
            require(!sensors->has_robot_info(),
                    "Legacy reconnect retained stale v2 descriptor");
            require(sensors->batterystate().percentage() == 0.25,
                    "Legacy sensor snapshot was not applied");
        }

        // Battery expiry is encoded as field absence, not 0%. A new
        // complete Sensors snapshot must clear the previous battery and
        // subsequently accept a recovered sample without leaking state.
        {
            Robot::Sensors without_battery;
            without_battery.mutable_robot_info()->set_robot_id("unit-robot");
            Robot::Controls reply;
            grpc::ClientContext context;
            require(stub->DataExchange(&context, without_battery, &reply).ok(),
                    "Battery-absent unary snapshot failed");
            std::lock_guard<std::mutex> lock(service.getMutex());
            require(!sensors->has_batterystate(),
                    "Battery field survived a complete snapshot without battery");
            require(sensors->has_robot_info(),
                    "Battery expiry incorrectly removed robot identity");
        }
        {
            Robot::Sensors recovered;
            recovered.mutable_robot_info()->set_robot_id("unit-robot");
            auto *pack = recovered.mutable_batterystate();
            pack->set_present(true);
            pack->set_percentage(0.76f);
            pack->set_power_supply_status(Power::BatteryState::CHARGING);
            Robot::Controls reply;
            grpc::ClientContext context;
            require(stub->DataExchange(&context, recovered, &reply).ok(),
                    "Recovered battery unary snapshot failed");
            std::lock_guard<std::mutex> lock(service.getMutex());
            require(sensors->has_batterystate() && sensors->batterystate().present(),
                    "Recovered battery missing after unary snapshot");
            require(sensors->batterystate().percentage() == 0.76f,
                    "Recovered battery percentage was not preserved");
            require(sensors->batterystate().power_supply_status() == Power::BatteryState::CHARGING,
                    "Recovered battery charging state was not preserved");
        }

        // Explicit pack removal from ROS must be distinct from 0% charge.
        // Legacy clients may send a present=false BatteryState field instead
        // of omitting it; the workstation must preserve that distinction.
        {
            Robot::Sensors removed;
            removed.mutable_robot_info()->set_robot_id("unit-robot");
            removed.mutable_batterystate()->set_present(false);
            removed.mutable_batterystate()->set_percentage(0.76f);
            Robot::Controls reply;
            grpc::ClientContext context;
            require(stub->DataExchange(&context, removed, &reply).ok(),
                    "Explicitly absent battery unary snapshot failed");
            std::lock_guard<std::mutex> lock(service.getMutex());
            require(sensors->has_batterystate(),
                    "Legacy explicitly absent battery field was dropped on the wire");
            require(!sensors->batterystate().present(),
                    "Explicitly absent battery was incorrectly marked present");
            require(sensors->robot_info().robot_id() == "unit-robot",
                    "Explicit battery removal damaged robot identity");
        }

        {
            grpc::ClientContext context;
            context.set_deadline(std::chrono::system_clock::now() + std::chrono::seconds(5));
            auto stream = stub->MapStream(&context);
            map_service::GetMapResponse update;
            update.set_map_seq(42);
            update.mutable_map()->set_width(1);
            update.mutable_map()->set_height(1);
            update.mutable_map()->set_resolution(0.05f);
            update.mutable_map()->set_data(std::string(1, char(0)));
            require(stream && stream->Write(update), "Cannot send map update");
            map_service::GetMapRequest ack;
            require(stream->Read(&ack), "Map service did not acknowledge snapshot");
            // Keep the same RPC alive across a second map snapshot. The
            // server must acknowledge both frames and retain the newest map.
            update.set_map_seq(43);
            update.mutable_map()->set_width(2);
            update.mutable_map()->set_data(std::string(2, char(0)));
            require(stream->Write(update), "Cannot send second map update");
            require(stream->Read(&ack), "Map service did not acknowledge second snapshot");
            stream->WritesDone();
            require(stream->Finish().ok(), "Map stream RPC failed");
            std::lock_guard<std::mutex> lock(service.getMapMutex());
            require(map->map_seq() == 43, "Latest map snapshot was not retained");
        }
        // Pose updates must acknowledge each frame on the SAME live RPC.
        // A new position must not reset the occupancy grid snapshot.
        {
            grpc::ClientContext context;
            context.set_deadline(std::chrono::system_clock::now() + std::chrono::seconds(5));
            auto stream = stub->PoseStream(&context);
            map_service::PoseState update;
            update.mutable_pose()->set_position_x(1.25f);
            require(stream && stream->Write(update), "Cannot send first pose update");
            map_service::PoseRequest ack;
            require(stream->Read(&ack), "Pose service did not acknowledge first update");
            update.mutable_pose()->set_position_x(-2.5f);
            require(stream->Write(update), "Cannot send second pose update");
            require(stream->Read(&ack), "Pose service did not acknowledge second update");
            // An absent pose is not an update; retain the last real odometry.
            update.Clear();
            require(stream->Write(update) && stream->Read(&ack),
                    "Pose service did not acknowledge empty update");
            // A Nav2 plan rides the pose stream; a pose-only frame keeps it,
            // a present empty plan clears both paths.
            auto *plan = update.mutable_plan();
            plan->set_frame_id("map");
            plan->add_points()->set_x(1.0);
            plan->add_points()->set_x(2.0);
            update.mutable_local_plan()->add_points()->set_y(0.5);
            update.set_plan_seq(3);
            require(stream->Write(update) && stream->Read(&ack), "Plan update not acknowledged");
            update.Clear();
            update.mutable_pose()->set_position_x(-2.5f);
            require(stream->Write(update) && stream->Read(&ack), "Pose after plan not acknowledged");
            {
                std::lock_guard<std::mutex> lock(service.getMapMutex());
                require(map->plan().points_size() == 2 && map->local_plan().points_size() == 1 &&
                        map->plan_seq() == 3, "Plan was not retained across a pose-only update");
            }
            update.Clear();
            update.mutable_plan()->set_frame_id("map");
            update.set_plan_seq(4);
            require(stream->Write(update) && stream->Read(&ack), "Plan clear not acknowledged");
            {
                std::lock_guard<std::mutex> lock(service.getMapMutex());
                require(map->has_plan() && map->plan().points_size() == 0 &&
                        map->local_plan().points_size() == 0, "Empty plan did not clear the paths");
            }
            stream->WritesDone();
            require(stream->Finish().ok(), "Pose stream RPC failed");
            std::lock_guard<std::mutex> lock(service.getMapMutex());
            require(map->robotpose().position_x() == -2.5f,
                    "Latest pose was not retained");
            require(map->map_seq() == 43, "Pose update reset map snapshot");
        }

        // Zone removal is a real empty snapshot, not an idle/no-change event.
        // It must clear the previous zone list without erasing map or pose.
        {
            grpc::ClientContext context;
            context.set_deadline(std::chrono::system_clock::now() + std::chrono::seconds(5));
            auto stream = stub->ZoneStream(&context);
            map_service::ZoneState update;
            update.mutable_zone_map()->add_zones()->set_id(7);
             update.set_zone_seq(21);
            require(stream && stream->Write(update), "Cannot send populated zone map");
            map_service::ZoneRequest ack;
            require(stream->Read(&ack), "Zone service did not acknowledge populated map");
            // Missing payload is not an explicit zone removal.
            update.clear_zone_map();
            update.set_zone_seq(22);
            require(stream->Write(update), "Cannot send absent zone payload");
            require(stream->Read(&ack), "Zone service did not acknowledge absent payload");
            {
                std::lock_guard<std::mutex> lock(service.getMapMutex());
                require(map->zone_map().zones_size() == 1 &&
                        map->zone_map().zones(0).id() == 7 &&
                        map->zone_seq() == 21,
                        "Absent ZoneMap cleared valid zones or advanced revision");
            }
            update.mutable_zone_map()->clear_zones();
            require(stream->Write(update), "Cannot send empty zone map");
            require(stream->Read(&ack), "Zone service did not acknowledge empty map");
            // Recovery on the same RPC must restore the new zone without
            // resurrecting the zone removed by the empty snapshot.
            update.mutable_zone_map()->add_zones()->set_id(19);
             update.set_zone_seq(23);
            require(stream->Write(update), "Cannot restore zone map on active RPC");
            require(stream->Read(&ack), "Zone service did not acknowledge restored map");
            stream->WritesDone();
            require(stream->Finish().ok(), "Zone stream RPC failed");
            std::lock_guard<std::mutex> lock(service.getMapMutex());
            require(map->zone_map().zones_size() == 1 &&
                    map->zone_map().zones(0).id() == 19,
                    "Restored zone snapshot retained stale zones or lost recovery");
            require(map->zone_seq() == 23, "ZoneStream did not retain latest zone revision");
             require(map->map_seq() == 43, "Zone update reset map snapshot");
            require(map->robotpose().position_x() == -2.5f,
                    "Zone update reset latest pose");
        }
        // A map-only snapshot must not erase pose and zones that arrived
        // on their independent streams. The legacy server assigned the whole
        // GetMapResponse and silently cleared both fields here.
        {
            grpc::ClientContext context;
            context.set_deadline(std::chrono::system_clock::now() + std::chrono::seconds(5));
            auto stream = stub->MapStream(&context);
            map_service::GetMapResponse update;
            update.set_map_seq(44);
            auto* grid = update.mutable_map();
            grid->set_width(2);
            grid->set_height(1);
            grid->set_resolution(0.05f);
            grid->set_frame_id("map");
            grid->set_data(std::string({char(0), char(100)}));
            require(stream && stream->Write(update), "Cannot send map-only refresh");
            map_service::GetMapRequest ack;
            require(stream->Read(&ack), "Map-only refresh was not acknowledged");
            {
                std::lock_guard<std::mutex> lock(service.getMapMutex());
                require(map->has_map() && map->map().width() == 2 &&
                        map->map().height() == 1 &&
                        map->map().data() == std::string({char(0), char(100)}),
                        "First occupancy grid payload was not preserved");
                require(map->robotpose().position_x() == -2.5f &&
                        map->zone_map().zones_size() == 1,
                        "First map-only frame erased pose or zones");
            }
            // A second map-only frame on the same RPC replaces the previous
            // occupancy payload; the independently streamed pose and zones
            // must remain intact.
            update.set_map_seq(45);
            grid->set_width(1);
            grid->set_height(1);
            grid->set_data(std::string(1, char(-1)));
            require(stream->Write(update), "Cannot send replacement occupancy grid");
            require(stream->Read(&ack), "Replacement occupancy grid was not acknowledged");
            stream->WritesDone();
            require(stream->Finish().ok(), "Map-only refresh RPC failed");
            std::lock_guard<std::mutex> lock(service.getMapMutex());
            require(map->map_seq() == 45, "Replacement map-only refresh did not advance map sequence");
            require(map->has_map() && map->map().width() == 1 &&
                    map->map().height() == 1 && map->map().frame_id() == "map" &&
                    map->map().data() == std::string(1, char(-1)),
                    "Map-only refresh did not preserve occupancy grid payload");
            require(map->robotpose().position_x() == -2.5f,
                    "Map-only refresh erased independently streamed pose");
            require(map->zone_map().zones_size() == 1 && map->zone_map().zones(0).id() == 19,
                    "Map-only refresh erased independently streamed zones");
        }
        // Legacy MapStream can include map, pose and zones in one snapshot.
        // An ensuing map-only frame must not discard these optional fields.
        {
            grpc::ClientContext context;
            context.set_deadline(std::chrono::system_clock::now() + std::chrono::seconds(5));
            auto stream = stub->MapStream(&context);
            require(static_cast<bool>(stream), "Cannot open legacy combined MapStream");
            map_service::GetMapResponse combined;
            combined.set_map_seq(46);
            combined.set_zone_seq(12);
            combined.mutable_map()->set_width(1);
            combined.mutable_map()->set_height(1);
            combined.mutable_map()->set_resolution(0.05f);
            combined.mutable_map()->set_data(std::string(1, char(42)));
            combined.mutable_robotpose()->set_position_x(9.0f);
            combined.mutable_zone_map()->add_zones()->set_id(27);
            map_service::GetMapRequest ack;
            require(stream->Write(combined) && stream->Read(&ack),
                    "Combined legacy map/pose/zone snapshot was not acknowledged");
            combined.clear_robotpose();
            combined.clear_zone_map();
            combined.set_map_seq(47);
            combined.mutable_map()->set_data(std::string(1, char(43)));
            require(stream->Write(combined) && stream->Read(&ack),
                    "Map-only update after combined legacy snapshot was not acknowledged");
            stream->WritesDone();
            require(stream->Finish().ok(), "Combined legacy MapStream failed");
            std::lock_guard<std::mutex> lock(service.getMapMutex());
            require(map->map_seq() == 47 && map->map().data() == std::string(1, char(43)),
                    "Legacy combined stream did not retain newest map");
            require(map->robotpose().position_x() == 9.0f,
                    "Map-only frame erased legacy combined-stream pose");
            require(map->zone_map().zones_size() == 1 && map->zone_map().zones(0).id() == 27,
                    "Map-only frame erased legacy combined-stream zones");
            require(map->zone_seq() == 12,
                    "Map-only frame reset legacy combined-stream zone sequence");
        }
        // A transient map publication with no OccupancyGrid field must not
        // erase the last valid grid. An explicitly present but empty grid,
        // however, is a legitimate replacement (e.g. map reset).
        {
            grpc::ClientContext context;
            context.set_deadline(std::chrono::system_clock::now() + std::chrono::seconds(5));
            auto stream = stub->MapStream(&context);
            require(static_cast<bool>(stream), "Cannot open map-presence stream");
            map_service::GetMapResponse update;
            map_service::GetMapRequest ack;
            update.set_map_seq(48);
            require(stream->Write(update) && stream->Read(&ack),
                    "Absent-grid map snapshot was not acknowledged");
            {
                std::lock_guard<std::mutex> lock(service.getMapMutex());
                require(map->has_map() && map->map().data() == std::string(1, char(43)),
                        "Absent OccupancyGrid incorrectly erased previous map");
            }
            update.set_map_seq(49);
            // A partial grid must not replace the last complete map or revision.
            update.mutable_map()->set_width(2);
            update.mutable_map()->set_height(1);
            update.mutable_map()->set_data(std::string(1, char(0)));
            require(stream->Write(update) && stream->Read(&ack),
                    "Partial grid frame was not acknowledged");
            {
                std::lock_guard<std::mutex> lock(service.getMapMutex());
                require(map->map_seq() == 47 && map->map().data() == std::string(1, char(43)),
                        "Partial OccupancyGrid replaced valid map");
            }
            update.mutable_map()->set_width(0);
            update.mutable_map()->set_height(0);
            update.mutable_map()->clear_data();
            require(stream->Write(update) && stream->Read(&ack),
                    "Explicitly empty grid was not acknowledged");
            stream->WritesDone();
            require(stream->Finish().ok(), "Map-presence stream failed");
            std::lock_guard<std::mutex> lock(service.getMapMutex());
            require(map->map_seq() == 49 && map->has_map() &&
                    map->map().width() == 0 && map->map().height() == 0 &&
                    map->map().data().empty(),
                    "Explicitly empty grid failed to replace previous map");
            require(map->robotpose().position_x() == 9.0f &&
                    map->zone_map().zones_size() == 1 && map->zone_map().zones(0).id() == 27 &&
                    map->zone_seq() == 12,
                    "Map presence transition erased independent pose or zones");
        }
        // Plaintext server with insecure control: a robot stream without TLS
        // carries navigation goals and returns the agent's failure reason.
        {
            service.setInsecureControl(true);
            grpc::ClientContext context;
            auto stream = stub->DataStreamExchange(&context);
            Robot::Sensors robot;
            robot.mutable_robot_info()->set_robot_id("plain-robot");
            robot.mutable_robot_info()->set_api_major(2);
            Robot::Controls reply;
            require(stream && stream->Write(robot) && stream->Read(&reply),
                    "Insecure-control stream did not exchange snapshots");
            // A trusted session starts without commands; the operator sends one now.
            {
                std::lock_guard<std::mutex> lock(service.getMutex());
                auto *nav = controls->mutable_navcontrol();
                nav->set_command_id("insecure-goal-1");
                nav->mutable_go_to_pose()->mutable_pose()->set_x(1.5);
            }
            require(stream->Write(robot) && stream->Read(&reply),
                    "Insecure-control stream did not exchange the goal");
            require(reply.navcontrol().command_id() == "insecure-goal-1" &&
                    reply.navcontrol().has_go_to_pose(),
                    "Insecure control dropped the navigation goal");
            auto *status = robot.mutable_navcontrolstatus();
            status->set_command_id("insecure-goal-1");
            status->set_status(Navigation::FAILURE);
            status->set_detail("Nav2 is not running: no navigate_to_pose action server");
            require(stream->Write(robot) && stream->Read(&reply),
                    "Insecure-control status was not exchanged");
            {
                std::lock_guard<std::mutex> lock(service.getMutex());
                require(sensors->navcontrolstatus().detail() ==
                            "Nav2 is not running: no navigate_to_pose action server",
                        "Navigation failure reason was not delivered to the operator");
            }
            stream->WritesDone();
            require(stream->Finish().ok(), "Insecure-control stream failed");
            {
                std::lock_guard<std::mutex> lock(service.getMutex());
                require(!sensors->has_robot_info() && !controls->has_navcontrol(),
                        "Insecure-control session state survived disconnect");
            }
            service.setInsecureControl(false);
        }
    } catch (const std::exception &e) {
        server->Shutdown();
        std::cerr << "gRPC transport smoke failed: " << e.what() << std::endl;
        return 1;
    }
    server->Shutdown();
    std::cout << "gRPC legacy/v2 stream, map and UI-mutex smoke: PASS" << std::endl;
    return 0;
}
