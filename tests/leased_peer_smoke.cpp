// Real AmurCore and rc_agent mTLS peer test. The sink only observes the
// existing velocity admission gate; this process never publishes ROS commands.
#include "network/server.h"
#include "peer/network/client.h"
#include "peer/network/v2_velocity_gate.h"

#include <atomic>
#include <chrono>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <thread>

using namespace std::chrono_literals;
namespace v2 = rc::api::v2;

namespace {
void require(bool ok, const char *message) {
    if (!ok) throw std::runtime_error(message);
}
std::string pem(const std::string &directory, const char *file) {
    std::ifstream in(directory + '/' + file);
    require(in.good(), "Cannot open temporary TLS fixture");
    return {std::istreambuf_iterator<char>(in), {}};
}

void run(const std::string &directory) {
    grpc::SslServerCredentialsOptions server_tls;
    server_tls.pem_root_certs = pem(directory, "ca.pem");
    server_tls.pem_key_cert_pairs.push_back(
        {pem(directory, "operator.key"), pem(directory, "operator.pem")});
    server_tls.client_certificate_request = GRPC_SSL_REQUEST_AND_REQUIRE_CLIENT_CERTIFICATE_AND_VERIFY;
    grpc::SslCredentialsOptions client_tls{
        server_tls.pem_root_certs, pem(directory, "robot.key"), pem(directory, "robot.pem")};

    auto controls = std::make_shared<Robot::Controls>();
    auto measured = std::make_shared<Robot::Sensors>();
    auto agent_sensors = std::make_shared<Robot::Sensors>();
    auto agent_controls = std::make_shared<Robot::Controls>();
    const std::string advertised_pipeline = "videotestsrc ! fakesink";
    agent_sensors->mutable_video_stream()->set_pipeline(advertised_pipeline);
    auto *info = agent_sensors->mutable_robot_info();
    info->set_robot_id("robot-001");
    info->set_api_major(2);
    info->set_api_minor(1);
    auto *base = info->mutable_base();
    base->set_command_frame_id("base_link");
    auto *x = base->add_axis_limits();
    x->set_axis(v2::LINEAR_X);
    x->set_min_velocity(-0.2);
    x->set_max_velocity(0.2);

    auto operator_map = std::make_shared<map_service::GetMapResponse>();
    auto agent_map = std::make_shared<map_service::GetMapResponse>();
    agent_map->set_map_seq(1);
    agent_map->mutable_map()->set_width(2);
    agent_map->mutable_map()->set_height(1);
    agent_map->mutable_map()->set_resolution(0.05f);
    agent_map->mutable_map()->set_data(std::string("\0\x64", 2));
    agent_map->mutable_robotpose()->set_position_x(1.5f);
    agent_map->set_zone_seq(1);
    agent_map->mutable_zone_map()->add_zones()->set_name("aisle");

    grpcServer svc;
    svc.setProtosPointers(controls, measured, operator_map);
    std::atomic<unsigned> ticks{0}, accepted{0};
    std::atomic<bool> stopped{false}, invalid{false}, video_seen{false};
    // Feed a release, then a held deadman. This is the existing server
    // boundary, not a substitute for a physical joystick/Qt test.
    svc.setSensorsUpdatedCallback([&] {
        std::lock_guard<std::mutex> lock(svc.getMutex());
        if (measured->has_video_stream() &&
            measured->video_stream().pipeline() == advertised_pipeline)
            video_seen = true;
        const bool pressed = ++ticks > 1 && accepted.load() == 0;
        auto &intent = svc.getTeleopIntent();
        intent.sample_time = TeleopIntent::Clock::now();
        intent.deadman_released = !pressed;
        controls->set_request_velocity_lease(pressed);
        controls->clear_velocity_command();
        if (!pressed || !measured->has_velocity_lease()) return;
        const auto &lease = measured->velocity_lease();
        auto *cmd = controls->mutable_velocity_command();
        cmd->set_robot_id(lease.robot_id());
        cmd->set_session_id(lease.session_id());
        cmd->set_lease_id(lease.lease_id());
        cmd->set_deadman(true);
        cmd->mutable_velocity()->set_frame_id("base_link");
        cmd->mutable_velocity()->mutable_linear()->set_x(0.12);
    });

    int port = 0;
    grpc::ServerBuilder builder;
    builder.AddListeningPort("127.0.0.1:0", grpc::SslServerCredentials(server_tls), &port);
    builder.RegisterService(&svc);
    auto server = builder.BuildAndStart();
    require(server && port > 0, "Cannot start TLS server");
    auto channel = grpc::CreateChannel("localhost:" + std::to_string(port), grpc::SslCredentials(client_tls));
    require(channel->WaitForConnected(std::chrono::system_clock::now() + 3s), "mTLS handshake failed");
    v2::VelocityGate gate;
    grpcClient agent(channel, agent_controls, agent_sensors, agent_map, false);
    agent.setVelocityCallbacks(
        [&](const std::string &session, const std::string &lease, std::chrono::milliseconds duration) {
            return gate.grant(session, lease, v2::VelocityGate::Clock::now(), duration);
        },
        [&](const v2::VelocityCommand &cmd) {
            const auto &v = cmd.velocity();
            if (!cmd.deadman() || v.linear().x() != 0.12 || v.angular().z() != 0 ||
                v.frame_id() != "base_link" || v.sequence() != accepted.load() + 1 ||
                stopped.load() ||
                v.valid_for_ms() == 0 ||
                v.valid_for_ms() >= static_cast<std::uint32_t>(TeleopIntent::max_age.count()) ||
                !gate.admit(v, cmd.session_id(), cmd.lease_id(), cmd.deadman(),
                            v2::VelocityGate::Clock::now())) {
                invalid = true;
                return false;
            }
            ++accepted;
            return true;
        },
        [&] {
            gate.revoke();
            if (gate.stopPending(v2::VelocityGate::Clock::now())) stopped = true;
        });
    std::thread transport([&] { agent.DataStreamExchange(); });
    const auto deadline = std::chrono::steady_clock::now() + 3s;
    while (!stopped.load() && !invalid.load() && std::chrono::steady_clock::now() < deadline)
        std::this_thread::sleep_for(1ms);
    const bool stopped_by_release = stopped.load();
    // Match production: the same configured mTLS channel carries data, map,
    // pose and zones. Backing protobufs are not shared between the peers.
    std::thread map_transport([&] { agent.MapStream(); });
    std::thread pose_transport([&] { agent.PoseStream(); });
    std::thread zone_transport([&] { agent.ZoneStream(); });
    const auto wait_map = [&](auto matches) {
        const auto end = std::chrono::steady_clock::now() + 2s;
        while (std::chrono::steady_clock::now() < end) {
            {
                std::lock_guard<std::mutex> lock(svc.getMapMutex());
                if (matches(*operator_map)) return true;
            }
            std::this_thread::sleep_for(5ms);
        }
        return false;
    };
    const bool initial_map = wait_map([](const auto &m) {
        return m.map_seq() == 1 && m.map().width() == 2 &&
            m.map().data() == std::string("\0\x64", 2) &&
            m.has_robotpose() && m.robotpose().position_x() == 1.5f &&
            m.zone_seq() == 1 && m.zone_map().zones_size() == 1 &&
            m.zone_map().zones(0).name() == "aisle";
    });
    {
        std::lock_guard<std::mutex> lock(*agent.getMapMutex());
        agent_map->mutable_robotpose()->set_position_x(2.5f);
        agent_map->set_zone_seq(2);
        agent_map->mutable_zone_map()->clear_zones();
    }
    const bool pose_and_zone_update = wait_map([](const auto &m) {
        return m.map_seq() == 1 && m.map().data() == std::string("\0\x64", 2) &&
            m.robotpose().position_x() == 2.5f && m.zone_seq() == 2 &&
            m.has_zone_map() && m.zone_map().zones_size() == 0;
    });
    {
        std::lock_guard<std::mutex> lock(*agent.getMapMutex());
        agent_map->set_map_seq(2);
        agent_map->mutable_map()->set_data(std::string("\x64\0", 2));
    }
    const bool map_update = wait_map([](const auto &m) {
        return m.map_seq() == 2 && m.map().data() == std::string("\x64\0", 2) &&
            m.robotpose().position_x() == 2.5f && m.zone_seq() == 2;
    });
    {
        std::lock_guard<std::mutex> lock(svc.getMutex());
        auto *nav = controls->mutable_navcontrol();
        nav->set_command_id("route-42");
        nav->mutable_follow_waypoints()->add_waypoints()->set_x(3.0);
        auto *config = controls->mutable_video_config();
        config->set_use_widget_size(true);
        config->mutable_requested_source()->set_name("/synthetic/camera");
        config->mutable_requested_source()->set_type(video::ROS_IMAGE_TOPIC);
        config->mutable_format()->set_width(320);
        config->mutable_format()->set_height(240);
        config->mutable_format()->set_fps(15);
        config->mutable_format()->set_bitrate_kbps(350);
    }
    bool nav_arrived = false;
    for (const auto end = std::chrono::steady_clock::now() + 1s;
         std::chrono::steady_clock::now() < end && !nav_arrived;) {
        {
            std::lock_guard<std::mutex> lock(*agent.getMutex());
            const auto &nav = agent_controls->navcontrol();
            const auto &config = agent_controls->video_config();
            nav_arrived = nav.command_id() == "route-42" && nav.follow_waypoints().waypoints_size() == 1 &&
                         config.use_widget_size() && config.format().width() == 320 &&
                         config.format().height() == 240 && config.format().fps() == 15 &&
                         config.format().bitrate_kbps() == 350;
            if (nav_arrived) {
                // Simulated backend acknowledgment, independent of the real
                // GStreamer sender/caps test in rc_agent.
                auto *status = agent_sensors->mutable_video_stream()->mutable_status();
                *status->mutable_format() = config.format();
                *status->mutable_active_source() = config.requested_source();
                // This fixture checks wire correlation only, not a ROS result.
                auto *response = agent_sensors->mutable_navcontrolstatus();
                response->set_command_id(nav.command_id());
                response->set_status(Navigation::IN_PROGRESS);
            }
        }
        std::this_thread::sleep_for(5ms);
    }
    bool nav_echo = false;
    for (const auto end = std::chrono::steady_clock::now() + 1s;
         std::chrono::steady_clock::now() < end && !nav_echo;) {
        {
            std::lock_guard<std::mutex> lock(svc.getMutex());
            const auto &status = measured->video_stream().status();
            nav_echo = measured->navcontrolstatus().command_id() == "route-42" &&
                       measured->navcontrolstatus().status() == Navigation::IN_PROGRESS &&
                       status.active_source().name() == "/synthetic/camera" &&
                       status.format().width() == 320 && status.format().height() == 240 &&
                       status.format().fps() == 15 && status.format().bitrate_kbps() == 350;
        }
        std::this_thread::sleep_for(5ms);
    }
    // The robot would be a fresh producer on reconnect, without old task status.
    // Keep a same-certificate auxiliary RPC alive across control teardown.
    // Old streams must not repopulate cleared state.
    auto stub = Robot::ClientOnRobot::NewStub(channel);
    grpc::ClientContext delayed_context;
    delayed_context.set_deadline(std::chrono::system_clock::now() + 3s);
    auto delayed_pose = stub->PoseStream(&delayed_context);
    map_service::PoseState pose;
    map_service::PoseRequest pose_ack;
    pose.mutable_pose()->set_position_x(3.5f);
    const bool delayed_bound = delayed_pose->Write(pose) && delayed_pose->Read(&pose_ack);
    // The separately running auxiliary workers represent the production
    // reconnect policy while only the data RPC is deliberately dropped.
    grpcClient retrying_map_peer(channel, agent_controls, agent_sensors, agent_map, true);
    std::thread retry_map([&] { retrying_map_peer.MapStream(); });
    std::thread retry_pose([&] { retrying_map_peer.PoseStream(); });
    std::thread retry_zone([&] { retrying_map_peer.ZoneStream(); });
    // Restore the agent-side cached pose after the delayed fixture write, and
    // ensure that a quiet period follows before the data session is replaced.
    const bool retrying_before_disconnect = wait_map([](const auto &m) {
        return m.has_robotpose() && m.robotpose().position_x() == 2.5f;
    });
    agent.stopStream();
    transport.join();
    map_transport.join();
    pose_transport.join();
    zone_transport.join();
    agent_sensors->clear_navcontrolstatus(); // agent thread has joined
    agent_sensors->mutable_video_stream()->clear_status();
    const bool cleared = wait_map([](const auto &m) {
        return !m.has_robotpose() && !m.has_map() && !m.has_zone_map();
    });
    grpc::ClientContext reconnect_context;
    reconnect_context.set_deadline(std::chrono::system_clock::now() + 5s);
    auto reconnected = stub->DataStreamExchange(&reconnect_context);
    Robot::Controls reconnect_controls;
    const bool reconnect_ok = reconnected->Write(*agent_sensors) &&
                              reconnected->Read(&reconnect_controls);
    pose.mutable_pose()->set_position_x(99.0f);
    const bool stale_pose_accepted = delayed_pose->Write(pose) && delayed_pose->Read(&pose_ack);
    delayed_pose->WritesDone();
    delayed_pose->Finish();
    const bool refreshed = wait_map([](const auto &m) {
        return m.has_map() && m.map_seq() == 2 &&
            m.has_robotpose() && m.robotpose().position_x() == 2.5f &&
            m.has_zone_map() && m.zone_seq() == 2;
    });
    retrying_map_peer.stopStream();
    retry_map.join();
    retry_pose.join();
    retry_zone.join();
    reconnect_context.TryCancel();
    reconnected->Finish();
    server->Shutdown();
    require(!invalid.load(), "Lease delivered an invalid SI command");
    // The server may have already copied one response when the simulated
    // operator releases. No new motion may be admitted after revocation.
    require(accepted.load() >= 1 && accepted.load() <= 2,
            "Expected bounded mTLS-authorized SI commands");
    require(stopped_by_release, "Deadman release did not revoke and latch a stop");
    require(initial_map, "mTLS map, live pose or initial zones not received");
    require(pose_and_zone_update, "mTLS pose/zone update modified the occupancy grid");
    require(map_update, "mTLS map update discarded the latest pose or zone revision");
    require(delayed_bound, "Auxiliary mTLS stream did not bind to the active robot");
    require(retrying_before_disconnect, "Retrying pose worker did not start before reconnect");
    require(cleared, "Disconnected v2 session retained map, pose, or zones");
    require(nav_arrived && nav_echo && !reconnect_controls.has_navcontrol() &&
            !reconnect_controls.has_video_config(),
            "Navigation/video request round-trip or disconnect invalidation failed");
    require(reconnect_ok && refreshed, "Quiet auxiliary streams did not refresh after data reconnect");
    require(!stale_pose_accepted, "An old auxiliary stream repopulated a disconnected pose");
    require(video_seen.load(), "Robot GStreamer descriptor did not arrive on the authenticated stream");
    {
        std::lock_guard<std::mutex> lock(svc.getMutex());
        require(!measured->has_video_stream(), "Disconnected v2 session retained the robot video pipeline");
    }
}
} // namespace

int main(int argc, char **argv) {
    try {
        require(argc == 2, "Pass the temporary certificate directory");
        run(argv[1]);
        std::cout << "mTLS leased SI velocity, deadman release, map/pose/zones, Nav ID and video format round-trip PASS\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
