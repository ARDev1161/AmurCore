#include <cmath>
#include "server.h"
#include <algorithm>
#include <memory>

namespace {
bool authenticatedTls(grpc::ServerContext *context)
{
    const auto auth = context->auth_context();
    if (!auth || !auth->IsPeerAuthenticated()) return false;
    const auto transport = auth->FindPropertyValues("transport_security_type");
    return transport.size() == 1 && transport.front() == "ssl";
}

bool peerMatchesRobot(grpc::ServerContext *context, const std::string &robot_id)
{
    const auto auth = context->auth_context();
    if (!auth || robot_id.empty()) return false;
    const auto identities = auth->GetPeerIdentity();
    return std::any_of(identities.begin(), identities.end(), [&](const auto &identity) {
        return std::string(identity.data(), identity.size()) == robot_id;
    });
}
/// "ipv4:10.0.0.5:51234" -> "ipv4:10.0.0.5": a robot's streams share the host,
/// not necessarily the source port.
std::string peerHost(const std::string &peer)
{
    const auto colon = peer.rfind(':');
    return colon == std::string::npos ? peer : peer.substr(0, colon);
}
} // namespace

void grpcServer::notifySensorsUpdated()
{
    std::function<void()> cb;
    {
        std::lock_guard<std::mutex> lock(muSensorsUpdatedCb);
        cb = sensors_updated_cb_;
    }

    if(cb)
    {
        try
        {
            cb();
        }
        catch (const std::bad_function_call&)
        {
            // Callback was reset concurrently during shutdown.
        }
    }
}

void grpcServer::setProtosPointers( std::shared_ptr<Controls> controlsPtr,
                                    std::shared_ptr<Sensors> sensorsPtr,
                                    std::shared_ptr<map_service::GetMapResponse> mapPtr)
{
    std::scoped_lock lock(muServer, muMap);
    controls = std::move(controlsPtr);
    sensors = std::move(sensorsPtr);
    telemetry_receipt_ = {};
    telemetry_stream_ = nullptr;
    legacy_batteries_.clear();
    map = std::move(mapPtr);
    ++state_generation_;
    ++map_generation_;
    map_robot_id_.clear();
    map_session_host_.clear();
}

bool grpcServer::mapPeerAllowed(grpc::ServerContext *context) const
{
    if (authenticatedTls(context))
        return !map_robot_id_.empty() && peerMatchesRobot(context, map_robot_id_);
    // Insecure control: no certificate identity to match. Never during a TLS
    // robot's session (mixed fleet: the plaintext port is open to all); during a
    // plaintext session only from its host; with no session bound (map stream
    // opened first, or unary DataExchange telemetry) as before.
    if (insecure_control_) {
        if (map_robot_id_.empty()) return true;
        return !map_session_tls_ && peerHost(context->peer()) == map_session_host_;
    }
    // Keep old insecure fixture coverage, but never let it write a v2 map.
    return map_robot_id_.empty();
}

grpc::Status grpcServer::DataExchange (grpc::ServerContext* context,
                          const Sensors* request, Controls* reply)
{
  if (authenticatedTls(context))
      return grpc::Status(grpc::StatusCode::FAILED_PRECONDITION, "use authenticated data stream");
  std::unique_lock<std::mutex> ul(muServer);
  // Checked under muServer: an authenticated stream sets the flag before it
  // resets the shared state under the same mutex.
  if (authenticated_stream_active_)
      return grpc::Status(grpc::StatusCode::FAILED_PRECONDITION, "use authenticated data stream");
  if (context->IsCancelled())
      return grpc::Status(grpc::StatusCode::CANCELLED, "client disconnected");
  if (!sensors || !controls)
      return grpc::Status(grpc::StatusCode::FAILED_PRECONDITION, "transport state unavailable");
  *sensors = *request;
  sensors->clear_chat();  // robot chat only over the authenticated stream
  telemetry_receipt_ = {std::chrono::steady_clock::now(), context->peer(), false};
  telemetry_stream_ = nullptr;
  legacy_batteries_.record(telemetry_receipt_, *sensors, nullptr);
  *reply = *controls;
  // The generic Controls exchange is not an authenticated v2 velocity path.
  reply->mutable_basecontrol()->set_linearvelocity(0.0);
  reply->mutable_basecontrol()->set_angularvelocity(0.0);
  reply->clear_velocity_command();
  reply->clear_request_velocity_lease();
  reply->clear_navcontrol();
  reply->clear_speech();
  reply->clear_chat();
  reply->clear_audio();
  reply->clear_zone_rename();
  reply->clear_wheelmotors();
  reply->mutable_handmotors()->set_leftpower(0);
  reply->mutable_handmotors()->set_rightpower(0);
  ul.unlock();
  notifySensorsUpdated();

  return grpc::Status::OK;
}

