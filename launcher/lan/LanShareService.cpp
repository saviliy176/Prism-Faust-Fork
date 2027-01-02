// SPDX-License-Identifier: GPL-3.0-only
#include "lan/LanShareService.h"

#include <QAbstractSocket>
#include <QCoreApplication>
#include <QDir>
#include <QHostAddress>
#include <QNetworkInterface>
#include <QSet>
#include <QSettings>

#include <algorithm>

#include "lan/LanInvite.h"
#include "lan/UpnpPortMapper.h"
#include "launch/LaunchTask.h"
#include "launch/LogModel.h"

#ifdef Q_OS_WIN
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shlobj.h>
#endif

namespace FaustLan {

namespace {

struct RankedEndpoint {
    int rank = 99;
    NetworkEndpoint endpoint;
};

bool isVirtualSwitchName(const QString& lowerName)
{
    return lowerName.contains(QStringLiteral("vmware")) || lowerName.contains(QStringLiteral("virtualbox")) ||
           lowerName.contains(QStringLiteral("vbox")) || lowerName.contains(QStringLiteral("hyper-v")) ||
           lowerName.contains(QStringLiteral("vethernet")) || lowerName.contains(QStringLiteral("wsl")) ||
           lowerName.contains(QStringLiteral("docker"));
}

bool isTailscaleIpv6(const QHostAddress& addr)
{
    if (addr.protocol() != QAbstractSocket::IPv6Protocol) {
        return false;
    }
    const Q_IPV6ADDR b = addr.toIPv6Address();
    // Tailscale ULA prefix: fd7a:115c:a1e0::/48
    return b[0] == 0xFDu && b[1] == 0x7Au && b[2] == 0x11u && b[3] == 0x5Cu && b[4] == 0xA1u && b[5] == 0xE0u;
}

}  // namespace

LanShareService::LanShareService(QObject* parent) : QObject(parent), m_upnp(new UpnpPortMapper(this))
{
    connect(m_upnp, &UpnpPortMapper::mapped, this, &LanShareService::onUpnpMapped);
    connect(m_upnp, &UpnpPortMapper::unmapped, this, &LanShareService::onUpnpUnmapped);
    connect(m_upnp, &UpnpPortMapper::failed, this, &LanShareService::onUpnpFailed);
}

LanShareService::~LanShareService()
{
    disconnectTaskWatchers();
    // Do NOT run nested QEventLoop during teardown; callers must call stopHostingSync() explicitly before exit.
}

LanShareService* LanShareService::instance()
{
    static QPointer<LanShareService> s_instance;
    if (!s_instance) {
        s_instance = new LanShareService(QCoreApplication::instance());
    }
    return s_instance.data();
}

void LanShareService::attachLaunchTask(const QString& instanceId,
                                       const QString& instanceName,
                                       const QString& mcVersion,
                                       const QString& loader,
                                       const QString& hostPlayer,
                                       LaunchTask* task)
{
    disconnectTaskWatchersFor(instanceId);
    m_manuallyStoppedIds.remove(instanceId);
    if (!task) {
        return;
    }

    const QPointer<LaunchTask> taskPtr(task);
    m_watchedTasks.insert(instanceId, taskPtr);
    QList<QMetaObject::Connection>& conns = m_taskConnectionsById[instanceId];

    const auto inspectLine = [this, instanceId, instanceName, mcVersion, loader, hostPlayer](const QString& line) {
        if (m_manuallyStoppedIds.contains(instanceId)) {
            return;
        }
        const int port = extractLanPortFromLogLine(line);
        if (port <= 0) {
            return;
        }
        const quint16 lanPort = static_cast<quint16>(port);
        const bool isNew = !m_session.active || m_session.instanceId != instanceId || m_session.lanPort != lanPort;
        if (!isNew) {
            return;
        }
        startHosting(instanceId, instanceName, mcVersion, loader, hostPlayer, lanPort, true);
        emit lanPortDetected(instanceName, lanPort, currentInviteLink());
    };

    conns.append(connect(task, &LaunchTask::logLineAdded, this,
                         [inspectLine](const QString& line, MessageLevel /*level*/) { inspectLine(line); }));

    const auto handleStop = [this, taskPtr, instanceId]() {
        if (m_watchedTasks.value(instanceId).data() == taskPtr.data()) {
            disconnectTaskWatchersFor(instanceId);
        }
        m_manuallyStoppedIds.remove(instanceId);
        if (m_session.active && m_session.instanceId == instanceId) {
            stopHostingInternal(false);
        }
    };

    conns.append(connect(task, &Task::finished, this, handleStop));
    conns.append(connect(task, &Task::aborted, this, handleStop));
}

void LanShareService::startHosting(const QString& instanceId,
                                   const QString& instanceName,
                                   const QString& mcVersion,
                                   const QString& loader,
                                   const QString& hostPlayer,
                                   quint16 lanPort,
                                   bool autoUpnp)
{
    if (lanPort == 0) {
        return;
    }

    m_manuallyStoppedIds.remove(instanceId);
    const bool portChanged = (m_session.lanPort != lanPort);

    m_session.active = true;
    m_session.instanceId = instanceId;
    m_session.instanceName = instanceName;
    m_session.mcVersion = mcVersion;
    m_session.loader = loader;
    m_session.hostPlayer = hostPlayer;
    m_session.lanPort = lanPort;
    if (portChanged) {
        m_session.upnpError.clear();
    }

    ensureDefaultEndpoint();
    emit sessionChanged();

    if (autoUpnp) {
        tryMapUpnp();
    }
}

void LanShareService::stopHosting()
{
    stopHostingInternal(true);
}

void LanShareService::stopHostingInternal(bool manual)
{
    if (manual && !m_session.instanceId.isEmpty()) {
        m_manuallyStoppedIds.insert(m_session.instanceId);
    }

    if (m_upnp && (m_upnp->isMapped() || m_upnp->isBusy())) {
        m_upnp->unmapCurrent();
    }

    const bool wasActive = m_session.active || m_session.upnpMapped || m_session.upnpBusy;
    m_session = ActiveSession{};
    if (wasActive && !QCoreApplication::closingDown()) {
        emit sessionChanged();
    }
}

void LanShareService::stopHostingSync(int timeoutMs)
{
    if (m_upnp && (m_upnp->isMapped() || m_upnp->isBusy())) {
        m_upnp->unmapCurrentSync(timeoutMs);
    }

    const bool wasActive = m_session.active || m_session.upnpMapped || m_session.upnpBusy;
    m_session = ActiveSession{};
    if (wasActive && !QCoreApplication::closingDown()) {
        emit sessionChanged();
    }
}

void LanShareService::tryMapUpnp()
{
    if (!m_session.active || m_session.lanPort == 0 || !m_upnp) {
        return;
    }

    m_session.upnpBusy = true;
    m_session.upnpError.clear();
    emit sessionChanged();
    emit upnpStatusChanged(false, QStringLiteral("Searching for UPnP router..."));

    const QString desc = m_session.instanceName.trimmed().isEmpty()
                             ? QStringLiteral("Prism Fork by Faust LAN")
                             : QStringLiteral("Faust LAN: %1").arg(m_session.instanceName.trimmed());
    m_upnp->discoverAndMap(m_session.lanPort, desc);
}

void LanShareService::setSelectedEndpoint(const QString& host, const QString& modeKey)
{
    const QString trimmedHost = host.trimmed();
    const QString trimmedMode = modeKey.trimmed();
    if (m_session.selectedHost == trimmedHost && m_session.selectedMode == trimmedMode) {
        return;
    }
    m_session.selectedHost = trimmedHost;
    m_session.selectedMode = trimmedMode;
    emit sessionChanged();
}

QList<NetworkEndpoint> LanShareService::discoverEndpoints() const
{
    QList<RankedEndpoint> ranked;
    QSet<QString> seenHosts;

    if (m_session.upnpMapped && !m_session.upnpExternalIp.isEmpty()) {
        const QHostAddress extAddr(m_session.upnpExternalIp);
        const bool cgnat = isPrivateOrCgnatIpv4(extAddr);
        NetworkEndpoint ep;
        ep.host = m_session.upnpExternalIp;
        ep.label = QStringLiteral("UPnP External IPv4");
        ep.modeKey = QStringLiteral("upnp");
        ep.detail = cgnat ? QStringLiteral("Double NAT / CGNAT detected") : QStringLiteral("Direct internet (UPnP mapped)");
        ep.internetReachable = !cgnat;
        ep.cgnatWarning = cgnat;
        ranked.append({ 0, ep });
        seenHosts.insert(ep.host);
    }

    const auto interfaces = QNetworkInterface::allInterfaces();
    for (const QNetworkInterface& iface : interfaces) {
        const auto flags = iface.flags();
        if (!flags.testFlag(QNetworkInterface::IsUp) || !flags.testFlag(QNetworkInterface::IsRunning) ||
            flags.testFlag(QNetworkInterface::IsLoopBack)) {
            continue;
        }

        const QString displayName = iface.humanReadableName().isEmpty() ? iface.name() : iface.humanReadableName();
        const QString lowerName = displayName.toLower() + QLatin1Char(' ') + iface.name().toLower();
        const bool isVirtSwitch = isVirtualSwitchName(lowerName);

        for (const QNetworkAddressEntry& entry : iface.addressEntries()) {
            const QHostAddress addr = entry.ip();
            if (addr.isNull() || addr.isLoopback() || addr.isLinkLocal() || addr.isMulticast()) {
                continue;
            }

            const bool tailscaleV6 = (addr.protocol() == QAbstractSocket::IPv6Protocol) && isTailscaleIpv6(addr);
            if (addr.protocol() == QAbstractSocket::IPv6Protocol && !isGlobalIpv6(addr) && !tailscaleV6) {
                continue;
            }

            const QString hostStr = addr.toString();
            if (hostStr.isEmpty() || seenHosts.contains(hostStr)) {
                continue;
            }

            const QString label = classifyInterfaceLabel(displayName, addr);
            NetworkEndpoint ep;
            ep.host = hostStr;
            ep.label = label;
            int rank = 7;

            if (tailscaleV6) {
                ep.label = QStringLiteral("Tailscale IPv6");
                ep.modeKey = QStringLiteral("vpn");
                ep.detail = QStringLiteral("Virtual LAN (Tailscale IPv6)");
                rank = 3;
            } else if (label == QStringLiteral("Global IPv6")) {
                ep.modeKey = QStringLiteral("ipv6");
                ep.detail = QStringLiteral("Direct internet (IPv6)");
                ep.internetReachable = true;
                rank = 1;
            } else if (label == QStringLiteral("Radmin VPN")) {
                ep.modeKey = QStringLiteral("vpn");
                ep.detail = QStringLiteral("Virtual LAN (%1)").arg(displayName);
                rank = 2;
            } else if (label == QStringLiteral("Tailscale")) {
                ep.modeKey = QStringLiteral("vpn");
                ep.detail = QStringLiteral("Virtual LAN (Tailscale)");
                ep.cgnatWarning = false;
                rank = 3;
            } else if (label == QStringLiteral("CGNAT")) {
                ep.modeKey = QStringLiteral("lan");
                ep.detail = QStringLiteral("Carrier-grade NAT (100.64/10) (%1)").arg(displayName);
                ep.cgnatWarning = true;
                rank = 7;
            } else if (label == QStringLiteral("ZeroTier")) {
                ep.modeKey = QStringLiteral("vpn");
                ep.detail = QStringLiteral("Virtual LAN (ZeroTier)");
                rank = 4;
            } else if (label == QStringLiteral("Hamachi")) {
                ep.modeKey = QStringLiteral("vpn");
                ep.detail = QStringLiteral("Virtual LAN (Hamachi)");
                rank = 5;
            } else if (label == QStringLiteral("Public IPv4")) {
                ep.modeKey = QStringLiteral("upnp");
                ep.detail = QStringLiteral("Public IPv4 (%1)").arg(displayName);
                ep.internetReachable = true;
                rank = 6;
            } else {
                ep.modeKey = QStringLiteral("lan");
                ep.detail = isVirtSwitch ? QStringLiteral("Virtual adapter (%1)").arg(displayName)
                                         : QStringLiteral("Same Wi-Fi / LAN (%1)").arg(displayName);
                rank = isVirtSwitch ? 8 : 7;
            }

            ranked.append({ rank, ep });
            seenHosts.insert(hostStr);
        }
    }

    std::stable_sort(ranked.begin(), ranked.end(), [](const RankedEndpoint& a, const RankedEndpoint& b) {
        if (a.rank != b.rank) {
            return a.rank < b.rank;
        }
        return a.endpoint.host < b.endpoint.host;
    });

    QList<NetworkEndpoint> result;
    result.reserve(ranked.size());
    for (const RankedEndpoint& item : ranked) {
        result.append(item.endpoint);
    }
    return result;
}

ActiveSession LanShareService::session() const
{
    return m_session;
}

QString LanShareService::currentInviteLink() const
{
    if (!m_session.active || m_session.lanPort == 0 || m_session.selectedHost.isEmpty()) {
        return {};
    }

    InviteInfo info;
    info.valid = true;
    info.version = 1;
    info.host = m_session.selectedHost;
    info.port = m_session.lanPort;
    info.mcVersion = m_session.mcVersion;
    info.loader = m_session.loader;
    info.instanceName = m_session.instanceName;
    info.hostPlayer = m_session.hostPlayer;
    info.mode = m_session.selectedMode;
    return encodeInvite(info);
}

QString LanShareService::currentHostPort() const
{
    if (!m_session.active || m_session.lanPort == 0 || m_session.selectedHost.isEmpty()) {
        return {};
    }

    InviteInfo info;
    info.valid = true;
    info.host = m_session.selectedHost;
    info.port = m_session.lanPort;
    return info.hostPortString();
}

bool LanShareService::isProtocolRegistered()
{
#ifdef Q_OS_WIN
    const QString exePath = QDir::toNativeSeparators(QCoreApplication::applicationFilePath());
    if (exePath.isEmpty()) {
        return false;
    }
    QSettings reg(QStringLiteral("HKEY_CURRENT_USER\\Software\\Classes\\faust"), QSettings::NativeFormat);
    if (!reg.contains(QStringLiteral("URL Protocol"))) {
        return false;
    }
    const QString command = reg.value(QStringLiteral("shell/open/command/Default")).toString().trimmed();
    const QString expectedPrefix = QStringLiteral("\"%1\"").arg(exePath);
    return command.startsWith(expectedPrefix, Qt::CaseInsensitive);
#else
    return false;
#endif
}

bool LanShareService::registerProtocolHandler(QString* outError)
{
#ifdef Q_OS_WIN
    const QString exePath = QDir::toNativeSeparators(QCoreApplication::applicationFilePath());
    if (exePath.isEmpty()) {
        if (outError != nullptr) {
            *outError = QStringLiteral("Application executable path is empty");
        }
        return false;
    }

    QSettings reg(QStringLiteral("HKEY_CURRENT_USER\\Software\\Classes\\faust"), QSettings::NativeFormat);
    reg.setValue(QStringLiteral("Default"), QStringLiteral("URL:Prism Fork by Faust LAN Invite"));
    reg.setValue(QStringLiteral("URL Protocol"), QStringLiteral(""));
    reg.setValue(QStringLiteral("DefaultIcon/Default"), QStringLiteral("\"%1\",0").arg(exePath));
    reg.setValue(QStringLiteral("shell/open/command/Default"), QStringLiteral("\"%1\" \"%2\"").arg(exePath, QStringLiteral("%1")));
    reg.sync();

    if (reg.status() != QSettings::NoError) {
        if (outError != nullptr) {
            *outError = QStringLiteral("Failed to write HKCU\\Software\\Classes\\faust registry key");
        }
        return false;
    }

    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
    return true;
#else
    if (outError != nullptr) {
        *outError = QStringLiteral("Protocol registration is only supported on Windows");
    }
    return false;
#endif
}

void LanShareService::disconnectTaskWatchersFor(const QString& instanceId)
{
    const auto conns = m_taskConnectionsById.take(instanceId);
    for (const QMetaObject::Connection& conn : conns) {
        QObject::disconnect(conn);
    }
    m_watchedTasks.remove(instanceId);
}

void LanShareService::disconnectTaskWatchers()
{
    for (const auto& conns : std::as_const(m_taskConnectionsById)) {
        for (const QMetaObject::Connection& conn : conns) {
            QObject::disconnect(conn);
        }
    }
    m_taskConnectionsById.clear();
    m_watchedTasks.clear();
}

void LanShareService::ensureDefaultEndpoint()
{
    const QList<NetworkEndpoint> endpoints = discoverEndpoints();
    if (endpoints.isEmpty()) {
        return;
    }

    if (!m_session.selectedHost.isEmpty()) {
        for (const NetworkEndpoint& ep : endpoints) {
            if (ep.host == m_session.selectedHost) {
                if (m_session.selectedMode.isEmpty()) {
                    m_session.selectedMode = ep.modeKey;
                }
                return;
            }
        }
    }

    m_session.selectedHost = endpoints.first().host;
    m_session.selectedMode = endpoints.first().modeKey;
}

void LanShareService::onUpnpMapped(const QString& externalIp, quint16 port)
{
    if (!m_session.active) {
        return;
    }

    m_session.upnpBusy = false;
    m_session.upnpMapped = true;
    m_session.upnpExternalIp = externalIp;
    m_session.upnpError.clear();

    const QHostAddress extAddr(externalIp);
    const bool cgnat = isPrivateOrCgnatIpv4(extAddr);
    if (!cgnat) {
        m_session.selectedHost = externalIp;
        m_session.selectedMode = QStringLiteral("upnp");
    } else if (m_session.selectedHost.isEmpty()) {
        ensureDefaultEndpoint();
    }
    const QString detail = cgnat ? QStringLiteral("Mapped %1:%2 (CGNAT / double NAT warning)").arg(externalIp).arg(port)
                                 : QStringLiteral("Mapped %1:%2").arg(externalIp).arg(port);

    emit upnpStatusChanged(true, detail);
    emit sessionChanged();
}

void LanShareService::onUpnpUnmapped()
{
    m_session.upnpBusy = false;
    m_session.upnpMapped = false;
    m_session.upnpExternalIp.clear();
    ensureDefaultEndpoint();
    emit upnpStatusChanged(false, QStringLiteral("UPnP mapping removed"));
    emit sessionChanged();
}

void LanShareService::onUpnpFailed(const QString& reason)
{
    if (!m_session.active) {
        return;
    }

    m_session.upnpBusy = false;
    m_session.upnpMapped = false;
    m_session.upnpExternalIp.clear();
    m_session.upnpError = reason;
    ensureDefaultEndpoint();

    emit upnpStatusChanged(false, reason);
    emit sessionChanged();
}

}  // namespace FaustLan
