// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QHash>
#include <QList>
#include <QMetaObject>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QString>

class LaunchTask;

namespace FaustLan {

class UpnpPortMapper;

struct NetworkEndpoint {
    QString host;          // IP address
    QString label;         // e.g. "UPnP External IPv4", "Global IPv6", "Radmin VPN", "Tailscale", "Local LAN"
    QString modeKey;       // "upnp", "ipv6", "vpn", "lan"
    QString detail;        // e.g. "Direct internet", "Virtual LAN", "Same Wi-Fi / LAN"
    bool internetReachable = false;
    bool cgnatWarning = false;
};

struct ActiveSession {
    bool active = false;
    QString instanceId;
    QString instanceName;
    QString mcVersion;
    QString loader;
    QString hostPlayer;
    quint16 lanPort = 0;
    QString selectedHost;
    QString selectedMode;
    bool upnpMapped = false;
    bool upnpBusy = false;
    QString upnpExternalIp;
    QString upnpError;
};

class LanShareService : public QObject {
    Q_OBJECT
   public:
    explicit LanShareService(QObject* parent = nullptr);
    ~LanShareService() override;

    static LanShareService* instance();

    void attachLaunchTask(const QString& instanceId,
                          const QString& instanceName,
                          const QString& mcVersion,
                          const QString& loader,
                          const QString& hostPlayer,
                          LaunchTask* task);

    void startHosting(const QString& instanceId,
                      const QString& instanceName,
                      const QString& mcVersion,
                      const QString& loader,
                      const QString& hostPlayer,
                      quint16 lanPort,
                      bool autoUpnp = true);
    void stopHosting();
    void stopHostingSync(int timeoutMs = 600);
    void tryMapUpnp();
    void setSelectedEndpoint(const QString& host, const QString& modeKey);

    QList<NetworkEndpoint> discoverEndpoints() const;
    ActiveSession session() const;
    QString currentInviteLink() const;
    QString currentHostPort() const;

    static bool isProtocolRegistered();
    static bool registerProtocolHandler(QString* outError = nullptr);

   signals:
    void sessionChanged();
    void lanPortDetected(const QString& instanceName, quint16 port, const QString& inviteLink);
    void upnpStatusChanged(bool mapped, const QString& detail);

   private:
    void stopHostingInternal(bool manual);
    void disconnectTaskWatchers();
    void disconnectTaskWatchersFor(const QString& instanceId);
    void ensureDefaultEndpoint();
    void onUpnpMapped(const QString& externalIp, quint16 port);
    void onUpnpUnmapped();
    void onUpnpFailed(const QString& reason);

    UpnpPortMapper* m_upnp = nullptr;
    ActiveSession m_session;
    QHash<QString, QPointer<LaunchTask>> m_watchedTasks;
    QHash<QString, QList<QMetaObject::Connection>> m_taskConnectionsById;
    QSet<QString> m_manuallyStoppedIds;
};

}  // namespace FaustLan