grpc::Status grpcServer::DataStreamExchange ([[maybe_unused]] grpc::ServerContext* context,
                                grpc::ServerReaderWriter<Controls, Sensors >* stream)
{
    // Network I/O must never hold the mutex also used by the operator UI.
    // Read into a local message; publish a consistent sensor/control snapshot
    // under the lock, then write the response without blocking UI access.
    // Trusted stream: mutual TLS, or plaintext with insecure control enabled
    // (robot without certificates, shown as insecure). Untrusted plaintext
    // streams stay telemetry only.
    const bool tls = authenticatedTls(context);
    const bool authenticated = tls || insecure_control_;
    std::unique_lock<std::mutex> exclusive(authenticated_stream_mutex_, std::defer_lock);
    if (authenticated) {
        if (!exclusive.try_lock())
            return grpc::Status(grpc::StatusCode::RESOURCE_EXHAUSTED, "authenticated robot stream already active");
        authenticated_stream_active_ = true;
    } else if (authenticated_stream_active_) {
        // Insecure fixture/telemetry streams cannot overwrite authenticated state.
        return grpc::Status(grpc::StatusCode::FAILED_PRECONDITION, "authenticated robot stream active");
    }
    // Declared after `exclusive`, so the flag drops before the mutex unlocks.
    auto clear_active = [this, authenticated](void *) {
        if (authenticated) authenticated_stream_active_ = false;
    };
    std::unique_ptr<void, decltype(clear_active)> active_guard(this, clear_active);
    std::uint64_t bound_generation;
    {
        std::scoped_lock lock(muServer, muMap);
        if (!controls || !sensors)
            return grpc::Status(grpc::StatusCode::FAILED_PRECONDITION, "transport state unavailable");
        bound_generation = state_generation_;
        if (authenticated) {
            telemetry_receipt_ = {};
            telemetry_stream_ = nullptr;
            legacy_batteries_.clear();
            sensors->clear_batterystate();
            ++map_generation_;
            map_robot_id_.clear();
            map_session_host_.clear();
            if (map) map->Clear();
            controls->clear_velocity_command();
            controls->clear_request_velocity_lease();
            sensors->clear_velocity_lease();
            sensors->clear_base_state();
            sensors->clear_robot_info();
            sensors->clear_video_stream();
            controls->clear_video_config();
            controls->clear_navcontrol();
            sensors->clear_navcontrolstatus();
            controls->clear_speech();
            controls->clear_chat();
            controls->clear_audio();
            sensors->clear_audio();
            controls->clear_zone_rename();
        }
    }
    // Clear only this stream's state, on every return path including cancellation.
    auto cleanup = [this, authenticated, bound_generation, context](void *) {
        if (!authenticated) {
            bool was_current = false;
            {
                std::lock_guard<std::mutex> lock(muServer);
                if (state_generation_ == bound_generation) {
                    was_current = legacy_batteries_.disconnect(context);
                    if (telemetry_stream_ == context) {
                        telemetry_receipt_ = {};
                        telemetry_stream_ = nullptr;
                        if (sensors) sensors->clear_batterystate();
                        was_current = true;
                    }
                }
            }
            if (was_current) notifySensorsUpdated();
            return;
        }
        {
            std::scoped_lock lock(muServer, muMap);
            if (state_generation_ == bound_generation && controls && sensors) {
                telemetry_receipt_ = {};
                telemetry_stream_ = nullptr;
                sensors->clear_batterystate();
                ++map_generation_;
                map_robot_id_.clear();
                map_session_host_.clear();
                if (map) map->Clear();
                controls->clear_velocity_command();
                controls->clear_request_velocity_lease();
                sensors->clear_velocity_lease();
                sensors->clear_base_state();
                sensors->clear_robot_info();
                sensors->clear_video_stream();
                controls->clear_video_config();
                controls->clear_navcontrol();
                sensors->clear_navcontrolstatus();
                controls->clear_speech();
            controls->clear_chat();
                controls->clear_audio();
                sensors->clear_audio();
                controls->clear_zone_rename();
            }
        }
        notifySensorsUpdated();
    };
    std::unique_ptr<void, decltype(cleanup)> stream_cleanup(this, cleanup);
    const auto stream_started = TeleopIntent::Clock::now();
    bool release_observed = false;
    std::uint64_t velocity_sequence = 0;
    std::string bound_robot_id;
    Sensors incoming;
    while (stream->Read(&incoming))
    {
        const bool first_authenticated_snapshot = authenticated && bound_robot_id.empty();
        if (!authenticated) {
            incoming.clear_navcontrolstatus();
            incoming.clear_chat();
        }
        if (authenticated) {
            if (!incoming.has_robot_info() ||
                (tls && !peerMatchesRobot(context, incoming.robot_info().robot_id())) ||
                (!bound_robot_id.empty() && bound_robot_id != incoming.robot_info().robot_id()))
                return grpc::Status(grpc::StatusCode::PERMISSION_DENIED, "robot certificate identity mismatch");
            bound_robot_id = incoming.robot_info().robot_id();
        }
        Controls outgoing;
        {
            std::lock_guard<std::mutex> lock(muServer);
            // Recheck ownership before each insecure telemetry write, under
            // muServer (see DataExchange).
            if (!authenticated && authenticated_stream_active_)
                return grpc::Status(grpc::StatusCode::FAILED_PRECONDITION, "authenticated robot stream active");
            if (context->IsCancelled())
                return grpc::Status(grpc::StatusCode::CANCELLED, "client disconnected");
            if (!sensors || !controls || state_generation_ != bound_generation)
                return grpc::Status(grpc::StatusCode::FAILED_PRECONDITION, "transport state generation changed");
            if (first_authenticated_snapshot) {
                std::lock_guard<std::mutex> map_lock(muMap);
                ++map_generation_;
                map_robot_id_ = bound_robot_id;
                map_session_tls_ = tls;
                map_session_host_ = peerHost(context->peer());
                if (map) map->Clear();
            }
            *sensors = incoming;
            telemetry_receipt_ = {std::chrono::steady_clock::now(), context->peer(), authenticated, tls};
            telemetry_stream_ = context;
            if (!authenticated) legacy_batteries_.record(telemetry_receipt_, *sensors, context);
            outgoing = *controls;
            if (!authenticated) {
                outgoing.clear_navcontrol();
                outgoing.clear_speech();
                outgoing.clear_chat();
                outgoing.clear_audio();
                outgoing.clear_zone_rename();
            }
            // Never leak stale/unleased motion from any legacy GUI writer.
            outgoing.mutable_basecontrol()->set_linearvelocity(0.0);
            outgoing.mutable_basecontrol()->set_angularvelocity(0.0);
            const auto now = TeleopIntent::Clock::now();
            const auto sample = teleop_intent_.sample_time;
            const bool fresh = sample > stream_started && sample <= now &&
                               now - sample < TeleopIntent::max_age;
            if (!fresh) release_observed = false;
            else if (teleop_intent_.deadman_released) release_observed = true;
            if (!authenticated || !fresh || !release_observed || !incoming.has_robot_info() ||
                !incoming.robot_info().has_base()) {
                outgoing.clear_velocity_command();
                outgoing.clear_request_velocity_lease();
            } else if (outgoing.has_velocity_command()) {
                const auto &cmd = outgoing.velocity_command();
                if (!incoming.has_velocity_lease() || !incoming.velocity_lease().granted() ||
                    cmd.robot_id() != incoming.robot_info().robot_id() ||
                    cmd.robot_id() != incoming.velocity_lease().robot_id() ||
                    cmd.session_id() != incoming.velocity_lease().session_id() ||
                    cmd.lease_id() != incoming.velocity_lease().lease_id()) {
                    outgoing.clear_velocity_command();
                } else {
                    const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(
                        TeleopIntent::max_age - (now - sample)).count();
                    if (remaining <= 0) {
                        outgoing.clear_velocity_command();
                        outgoing.clear_request_velocity_lease();
                        release_observed = false;
                    } else {
                        auto *v = outgoing.mutable_velocity_command()->mutable_velocity();
                        v->set_sequence(++velocity_sequence);
                        v->set_valid_for_ms(static_cast<std::uint32_t>(remaining));
                    }
                }
            }
            outgoing.clear_wheelmotors();
            outgoing.mutable_handmotors()->set_leftpower(0);
            outgoing.mutable_handmotors()->set_rightpower(0);
        }
        notifySensorsUpdated();
        if (!stream->Write(outgoing)) {
            return context->IsCancelled()
                ? grpc::Status(grpc::StatusCode::CANCELLED, "client disconnected")
                : grpc::Status(grpc::StatusCode::UNAVAILABLE, "control stream write failed");
        }
    }
    if (context->IsCancelled())
        return grpc::Status(grpc::StatusCode::CANCELLED, "client disconnected");
    {
        std::lock_guard<std::mutex> lock(muServer);
        if (!controls || !sensors || state_generation_ != bound_generation)
            return grpc::Status(grpc::StatusCode::FAILED_PRECONDITION, "transport state generation changed");
    }
    return grpc::Status::OK;
}

