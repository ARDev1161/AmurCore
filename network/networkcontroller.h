#ifndef NETWORKCONTROLLER_H
#define NETWORKCONTROLLER_H

#include <vector>
#include <iostream>
#include <thread>

#include <QObject>
#include <QtNetwork>
#include <QTimer>

#include "robotentry.h"

#include "client.h"
#include "networkfactory.h"
#include "server.h"

QT_BEGIN_NAMESPACE
class QUdpSocket;
QT_END_NAMESPACE

class NetworkController : public QObject
{
    Q_OBJECT

    std::shared_ptr<Controls> controls;
    std::shared_ptr<Sensors> sensors;
    std::shared_ptr<map_service::GetMapResponse> map;

    std::shared_ptr<grpcServer> serverPtr;
    /// Running gRPC server; shut down in the destructor before serverPtr (its
    /// registered service) goes away, so no handler thread outlives it.
    std::unique_ptr<grpc::Server> server_;
    std::shared_ptr<grpcClient> clientPtr;

    int messageNo = 1;

    // Broadcast arping section
    QUdpSocket *udpSocket = nullptr;
    QList< std::shared_ptr<RobotEntry> > robots;
    /// gRPC port announced to robots in discovery replies ("OK:<port>")
    int grpcPort_ = 0;
    int insecurePort_ = 0;
    QMap<quint16, QUdpSocket*> clientSockets;
public:
    NetworkController(std::shared_ptr<Controls> controlsPtr,
                      std::shared_ptr<Sensors> sensorsPtr,
                      std::shared_ptr<map_service::GetMapResponse> mapPtr);

    ~NetworkController();

    int runClient(std::string &server_address); // Server address & port for client
    int runServer(std::string &address_mask,
                  std::shared_ptr<grpc::ServerCredentials> credentials = grpc::InsecureServerCredentials()); // Address mask & port for server
    /// One server on several ports (e.g. mutual TLS on 7777 and plaintext on 7778): robots with
    /// and without certificates in one fleet.
    using Listener = std::pair<std::string, std::shared_ptr<grpc::ServerCredentials>>;
    int runServer(const std::vector<Listener> &listeners);
    /// Port of the plaintext listener while a TLS one is the main port (0 = none): robots that
    /// announce "insecure" are answered with it.
    void setInsecurePort(int port) { insecurePort_ = port; }

    int runArpingService(int arpPort, int gRPCPort, QString &arpHeader);

    /**
     * @brief Invites a robot by address: sends the discovery reply "OK:<grpc port>"
     * directly to it, as if it had answered the robot's announcement.
     *
     * Reaches robots whose broadcast announcements do not arrive (VPN, other
     * subnet). The robot connects only while it is still looking for an operator.
     *
     * @param host Robot IP address or host name.
     * @param robotPort UDP port the robot listens on for replies (rc_agent network.arping_port).
     * @param error Filled with a reason when false is returned.
     * @return true if the reply was sent.
     */
    bool inviteRobot(const QString &host, quint16 robotPort, QString *error = nullptr);
    QList< std::shared_ptr<RobotEntry> > getRobots() const;

    std::shared_ptr<grpcClient>& getClientInstance() {
        return clientPtr;
    }

    std::shared_ptr<grpcServer>& getServerInstance() {
        return serverPtr;
    }

signals:
    void sensorsUpdated();
    void mapUpdated();
};

#endif // NETWORKCONTROLLER_H
