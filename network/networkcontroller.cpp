#include "networkcontroller.h"

NetworkController::NetworkController(std::shared_ptr<Controls> controlsPtr,
                                     std::shared_ptr<Sensors> sensorsPtr,
                                     std::shared_ptr<map_service::GetMapResponse> mapPtr)  // TODO - add robot id & &<vector> of robots id
    : controls(controlsPtr),
      sensors(sensorsPtr),
      map(mapPtr)
{
    udpSocket = new QUdpSocket(this);
    serverPtr = NetworkFactory::createServer();
}

NetworkController::~NetworkController()
{
    if (serverPtr) {
        serverPtr->setSensorsUpdatedCallback({});
    }
    // Handler threads use serverPtr and emit on this object: stop them before
    // either goes away. Streams still open after the deadline are cancelled.
    if (server_) {
        server_->Shutdown(std::chrono::system_clock::now() + std::chrono::seconds(1));
        server_.reset();
    }

    // Clear list of robots
    robots.clear();
}

int NetworkController::runClient(std::string &server_address) // TODO - send const &<vector> of robots id
{
    // Instantiate the client. It requires a channel, out of which the actual RPCs
    // are created. This channel models a connection to an endpoint specified by
    // the argument "--target=" which is the only expected argument.
    // We indicate that the channel isn't authenticated (use of
    // InsecureChannelCredentials()).

    clientPtr = NetworkFactory::createClient(server_address, controls, sensors, map);

    QObject::connect(clientPtr.get(), &grpcClient::sensorsUpdated, this, &NetworkController::sensorsUpdated);
    QObject::connect(clientPtr.get(), &grpcClient::mapUpdated, this, &NetworkController::mapUpdated);

    // The detached thread owns its own reference: it must not touch this
    // controller, which may be destroyed first.
    std::thread thr([client = clientPtr]()
     {
        const grpc::Status status = client->DataStreamExchange();
        std::cout << "State is OK?: " << status.ok() << std::endl;
     }
    );
    thr.detach();

    return 0;
}

int NetworkController::runServer(std::string &address_mask,
                                 std::shared_ptr<grpc::ServerCredentials> credentials)
{
    return runServer(std::vector<Listener>{{address_mask, std::move(credentials)}});
}

int NetworkController::runServer(const std::vector<Listener> &listeners)
{
    if (listeners.empty()) return -1;
    for (const auto &l : listeners)
        if (!l.second) return -1;
    if (server_) return -1;  // one server per controller

    grpc::EnableDefaultHealthCheckService(true);
    grpc::reflection::InitProtoReflectionServerBuilderPlugin();

    // Send protos pointers to server
    serverPtr->setProtosPointers(controls, sensors, map);
    serverPtr->setSensorsUpdatedCallback([this]() { emit sensorsUpdated(); });

    grpc::ServerBuilder builder;
    for (const auto &l : listeners)
        builder.AddListeningPort(l.first, l.second);
    // Detect a robot that vanished without closing TCP (Wi-Fi loss, power
    // cut): without pings its stream blocks in Read for hours and keeps the
    // exclusive authenticated slot, so the reconnecting robot is refused.
    builder.AddChannelArgument(GRPC_ARG_KEEPALIVE_TIME_MS, 10000);
    builder.AddChannelArgument(GRPC_ARG_KEEPALIVE_TIMEOUT_MS, 5000);
    builder.AddChannelArgument(GRPC_ARG_KEEPALIVE_PERMIT_WITHOUT_CALLS, 1);
    // Accept the robots' own keepalive pings (rc_agent pings every 10 s).
    builder.AddChannelArgument(GRPC_ARG_HTTP2_MIN_RECV_PING_INTERVAL_WITHOUT_DATA_MS, 5000);
    builder.AddChannelArgument(GRPC_ARG_HTTP2_MAX_PING_STRIKES, 0);

    // Register "service" as the instance through which we'll communicate with
    // clients. In this case it corresponds to an *synchronous* service.
    builder.RegisterService(serverPtr.get());

    // BuildAndStart does not block: the synchronous server runs its own
    // threads until Shutdown() in the destructor.
    server_ = builder.BuildAndStart();
    if (!server_) {
        std::cerr << "Cannot start configured gRPC server" << std::endl;
        return -1;
    }
    for (const auto &l : listeners)
        std::cout << "Server listening on " << l.first << std::endl;

    return 0;
}

