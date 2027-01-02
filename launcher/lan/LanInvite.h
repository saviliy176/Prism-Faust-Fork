// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QHostAddress>
#include <QString>

namespace FaustLan {

struct InviteInfo {
    bool valid = false;
    int version = 1;
    QString host;          // IPv4, IPv6 (without brackets), or domain
    quint16 port = 0;      // 1..65535
    QString mcVersion;     // optional e.g. "1.21.4"
    QString loader;        // optional e.g. "Fabric"
    QString instanceName;  // optional
    QString hostPlayer;    // optional
    QString mode;          // optional e.g. "upnp", "ipv6", "vpn", "lan"

    QString hostPortString() const;  // brackets IPv6: "[addr]:port" else "addr:port"
    bool isJoinable() const { return valid && !host.isEmpty() && port > 0; }
};

QString encodeInvite(const InviteInfo& info);
InviteInfo parseInvite(const QString& input);
int extractLanPortFromLogLine(const QString& line);
bool isPrivateOrCgnatIpv4(const QHostAddress& addr);
bool isGlobalIpv6(const QHostAddress& addr);
QString classifyInterfaceLabel(const QString& ifaceName, const QHostAddress& addr);

}  // namespace FaustLan