grpc::Status grpcServer::MapStream(grpc::ServerContext *context,
                                   grpc::ServerReaderWriter<map_service::GetMapRequest, map_service::GetMapResponse>* stream)
{
    map_service::GetMapRequest request;
    map_service::GetMapResponse response;
    std::uint64_t bound_map_generation;
    {
        std::lock_guard<std::mutex> lock(muMap);
        if (!map || !mapPeerAllowed(context))
            return grpc::Status(grpc::StatusCode::FAILED_PRECONDITION,
                                "map stream requires the matching active data session");
        bound_map_generation = map_generation_;
    }
    while(true)
    {
      if(!(stream->Read(&response))) {
          if (context->IsCancelled()) return grpc::Status(grpc::StatusCode::CANCELLED, "client disconnected");
          std::lock_guard<std::mutex> lock(muMap);
          return (!map || map_generation_ != bound_map_generation)
              ? grpc::Status(grpc::StatusCode::FAILED_PRECONDITION, "map state generation changed") : grpc::Status::OK;
      }
      {
          std::lock_guard<std::mutex> lock(muMap);
          if (!map || map_generation_ != bound_map_generation)
              return grpc::Status(grpc::StatusCode::FAILED_PRECONDITION, "map state generation changed");
          if (map) {
              // MapStream may carry only OccupancyGrid/map_seq. Preserve
              // independently streamed pose and zones when omitted.
              if (response.has_map() && ((response.map().width() == 0 && response.map().height() == 0 && response.map().data().empty()) ||
                   (response.map().width() > 0 && response.map().height() > 0 &&
                    std::isfinite(response.map().resolution()) && response.map().resolution() > 0.0f &&
                    response.map().data().size() ==
                        static_cast<std::uint64_t>(response.map().width()) * response.map().height()))) {
                  *map->mutable_map() = response.map();
                  map->set_map_seq(response.map_seq());
              }
              if (response.has_robotpose()) {
                  *map->mutable_robotpose() = response.robotpose();
              }
              if (response.has_zone_map()) {
                  *map->mutable_zone_map() = response.zone_map();
                  map->set_zone_seq(response.zone_seq());
              }
          }
      }
      if (!stream->Write(request)) {
          return context->IsCancelled() ? grpc::Status(grpc::StatusCode::CANCELLED, "client disconnected")
                                        : grpc::Status(grpc::StatusCode::UNAVAILABLE, "map/pose/zone stream write failed");
      }
    }

    return context->IsCancelled() ? grpc::Status(grpc::StatusCode::CANCELLED, "client disconnected") : grpc::Status::OK;
}

