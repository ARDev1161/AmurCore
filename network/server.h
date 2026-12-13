#ifndef GSERVER_H
#define GSERVER_H

#include <iostream>
#include <functional>
#include <cstdint>
#include <atomic>
#include <chrono>
#include <string>
#include "telemetry_receipt.h"
#include "teleop_intent.h"

#include <grpcpp/grpcpp.h>
#include <grpcpp/health_check_service_interface.h>
#include <grpcpp/ext/proto_server_reflection_plugin.h>

#include "network/protobuf/robot.grpc.pb.h"

using namespace Robot;

// Logic and data behind the server's behavior.
class grpcServer final : public ClientOnRobot::Service
{
public:
  using TelemetryReceipt = Telemetry::Receipt;

private:
  std::shared_ptr<Controls> controls;
  std::shared_ptr<Sensors> sensors;
  std::shared_ptr<map_service::GetMapResponse> map;

  std::mutex muServer;
  TeleopIntent teleop_intent_;
  Telemetry::LegacyBatteryCache legacy_batteries_; // Protected by muServer.
  TelemetryReceipt telemetry_receipt_; // Protected by muServer alongside Sensors.
  const grpc::ServerContext *telemetry_stream_ = nullptr; // Compared only; never dereferenced.
  std::mutex authenticated_stream_mutex_; // V1: one authenticated data stream at a time.
  // True while an authenticated stream holds authenticated_stream_mutex_.
  // Untrusted streams read this flag instead of probing the mutex with
  // try_lock: two such probes could fail each other spuriously.
  std::atomic<bool> authenticated_stream_active_{false};
  // Plaintext server whose robots have no certificates: their stream is
  // trusted like a TLS one (navigation, velocity) but has no peer identity.
  std::atomic<bool> insecure_control_{false};
  std::uint64_t state_generation_ = 0; // Rebinding invalidates in-flight streams.
  std::mutex muMap;
  std::uint64_t map_generation_ = 0; // Reject auxiliary streams from an old data session.
  std::string map_robot_id_; // Protected by muMap; identity established by the data stream.
  bool map_session_tls_ = false; // Protected by muMap; how the data session authenticated.
  std::string map_session_host_; // Protected by muMap; peer host of the data session.
  bool mapPeerAllowed(grpc::ServerContext *context) const; // Caller holds muMap.
  std::mutex muSensorsUpdatedCb;
  std::function<void()> sensors_updated_cb_;

  void notifySensorsUpdated();

  grpc::Status DataExchange([[maybe_unused]] grpc::ServerContext* context,
                            const Sensors* request, Controls* reply) override;

  grpc::Status DataStreamExchange([[maybe_unused]] grpc::ServerContext* context,
                                  grpc::ServerReaderWriter<Controls, Sensors>* stream) override;

  grpc::Status MapStream([[maybe_unused]] grpc::ServerContext* context,
                            grpc::ServerReaderWriter<map_service::GetMapRequest, map_service::GetMapResponse>* stream) override;
  grpc::Status PoseStream([[maybe_unused]] grpc::ServerContext* context,
                          grpc::ServerReaderWriter<map_service::PoseRequest, map_service::PoseState>* stream) override;
  grpc::Status ZoneStream([[maybe_unused]] grpc::ServerContext* context,
                          grpc::ServerReaderWriter<map_service::ZoneRequest, map_service::ZoneState>* stream) override;

public:
    // Only for a plaintext server: robot streams may carry navigation and
    // velocity without TLS. The operator UI must show the session as insecure.
    void setInsecureControl(bool insecure) { insecure_control_ = insecure; }
    bool insecureControl() const { return insecure_control_; }
    void setProtosPointers(std::shared_ptr<Controls> controlsPtr,
                           std::shared_ptr<Sensors> sensorsPtr,
                           std::shared_ptr<map_service::GetMapResponse> mapPtr);
    void setSensorsUpdatedCallback(std::function<void()> cb)
    {
        std::lock_guard<std::mutex> lock(muSensorsUpdatedCb);
        sensors_updated_cb_ = std::move(cb);
    }
    int checkConn();

    std::mutex& getMutex() { return muServer; }
    const TelemetryReceipt &telemetryReceiptLocked() const { return telemetry_receipt_; }
    const Telemetry::BatterySnapshot *legacyBatteryLocked(const std::string &address) const
    { return legacy_batteries_.find(address); }
    TeleopIntent& getTeleopIntent() { return teleop_intent_; }
    std::mutex& getMapMutex() { return muMap; }
};

#endif // GSERVER_H