int NetworkController::runArpingService(int arpPort, int gRPCPort, QString &arpHeader)
{
    grpcPort_ = gRPCPort;
    udpSocket->bind(QHostAddress::AnyIPv4, arpPort);

    QObject::connect(udpSocket, &QUdpSocket::readyRead, [&, gRPCPort](){
        while (udpSocket->hasPendingDatagrams()) {
            QByteArray datagram;
            datagram.resize(udpSocket->pendingDatagramSize());

            QHostAddress senderAddress;
            quint16 senderBCastPort;
            udpSocket->readDatagram(datagram.data(), datagram.size(), &senderAddress, &senderBCastPort);

            // Split message by separator
            QString message = QString::fromUtf8(datagram);
            QStringList parsed = message.split(u':');

            // Process message if it have preambula - "AMUR:"
            if(parsed.empty())
                continue;

            if(arpHeader == parsed.at(0)){
                qDebug() << "Received arping message: " << message << " from " << senderAddress.toString() << ":" << senderBCastPort;

                QString machineID;
                if(parsed.size() > 1)
                    machineID = parsed.at(1);

                int arpingPort = 0;
                if(parsed.size() > 2)
                    arpingPort = parsed.at(2).toInt();

                // "AMUR:<id>:<port>:insecure": robot without TLS certificates
                const bool insecure = parsed.size() > 3 && parsed.at(3) == QLatin1String("insecure");

                // Check if the client is already in the list. The machine ID identifies the
                // robot; its address changes after a reboot (DHCP, another Wi-Fi network),
                // and a second entry for the same robot left the UI and the data on the
                // stale address.
                std::shared_ptr<RobotEntry> robot;
                if (!machineID.isEmpty()) {
                    for (int i = 0; i < robots.size(); ++i) {
                        if (robots[i]->machineID() == machineID) {
                            robot = robots[i];
                            break;
                        }
                    }
                }
                if (!robot) {
                    for (int i = 0; i < robots.size(); ++i) {
                        if (robots[i]->address() == senderAddress) {
                            robot = robots[i];
                            break;
                        }
                    }
                }
                if (robot && robot->address() != senderAddress) {
                    qInfo() << "Robot" << machineID << "moved from" << robot->address().toString()
                            << "to" << senderAddress.toString();
                    robot->setAddress(senderAddress);
                    robot->setPort(arpingPort > 0 ? arpingPort : senderBCastPort);
                }
                // Drop other entries that still claim this machine ID or this address
                // (another robot was there before).
                if (robot) {
                    for (int i = robots.size() - 1; i >= 0; --i) {
                        if (robots[i] != robot &&
                            ((!machineID.isEmpty() && robots[i]->machineID() == machineID) ||
                             robots[i]->address() == senderAddress)) {
                            robots.removeAt(i);
                        }
                    }
                }

                // Add a new client if it not found in list of robots
                if (!robot) {
                    robot = std::make_shared<RobotEntry>(udpSocket, senderAddress, senderBCastPort);
                    robot->setMachineID(machineID);

                    // set custom port for answer if setted
                    if(arpingPort > 0)
                        robot->setPort(arpingPort);

                    robots.append(robot);
                    qDebug() << "Added new client " << senderAddress.toString() << ":" << arpingPort;
                }
                // Only plaintext agents announce themselves (mTLS robots dial the configured
                // operator address directly), so an announcing robot — with or without the
                // ":insecure" tag of newer agents — gets the plaintext listener when there is one.
                robot->setInsecure(insecure || insecurePort_ > 0);
                const int port = insecurePort_ > 0 ? insecurePort_ : gRPCPort;
                QByteArray response = "OK:" + QByteArray::number(port);
                robot->sendData(response);
            }

        }
    });

    std::cout << "" << std::endl;
    return 0;
}

bool NetworkController::inviteRobot(const QString &host, quint16 robotPort, QString *error)
{
    const auto fail = [error](const QString &reason) {
        if (error) *error = reason;
        return false;
    };
    if (!udpSocket || grpcPort_ <= 0)
        return fail(tr("discovery service is not running"));
    if (robotPort == 0)
        return fail(tr("invalid robot port"));

    QHostAddress address;
    if (!address.setAddress(host.trimmed())) {
        const QHostInfo info = QHostInfo::fromName(host.trimmed());
        for (const QHostAddress &candidate : info.addresses()) {
            if (candidate.protocol() == QAbstractSocket::IPv4Protocol) {
                address = candidate;
                break;
            }
        }
        if (address.isNull())
            return fail(tr("cannot resolve %1").arg(host));
    }
    if (address.protocol() != QAbstractSocket::IPv4Protocol)
        return fail(tr("only IPv4 robots are supported"));

    // List the robot even if its broadcast announcements never reach us.
    std::shared_ptr<RobotEntry> robot;
    for (const auto &entry : robots) {
        if (entry->address() == address) {
            robot = entry;
            break;
        }
    }
    if (!robot) {
        robot = std::make_shared<RobotEntry>(udpSocket, address, robotPort);
        robots.append(robot);
    } else {
        robot->setPort(robotPort);
    }

    // Invited robots use discovery, i.e. plaintext: answer with the plaintext listener if any.
    if (insecurePort_ > 0) robot->setInsecure(true);
    QByteArray response = "OK:" + QByteArray::number(insecurePort_ > 0 ? insecurePort_ : grpcPort_);
    if (udpSocket->writeDatagram(response, address, robotPort) != response.size())
        return fail(udpSocket->errorString());
    qDebug() << "Invited robot" << address.toString() << ":" << robotPort;
    return true;
}

QList< std::shared_ptr<RobotEntry> > NetworkController::getRobots() const
{
    return robots;
}
