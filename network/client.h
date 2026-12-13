#ifndef GCLIENT_H
#define GCLIENT_H

#include <atomic>
#include <iostream>
#include <thread>
#include <chrono>

#include <grpcpp/grpcpp.h>

#include "network/protobuf/robot.grpc.pb.h"
#include <QObject>

using namespace Robot;

class grpcClient : public QObject
{
    Q_OBJECT
    std::unique_ptr<ServerOnRobot::Stub> stub_;
    std::shared_ptr<grpc::Channel> clientChannel;

    std::shared_ptr<Controls> controls;
    std::shared_ptr<Sensors> sensors;
    std::shared_ptr<map_service::GetMapResponse> map;

    std::atomic<bool> stoppedStream{true};

    std::mutex muClient;
    std::mutex muMap;

 public:
    grpcClient(std::shared_ptr<grpc::Channel> channel,
               std::shared_ptr<Controls> controlsPtr,
               std::shared_ptr<Sensors> sensorsPtr,
               std::shared_ptr<map_service::GetMapResponse> mapPtr);

    grpc::Status DataExchange();
    grpc::Status DataStreamExchange();
    grpc::Status MapStream();
    void stopStream();

    std::mutex& getMutex() { return muClient; }
    std::mutex& getMapMutex() { return muMap; }

 signals:
    void sensorsUpdated();
    void mapUpdated();
};

#endif // GCLIENT_H
