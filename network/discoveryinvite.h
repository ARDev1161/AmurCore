#pragma once

#include <QCoreApplication>
#include <QString>
#include <functional>

namespace DiscoveryInvite {

struct Result {
    bool sent = false;
    QString message;
};

using Sender = std::function<bool(const QString &, quint16, QString *)>;

// A UDP invitation is not proof of a connection. TLS robots initiate their
// authenticated stream separately; never try plaintext as a fallback.
inline Result send(const QString &endpoint, bool authenticated, const Sender &sender)
{
    const auto tr = [](const char *text) { return QCoreApplication::translate("ConnectDialog", text); };
    if (authenticated)
        return {false, tr("TLS mode: start the configured robot; discovery invitations are disabled.")};

    constexpr quint16 defaultRobotPort = 11112;
    const QString text = endpoint.trimmed();
    QString host = text;
    quint16 port = defaultRobotPort;
    const int colon = text.lastIndexOf(u':');
    if (colon > 0 && text.count(u':') == 1) {
        bool ok = false;
        const uint value = text.mid(colon + 1).toUInt(&ok);
        if (!ok || value == 0 || value > 65535)
            return {false, tr("Invalid port in \"%1\"").arg(text)};
        host = text.left(colon);
        port = static_cast<quint16>(value);
    }
    if (host.isEmpty())
        return {false, tr("Enter the robot IP address")};

    QString error;
    if (!sender || !sender(host, port, &error))
        return {false, tr("Cannot invite %1:%2: %3").arg(host).arg(port).arg(error)};
    return {true, tr("Invitation sent to %1:%2. A robot that is looking for an "
                    "operator connects within a few seconds.").arg(host).arg(port)};
}

} // namespace DiscoveryInvite