grpc::Status grpcServer::PoseStream(grpc::ServerContext* context,
                                    grpc::ServerReaderWriter<map_service::PoseRequest, map_service::PoseState>* stream)
{
    map_service::PoseRequest request;
    map_service::PoseState state;

    std::uint64_t bound_map_generation;
    {
        std::lock_guard<std::mutex> lock(muMap);
        if (!map || !mapPeerAllowed(context))
            return grpc::Status(grpc::StatusCode::FAILED_PRECONDITION,
                                "map stream requires the matching active data session");
        bound_map_generation = map_generation_;
    }
    while(true)
    {
      if(!(stream->Read(&state))) {
          if (context->IsCancelled()) return grpc::Status(grpc::StatusCode::CANCELLED, "client disconnected");
          std::lock_guard<std::mutex> lock(muMap);
          return (!map || map_generation_ != bound_map_generation)
              ? grpc::Status(grpc::StatusCode::FAILED_PRECONDITION, "map state generation changed") : grpc::Status::OK;
      }
      {
          std::lock_guard<std::mutex> lock(muMap);
          if (!map || map_generation_ != bound_map_generation)
              return grpc::Status(grpc::StatusCode::FAILED_PRECONDITION, "map state generation changed");
          // A stream without a pose is not an odometry update. In particular,
          // do not replace the last valid pose with protobuf's default origin.
          if (map && state.has_pose()) {
              *map->mutable_robotpose() = state.pose();
          }
          // Nav2 paths arrive only when they changed, always both together.
          // A present plan without points means no active goal (clear).
          if (map && state.has_plan()) {
              *map->mutable_plan() = state.plan();
              if (state.has_local_plan()) *map->mutable_local_plan() = state.local_plan();
              else map->clear_local_plan();
              map->set_plan_seq(state.plan_seq());
          }
      }
      if (!stream->Write(request)) {
          return context->IsCancelled() ? grpc::Status(grpc::StatusCode::CANCELLED, "client disconnected")
                                        : grpc::Status(grpc::StatusCode::UNAVAILABLE, "map/pose/zone stream write failed");
      }
    }

    return context->IsCancelled() ? grpc::Status(grpc::StatusCode::CANCELLED, "client disconnected") : grpc::Status::OK;
}

