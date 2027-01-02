// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QByteArray>
#include <QList>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QTimer>
#include <QUdpSocket>
#include <QUrl>

namespace FaustLan {

class UpnpPortMapper : public QObject {
    Q_OBJECT
   public:
    explicit UpnpPortMapper(QObject* parent = nullptr);
    ~UpnpPortMapper() override;

    // Pure parsing helpers exposed for unit testing without a router
    static QUrl parseSsdpLocation(const QByteArray& datagram);
    static QString parseControlUrl(const QByteArray& deviceXml, const QUrl& baseUrl, QString* outServiceType = nullptr);
    static QString parseExternalIpSoap(const QByteArray& soapXml);
    static bool isSoapFault(const QByteArray& soapXml, QString* outError = nullptr);

    void discoverAndMap(quint16 tcpPort, const QString& description = QStringLiteral("Prism Fork by Faust LAN"));
    void unmapCurrent();
    void unmapCurrentSync(int timeoutMs = 600);

    bool isMapped() const;
    quint16 mappedPort() const;
    QString externalIp() const;
    QString lastError() const;
    bool isBusy() const;

   signals:
    void mapped(const QString& externalIp, quint16 port);
    void unmapped();
    void failed(const QString& reason);

   private:
    struct GatewayCandidate {
        QString controlUrl;
        QString serviceType;
    };

    void startDiscovery(quint64 gen);
    void handleSsdpReadyRead(quint64 gen);
    void onDiscoveryTimeout(quint64 gen);
    void fetchDeviceDescription(quint64 gen, const QUrl& location);
    void tryNextCandidate(quint64 gen);
    void queryExternalIp(quint64 gen, const QString& controlUrl, const QString& serviceType);
    void sendAddPortMapping(quint64 gen, const QString& controlUrl, const QString& serviceType, const QString& externalIp);
    void failOperation(quint64 gen, const QString& reason);
    void clearPendingRequests();
    void closeDiscoverySockets();
    void removeReply(QNetworkReply* reply);
    void sendDeletePortMapping(const QString& controlUrl, const QString& serviceType, quint16 port, bool sync, int timeoutMs);
    static QString pickInternalClientIp(const QString& gatewayHost);

    QList<QPointer<QUdpSocket>> m_ssdpSockets;
    QNetworkAccessManager* m_nam = nullptr;
    QTimer* m_discoveryTimer = nullptr;
    QList<QPointer<QNetworkReply>> m_activeReplies;
    QList<QUrl> m_seenLocations;
    QList<GatewayCandidate> m_candidates;
    QList<QString> m_seenCandidates;

    quint64 m_generation = 0;
    bool m_busy = false;
    bool m_mapped = false;
    bool m_probingCandidate = false;
    quint16 m_targetPort = 0;
    quint16 m_mappedPort = 0;
    QString m_description;
    QString m_controlUrl;
    QString m_serviceType;
    QString m_externalIp;
    QString m_lastError;
    QString m_lastCandidateError;
};

}  // namespace FaustLan