grpc::Status grpcServer::ZoneStream(grpc::ServerContext* context,
                                    grpc::ServerReaderWriter<map_service::ZoneRequest, map_service::ZoneState>* stream)
{
    map_service::ZoneRequest request;
    map_service::ZoneState state;

    std::uint64_t bound_map_generation;
    {
        std::lock_guard<std::mutex> lock(muMap);
        if (!map || !mapPeerAllowed(context))
            return grpc::Status(grpc::StatusCode::FAILED_PRECONDITION,
                                "map stream requires the matching active data session");
        bound_map_generation = map_generation_;
    }
    while(true)
    {
      if(!(stream->Read(&state))) {
          if (context->IsCancelled()) return grpc::Status(grpc::StatusCode::CANCELLED, "client disconnected");
          std::lock_guard<std::mutex> lock(muMap);
          return (!map || map_generation_ != bound_map_generation)
              ? grpc::Status(grpc::StatusCode::FAILED_PRECONDITION, "map state generation changed") : grpc::Status::OK;
      }
      {
          std::lock_guard<std::mutex> lock(muMap);
          if (!map || map_generation_ != bound_map_generation)
              return grpc::Status(grpc::StatusCode::FAILED_PRECONDITION, "map state generation changed");
          // An absent ZoneMap is not a request to clear the last valid
          // zones. Explicitly present empty ZoneMap still removes all zones.
          if (map && state.has_zone_map()) {
              *map->mutable_zone_map() = state.zone_map();
              map->set_zone_seq(state.zone_seq());
          }
      }
      if (!stream->Write(request)) {
          return context->IsCancelled() ? grpc::Status(grpc::StatusCode::CANCELLED, "client disconnected")
                                        : grpc::Status(grpc::StatusCode::UNAVAILABLE, "map/pose/zone stream write failed");
      }
    }

    return context->IsCancelled() ? grpc::Status(grpc::StatusCode::CANCELLED, "client disconnected") : grpc::Status::OK;
}

// TODO - make async methods
// TODO - add async broadcast message stream exchange
