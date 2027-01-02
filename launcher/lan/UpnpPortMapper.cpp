// SPDX-License-Identifier: GPL-3.0-only
#include "lan/UpnpPortMapper.h"

#include <QAbstractSocket>
#include <QCoreApplication>
#include <QEventLoop>
#include <QHostAddress>
#include <QNetworkInterface>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QXmlStreamReader>

#include "lan/LanInvite.h"

namespace FaustLan {

namespace {

constexpr quint16 kSsdpPort = 1900;
constexpr int kDiscoveryTimeoutMs = 2500;
constexpr int kTransferTimeoutMs = 5000;
constexpr int kLeaseDurationSeconds = 3600;

QString xmlEscape(const QString& text)
{
    QString out;
    out.reserve(text.size() + 16);
    for (const QChar ch : text) {
        switch (ch.unicode()) {
            case '&':
                out.append(QStringLiteral("&amp;"));
                break;
            case '<':
                out.append(QStringLiteral("&lt;"));
                break;
            case '>':
                out.append(QStringLiteral("&gt;"));
                break;
            case '"':
                out.append(QStringLiteral("&quot;"));
                break;
            case '\'':
                out.append(QStringLiteral("&apos;"));
                break;
            default:
                out.append(ch);
                break;
        }
    }
    return out;
}

QByteArray buildMSearchDatagram(const char* searchTarget)
{
    return QByteArray(
               "M-SEARCH * HTTP/1.1\r\n"
               "HOST: 239.255.255.250:1900\r\n"
               "MAN: \"ssdp:discover\"\r\n"
               "MX: 2\r\n"
               "ST: ") +
           QByteArray(searchTarget) + QByteArray("\r\n\r\n");
}

QByteArray buildSoapEnvelope(const QString& serviceType, const QString& action, const QString& bodyInnerXml)
{
    const QString xml = QStringLiteral(
                            "<?xml version=\"1.0\"?>"
                            "<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" "
                            "s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\">"
                            "<s:Body>"
                            "<u:%1 xmlns:u=\"%2\">%3</u:%1>"
                            "</s:Body>"
                            "</s:Envelope>")
                            .arg(action, xmlEscape(serviceType), bodyInnerXml);
    return xml.toUtf8();
}

bool isValidServiceType(const QString& serviceType)
{
    if (serviceType.isEmpty() || serviceType.contains(QLatin1Char('\r')) || serviceType.contains(QLatin1Char('\n')) ||
        serviceType.contains(QLatin1Char('"'))) {
        return false;
    }
    static const QRegularExpression kServiceTypeRx(QStringLiteral("^urn:[A-Za-z0-9._:-]+\\z"));
    return kServiceTypeRx.match(serviceType).hasMatch();
}

QNetworkRequest makeSoapRequest(const QString& controlUrl, const QString& serviceType, const QString& action, int timeoutMs)
{
    const QUrl url(controlUrl);
    const QString scheme = url.scheme().toLower();
    if (!isValidServiceType(serviceType) || !url.isValid() || url.host().isEmpty() ||
        (scheme != QStringLiteral("http") && scheme != QStringLiteral("https"))) {
        return {};
    }
    QNetworkRequest request{ url };
    request.setHeader(QNetworkRequest::ContentTypeHeader, QByteArray("text/xml; charset=\"utf-8\""));
    request.setRawHeader("SOAPAction", QStringLiteral("\"%1#%2\"").arg(serviceType, action).toUtf8());
    request.setTransferTimeout(timeoutMs);
    return request;
}

bool isVirtualAdapterName(const QString& lowerName)
{
    return lowerName.contains(QStringLiteral("radmin")) || lowerName.contains(QStringLiteral("tailscale")) ||
           lowerName.contains(QStringLiteral("zerotier")) || lowerName.startsWith(QStringLiteral("zt")) ||
           lowerName.contains(QStringLiteral("hamachi")) || lowerName.contains(QStringLiteral("vmware")) ||
           lowerName.contains(QStringLiteral("virtualbox")) || lowerName.contains(QStringLiteral("vbox")) ||
           lowerName.contains(QStringLiteral("hyper-v")) || lowerName.contains(QStringLiteral("vethernet")) ||
           lowerName.contains(QStringLiteral("wsl")) || lowerName.contains(QStringLiteral("docker")) ||
           lowerName.contains(QStringLiteral("loopback"));
}

bool isVpnIpv4(const QHostAddress& addr)
{
    if (addr.protocol() != QAbstractSocket::IPv4Protocol) {
        return false;
    }
    bool ok = false;
    const quint32 ip = addr.toIPv4Address(&ok);
    if (!ok) {
        return false;
    }
    const quint32 a = (ip >> 24) & 0xFFu;
    const quint32 b = (ip >> 16) & 0xFFu;
    return a == 25u || a == 26u || (a == 100u && b >= 64u && b <= 127u);
}

}  // namespace

UpnpPortMapper::UpnpPortMapper(QObject* parent)
    : QObject(parent), m_nam(new QNetworkAccessManager(this)), m_discoveryTimer(new QTimer(this))
{
    m_discoveryTimer->setSingleShot(true);
}

UpnpPortMapper::~UpnpPortMapper()
{
    // Do NOT run nested QEventLoop via unmapCurrentSync() during destructor teardown.
    // Callers must invoke unmapCurrentSync() explicitly before shutdown.
    ++m_generation;
    clearPendingRequests();
    closeDiscoverySockets();
}

QUrl UpnpPortMapper::parseSsdpLocation(const QByteArray& datagram)
{
    if (datagram.isEmpty()) {
        return {};
    }

    const QList<QByteArray> lines = datagram.split('\n');
    for (QByteArray line : lines) {
        line = line.trimmed();
        if (line.size() < 9) {
            continue;
        }
        if (line.left(9).toLower() == "location:") {
            const QString value = QString::fromUtf8(line.mid(9).trimmed());
            const QUrl url(value);
            const QString scheme = url.scheme().toLower();
            if (url.isValid() && !url.host().isEmpty() && (scheme == QStringLiteral("http") || scheme == QStringLiteral("https"))) {
                return url;
            }
        }
    }

    return {};
}

QString UpnpPortMapper::parseControlUrl(const QByteArray& deviceXml, const QUrl& baseUrl, QString* outServiceType)
{
    if (deviceXml.isEmpty()) {
        return {};
    }

    QXmlStreamReader xml(deviceXml);
    QUrl urlBase;
    bool inService = false;
    QString currentServiceType;
    QString currentControlUrl;

    int bestRank = 0;
    QString bestControlUrl;
    QString bestServiceType;

    while (!xml.atEnd()) {
        const auto token = xml.readNext();
        if (token == QXmlStreamReader::StartElement) {
            const QString elem = xml.name().toString().toLower();
            if (elem == QStringLiteral("urlbase")) {
                const QString text = xml.readElementText(QXmlStreamReader::SkipChildElements).trimmed();
                const QUrl candidate(text);
                if (candidate.isValid() && !candidate.host().isEmpty()) {
                    urlBase = candidate;
                }
            } else if (elem == QStringLiteral("service")) {
                inService = true;
                currentServiceType.clear();
                currentControlUrl.clear();
            } else if (inService && elem == QStringLiteral("servicetype")) {
                currentServiceType = xml.readElementText(QXmlStreamReader::SkipChildElements).trimmed();
            } else if (inService && elem == QStringLiteral("controlurl")) {
                currentControlUrl = xml.readElementText(QXmlStreamReader::SkipChildElements).trimmed();
            }
        } else if (token == QXmlStreamReader::EndElement) {
            const QString elem = xml.name().toString().toLower();
            if (inService && elem == QStringLiteral("service")) {
                inService = false;
                const QString lowerType = currentServiceType.toLower();
                int rank = 0;
                if (lowerType.contains(QStringLiteral("wanipconnection"))) {
                    rank = 2;
                } else if (lowerType.contains(QStringLiteral("wanpppconnection"))) {
                    rank = 1;
                }
                if (rank > bestRank && !currentControlUrl.isEmpty() && isValidServiceType(currentServiceType)) {
                    bestRank = rank;
                    bestControlUrl = currentControlUrl;
                    bestServiceType = currentServiceType;
                }
            }
        }
    }

    if (bestRank == 0 || bestControlUrl.isEmpty()) {
        return {};
    }

    const QUrl effectiveBase = urlBase.isValid() ? urlBase : baseUrl;
    const QUrl resolved = effectiveBase.isValid() ? effectiveBase.resolved(QUrl(bestControlUrl)) : QUrl(bestControlUrl);
    const QString scheme = resolved.scheme().toLower();
    if (!resolved.isValid() || resolved.host().isEmpty() || (scheme != QStringLiteral("http") && scheme != QStringLiteral("https"))) {
        return {};
    }

    if (outServiceType != nullptr) {
        *outServiceType = bestServiceType;
    }
    return resolved.toString();
}

QString UpnpPortMapper::parseExternalIpSoap(const QByteArray& soapXml)
{
    if (soapXml.isEmpty()) {
        return {};
    }

    QXmlStreamReader xml(soapXml);
    while (!xml.atEnd()) {
        if (xml.readNext() == QXmlStreamReader::StartElement) {
            if (xml.name().compare(QStringLiteral("NewExternalIPAddress"), Qt::CaseInsensitive) == 0) {
                const QString text = xml.readElementText(QXmlStreamReader::SkipChildElements).trimmed();
                if (text.isEmpty()) {
                    return {};
                }
                const QHostAddress addr(text);
                if (addr.isNull() || addr.protocol() != QAbstractSocket::IPv4Protocol || addr.isLoopback() ||
                    addr == QHostAddress::AnyIPv4 || addr == QHostAddress::Any) {
                    return {};
                }
                return addr.toString();
            }
        }
    }

    return {};
}

bool UpnpPortMapper::isSoapFault(const QByteArray& soapXml, QString* outError)
{
    if (soapXml.isEmpty()) {
        return false;
    }

    QXmlStreamReader xml(soapXml);
    bool hasFault = false;
    QString errorDescription;
    QString errorCode;
    QString faultString;

    while (!xml.atEnd()) {
        if (xml.readNext() == QXmlStreamReader::StartElement) {
            const QString elem = xml.name().toString().toLower();
            if (elem == QStringLiteral("fault")) {
                hasFault = true;
            } else if (elem == QStringLiteral("errordescription")) {
                errorDescription = xml.readElementText(QXmlStreamReader::SkipChildElements).trimmed();
            } else if (elem == QStringLiteral("errorcode")) {
                errorCode = xml.readElementText(QXmlStreamReader::SkipChildElements).trimmed();
            } else if (elem == QStringLiteral("faultstring")) {
                faultString = xml.readElementText(QXmlStreamReader::SkipChildElements).trimmed();
            }
        }
    }

    if (!hasFault) {
        return false;
    }

    if (outError != nullptr) {
        if (!errorDescription.isEmpty() && !errorCode.isEmpty()) {
            *outError = QStringLiteral("%1 (UPnP error %2)").arg(errorDescription, errorCode);
        } else if (!errorDescription.isEmpty()) {
            *outError = errorDescription;
        } else if (!faultString.isEmpty() && !errorCode.isEmpty()) {
            *outError = QStringLiteral("%1 (UPnP error %2)").arg(faultString, errorCode);
        } else if (!faultString.isEmpty()) {
            *outError = faultString;
        } else if (!errorCode.isEmpty()) {
            *outError = QStringLiteral("UPnP error %1").arg(errorCode);
        } else {
            *outError = QStringLiteral("UPnP SOAP fault");
        }
    }
    return true;
}

void UpnpPortMapper::discoverAndMap(quint16 tcpPort, const QString& description)
{
    if (tcpPort == 0) {
        m_lastError = QStringLiteral("Invalid TCP port 0");
        emit failed(m_lastError);
        return;
    }

    // Cancel any in-flight attempt cleanly and drop prior mapping tracking if re-mapping.
    ++m_generation;
    clearPendingRequests();
    closeDiscoverySockets();
    m_discoveryTimer->stop();
    m_seenLocations.clear();
    m_candidates.clear();
    m_seenCandidates.clear();
    m_probingCandidate = false;
    m_lastCandidateError.clear();

    if (m_mapped && !m_controlUrl.isEmpty() && !m_serviceType.isEmpty() && m_mappedPort > 0) {
        // Avoid racing an async DeletePortMapping against AddPortMapping on the same port.
        if (m_mappedPort != tcpPort) {
            sendDeletePortMapping(m_controlUrl, m_serviceType, m_mappedPort, false, 2000);
        }
        m_mapped = false;
        m_mappedPort = 0;
        m_externalIp.clear();
    }

    m_targetPort = tcpPort;
    m_description = description.trimmed().isEmpty() ? QStringLiteral("Prism Fork by Faust LAN") : description.trimmed();
    m_lastError.clear();
    m_busy = true;

    startDiscovery(m_generation);
}

void UpnpPortMapper::unmapCurrent()
{
    ++m_generation;
    clearPendingRequests();
    closeDiscoverySockets();
    m_discoveryTimer->stop();
    m_candidates.clear();
    m_seenCandidates.clear();
    m_busy = false;
    m_probingCandidate = false;
    m_lastCandidateError.clear();

    if (!m_mapped || m_controlUrl.isEmpty() || m_serviceType.isEmpty() || m_mappedPort == 0) {
        m_mapped = false;
        m_mappedPort = 0;
        m_externalIp.clear();
        return;
    }

    const QString ctrl = m_controlUrl;
    const QString svc = m_serviceType;
    const quint16 port = m_mappedPort;

    m_mapped = false;
    m_mappedPort = 0;
    m_externalIp.clear();
    m_controlUrl.clear();
    m_serviceType.clear();

    sendDeletePortMapping(ctrl, svc, port, false, 3000);
    emit unmapped();
}

void UpnpPortMapper::unmapCurrentSync(int timeoutMs)
{
    if (!m_mapped || m_controlUrl.isEmpty() || m_serviceType.isEmpty() || m_mappedPort == 0) {
        return;
    }

    const QString ctrl = m_controlUrl;
    const QString svc = m_serviceType;
    const quint16 port = m_mappedPort;

    m_mapped = false;
    m_mappedPort = 0;
    m_externalIp.clear();
    m_controlUrl.clear();
    m_serviceType.clear();

    if (!QCoreApplication::instance()) {
        return;
    }

    sendDeletePortMapping(ctrl, svc, port, true, timeoutMs);
}

bool UpnpPortMapper::isMapped() const
{
    return m_mapped;
}

quint16 UpnpPortMapper::mappedPort() const
{
    return m_mappedPort;
}

QString UpnpPortMapper::externalIp() const
{
    return m_externalIp;
}

QString UpnpPortMapper::lastError() const
{
    return m_lastError;
}

bool UpnpPortMapper::isBusy() const
{
    return m_busy;
}

void UpnpPortMapper::startDiscovery(quint64 gen)
{
    const QHostAddress multicastGroup(QStringLiteral("239.255.255.250"));
    static constexpr const char* kSearchTargets[] = {
        "urn:schemas-upnp-org:device:InternetGatewayDevice:1",
        "urn:schemas-upnp-org:device:InternetGatewayDevice:2",
        "urn:schemas-upnp-org:service:WANIPConnection:1",
        "urn:schemas-upnp-org:service:WANPPPConnection:1",
    };

    QList<QByteArray> datagrams;
    datagrams.reserve(4);
    for (const char* target : kSearchTargets) {
        datagrams.append(buildMSearchDatagram(target));
    }

    int boundSockets = 0;
    int sentDatagrams = 0;
    QString lastBindError;

    const auto interfaces = QNetworkInterface::allInterfaces();
    for (const QNetworkInterface& iface : interfaces) {
        const auto flags = iface.flags();
        if (!flags.testFlag(QNetworkInterface::IsUp) || !flags.testFlag(QNetworkInterface::IsRunning) ||
            flags.testFlag(QNetworkInterface::IsLoopBack)) {
            continue;
        }
        const QString lowerName = iface.humanReadableName().toLower() + QLatin1Char(' ') + iface.name().toLower();
        if (isVirtualAdapterName(lowerName)) {
            continue;
        }

        QHostAddress bindAddr;
        for (const QNetworkAddressEntry& entry : iface.addressEntries()) {
            const QHostAddress addr = entry.ip();
            if (addr.protocol() == QAbstractSocket::IPv4Protocol && !addr.isNull() && !addr.isLoopback() && !isVpnIpv4(addr)) {
                bindAddr = addr;
                break;
            }
        }
        if (bindAddr.isNull()) {
            continue;
        }

        auto* sock = new QUdpSocket(this);
        if (!sock->bind(bindAddr, 0, QUdpSocket::ShareAddress | QUdpSocket::ReuseAddressHint)) {
            lastBindError = sock->errorString();
            sock->deleteLater();
            continue;
        }
        sock->setMulticastInterface(iface);
        connect(sock, &QUdpSocket::readyRead, this, [this, gen]() { handleSsdpReadyRead(gen); });
        m_ssdpSockets.append(sock);
        ++boundSockets;

        for (const QByteArray& dg : datagrams) {
            if (sock->writeDatagram(dg, multicastGroup, kSsdpPort) >= 0) {
                ++sentDatagrams;
            }
        }
    }

    if (boundSockets == 0) {
        const QString detail = lastBindError.isEmpty() ? QStringLiteral("No active non-virtual IPv4 network interface found")
                                                       : QStringLiteral("Failed to bind UDP socket for UPnP discovery: %1").arg(lastBindError);
        failOperation(gen, detail);
        return;
    }

    if (sentDatagrams == 0) {
        failOperation(gen, QStringLiteral("Failed to send UPnP SSDP M-SEARCH on any active network interface"));
        return;
    }

    m_discoveryTimer->disconnect(this);
    connect(m_discoveryTimer, &QTimer::timeout, this, [this, gen]() { onDiscoveryTimeout(gen); });
    m_discoveryTimer->start(kDiscoveryTimeoutMs);
}

void UpnpPortMapper::handleSsdpReadyRead(quint64 gen)
{
    if (gen != m_generation || m_mapped) {
        return;
    }

    for (const QPointer<QUdpSocket>& sock : m_ssdpSockets) {
        while (sock && sock->hasPendingDatagrams()) {
            const qint64 pendingSize = sock->pendingDatagramSize();
            if (pendingSize <= 0) {
                break;
            }
            QByteArray datagram;
            datagram.resize(static_cast<qsizetype>(pendingSize));
            const qint64 received = sock->readDatagram(datagram.data(), datagram.size());
            if (received <= 0) {
                continue;
            }
            datagram.resize(static_cast<qsizetype>(received));

            const QUrl location = parseSsdpLocation(datagram);
            if (!location.isValid() || m_seenLocations.contains(location)) {
                continue;
            }
            m_seenLocations.append(location);
            fetchDeviceDescription(gen, location);
        }
    }
}

void UpnpPortMapper::onDiscoveryTimeout(quint64 gen)
{
    if (gen != m_generation || m_mapped) {
        return;
    }

    closeDiscoverySockets();
    if (!m_probingCandidate && m_candidates.isEmpty() && m_activeReplies.isEmpty()) {
        failOperation(gen, m_lastCandidateError.isEmpty() ? QStringLiteral("No UPnP IGD router found on the local network")
                                                          : m_lastCandidateError);
    }
}

void UpnpPortMapper::fetchDeviceDescription(quint64 gen, const QUrl& location)
{
    if (gen != m_generation || m_mapped) {
        return;
    }

    QNetworkRequest request(location);
    request.setTransferTimeout(kTransferTimeoutMs);
    QPointer<QNetworkReply> reply = m_nam->get(request);
    if (!reply) {
        return;
    }
    m_activeReplies.append(reply);

    connect(reply, &QNetworkReply::finished, this, [this, gen, reply, location]() {
        if (!reply) {
            return;
        }
        removeReply(reply.data());
        const QByteArray payload = reply->readAll();
        const auto err = reply->error();
        reply->deleteLater();

        if (gen != m_generation || m_mapped) {
            return;
        }

        if (err == QNetworkReply::NoError) {
            QString serviceType;
            const QString controlUrl = parseControlUrl(payload, location, &serviceType);
            if (!controlUrl.isEmpty() && !serviceType.isEmpty() && isValidServiceType(serviceType)) {
                const QString key = controlUrl + QLatin1Char('|') + serviceType;
                if (!m_seenCandidates.contains(key)) {
                    m_seenCandidates.append(key);
                    m_candidates.append({ controlUrl, serviceType });
                }
                if (!m_probingCandidate) {
                    tryNextCandidate(gen);
                }
                return;
            }
        }

        if (!m_discoveryTimer->isActive() && !m_probingCandidate && m_candidates.isEmpty() && m_activeReplies.isEmpty() && !m_mapped) {
            failOperation(gen, m_lastCandidateError.isEmpty()
                                   ? QStringLiteral("No compatible UPnP WANIPConnection/WANPPPConnection service found")
                                   : m_lastCandidateError);
        }
    });
}

void UpnpPortMapper::tryNextCandidate(quint64 gen)
{
    if (gen != m_generation || m_mapped) {
        return;
    }

    if (!m_candidates.isEmpty()) {
        const GatewayCandidate candidate = m_candidates.takeFirst();
        m_probingCandidate = true;
        queryExternalIp(gen, candidate.controlUrl, candidate.serviceType);
        return;
    }

    m_probingCandidate = false;
    if (!m_discoveryTimer->isActive() && m_activeReplies.isEmpty()) {
        failOperation(gen, m_lastCandidateError.isEmpty()
                               ? QStringLiteral("No compatible UPnP WANIPConnection/WANPPPConnection service found")
                               : m_lastCandidateError);
    }
}

void UpnpPortMapper::queryExternalIp(quint64 gen, const QString& controlUrl, const QString& serviceType)
{
    if (gen != m_generation || m_mapped) {
        return;
    }

    const QNetworkRequest request = makeSoapRequest(controlUrl, serviceType, QStringLiteral("GetExternalIPAddress"), kTransferTimeoutMs);
    if (!request.url().isValid()) {
        m_lastCandidateError = QStringLiteral("Rejected invalid UPnP serviceType or control URL");
        m_probingCandidate = false;
        tryNextCandidate(gen);
        return;
    }
    const QByteArray body = buildSoapEnvelope(serviceType, QStringLiteral("GetExternalIPAddress"), {});

    QPointer<QNetworkReply> reply = m_nam->post(request, body);
    if (!reply) {
        m_lastCandidateError = QStringLiteral("Failed to start UPnP GetExternalIPAddress request");
        m_probingCandidate = false;
        tryNextCandidate(gen);
        return;
    }
    m_activeReplies.append(reply);

    connect(reply, &QNetworkReply::finished, this, [this, gen, reply, controlUrl, serviceType]() {
        if (!reply) {
            return;
        }
        removeReply(reply.data());
        const QByteArray payload = reply->readAll();
        const QString netError = reply->errorString();
        const auto err = reply->error();
        reply->deleteLater();

        if (gen != m_generation || m_mapped) {
            return;
        }

        QString faultError;
        if (isSoapFault(payload, &faultError)) {
            m_lastCandidateError = QStringLiteral("GetExternalIPAddress failed: %1").arg(faultError);
            m_probingCandidate = false;
            tryNextCandidate(gen);
            return;
        }
        if (err != QNetworkReply::NoError) {
            m_lastCandidateError = QStringLiteral("GetExternalIPAddress failed: %1").arg(netError);
            m_probingCandidate = false;
            tryNextCandidate(gen);
            return;
        }

        const QString extIp = parseExternalIpSoap(payload);
        if (extIp.isEmpty()) {
            m_lastCandidateError = QStringLiteral("Router did not return a valid external IPv4 address");
            m_probingCandidate = false;
            tryNextCandidate(gen);
            return;
        }

        sendAddPortMapping(gen, controlUrl, serviceType, extIp);
    });
}

void UpnpPortMapper::sendAddPortMapping(quint64 gen, const QString& controlUrl, const QString& serviceType, const QString& externalIp)
{
    if (gen != m_generation || m_mapped) {
        return;
    }

    const QString gatewayHost = QUrl(controlUrl).host();
    const QString internalClient = pickInternalClientIp(gatewayHost);
    if (internalClient.isEmpty()) {
        m_lastCandidateError = QStringLiteral("Could not determine local LAN IPv4 address for UPnP mapping");
        m_probingCandidate = false;
        tryNextCandidate(gen);
        return;
    }

    const QString innerXml = QStringLiteral(
                                 "<NewRemoteHost></NewRemoteHost>"
                                 "<NewExternalPort>%1</NewExternalPort>"
                                 "<NewProtocol>TCP</NewProtocol>"
                                 "<NewInternalPort>%1</NewInternalPort>"
                                 "<NewInternalClient>%2</NewInternalClient>"
                                 "<NewEnabled>1</NewEnabled>"
                                 "<NewPortMappingDescription>%3</NewPortMappingDescription>"
                                 "<NewLeaseDuration>%4</NewLeaseDuration>")
                                 .arg(m_targetPort)
                                 .arg(xmlEscape(internalClient), xmlEscape(m_description))
                                 .arg(kLeaseDurationSeconds);

    const QNetworkRequest request = makeSoapRequest(controlUrl, serviceType, QStringLiteral("AddPortMapping"), kTransferTimeoutMs);
    if (!request.url().isValid()) {
        m_lastCandidateError = QStringLiteral("Rejected invalid UPnP serviceType or control URL");
        m_probingCandidate = false;
        tryNextCandidate(gen);
        return;
    }
    const QByteArray body = buildSoapEnvelope(serviceType, QStringLiteral("AddPortMapping"), innerXml);

    QPointer<QNetworkReply> reply = m_nam->post(request, body);
    if (!reply) {
        m_lastCandidateError = QStringLiteral("Failed to start UPnP AddPortMapping request");
        m_probingCandidate = false;
        tryNextCandidate(gen);
        return;
    }
    m_activeReplies.append(reply);

    connect(reply, &QNetworkReply::finished, this, [this, gen, reply, controlUrl, serviceType, externalIp]() {
        if (!reply) {
            return;
        }
        removeReply(reply.data());
        const QByteArray payload = reply->readAll();
        const QString netError = reply->errorString();
        const auto err = reply->error();
        reply->deleteLater();

        if (gen != m_generation || m_mapped) {
            return;
        }

        QString faultError;
        if (isSoapFault(payload, &faultError)) {
            m_lastCandidateError = QStringLiteral("AddPortMapping failed: %1").arg(faultError);
            m_probingCandidate = false;
            tryNextCandidate(gen);
            return;
        }
        if (err != QNetworkReply::NoError) {
            m_lastCandidateError = QStringLiteral("AddPortMapping failed: %1").arg(netError);
            m_probingCandidate = false;
            tryNextCandidate(gen);
            return;
        }

        ++m_generation;
        m_discoveryTimer->stop();
        closeDiscoverySockets();
        clearPendingRequests();
        m_candidates.clear();
        m_seenCandidates.clear();
        m_probingCandidate = false;
        m_lastCandidateError.clear();

        m_busy = false;
        m_mapped = true;
        m_mappedPort = m_targetPort;
        m_controlUrl = controlUrl;
        m_serviceType = serviceType;
        m_externalIp = externalIp;
        m_lastError.clear();

        emit mapped(m_externalIp, m_mappedPort);
    });
}

void UpnpPortMapper::failOperation(quint64 gen, const QString& reason)
{
    if (gen != m_generation) {
        return;
    }

    ++m_generation;
    m_discoveryTimer->stop();
    closeDiscoverySockets();
    clearPendingRequests();
    m_candidates.clear();
    m_seenCandidates.clear();
    m_busy = false;
    m_probingCandidate = false;
    m_lastCandidateError.clear();
    m_lastError = reason;

    emit failed(reason);
}

void UpnpPortMapper::clearPendingRequests()
{
    const auto replies = m_activeReplies;
    m_activeReplies.clear();
    for (const QPointer<QNetworkReply>& reply : replies) {
        if (reply) {
            reply->abort();
            reply->deleteLater();
        }
    }
}

void UpnpPortMapper::closeDiscoverySockets()
{
    const auto sockets = m_ssdpSockets;
    m_ssdpSockets.clear();
    for (const QPointer<QUdpSocket>& sock : sockets) {
        if (sock) {
            sock->disconnect(this);
            sock->close();
            sock->deleteLater();
        }
    }
}

void UpnpPortMapper::removeReply(QNetworkReply* reply)
{
    for (qsizetype i = m_activeReplies.size() - 1; i >= 0; --i) {
        if (!m_activeReplies.at(i) || m_activeReplies.at(i).data() == reply) {
            m_activeReplies.removeAt(i);
        }
    }
}

void UpnpPortMapper::sendDeletePortMapping(const QString& controlUrl, const QString& serviceType, quint16 port, bool sync, int timeoutMs)
{
    const QNetworkRequest request = makeSoapRequest(controlUrl, serviceType, QStringLiteral("DeletePortMapping"), timeoutMs);
    if (!request.url().isValid()) {
        return;
    }
    const QString innerXml = QStringLiteral(
                                 "<NewRemoteHost></NewRemoteHost>"
                                 "<NewExternalPort>%1</NewExternalPort>"
                                 "<NewProtocol>TCP</NewProtocol>")
                                 .arg(port);

    const QByteArray body = buildSoapEnvelope(serviceType, QStringLiteral("DeletePortMapping"), innerXml);

    QPointer<QNetworkReply> reply = m_nam->post(request, body);
    if (!reply) {
        return;
    }

    if (sync) {
        QEventLoop loop;
        QTimer timer;
        timer.setSingleShot(true);
        connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
        connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
        timer.start(timeoutMs);
        loop.exec();
        if (reply) {
            if (reply->isRunning()) {
                reply->abort();
            }
            reply->deleteLater();
        }
        return;
    }

    connect(reply, &QNetworkReply::finished, this, [reply]() {
        if (reply) {
            reply->deleteLater();
        }
    });
}

QString UpnpPortMapper::pickInternalClientIp(const QString& gatewayHost)
{
    const QHostAddress gwAddr(gatewayHost);
    const bool hasGw = (gwAddr.protocol() == QAbstractSocket::IPv4Protocol);

    QString subnetMatch;
    QString preferredLan;
    QString fallbackPrivate;

    const auto interfaces = QNetworkInterface::allInterfaces();
    for (const QNetworkInterface& iface : interfaces) {
        const auto flags = iface.flags();
        if (!flags.testFlag(QNetworkInterface::IsUp) || !flags.testFlag(QNetworkInterface::IsRunning) ||
            flags.testFlag(QNetworkInterface::IsLoopBack)) {
            continue;
        }

        const QString lowerName = iface.humanReadableName().toLower() + QLatin1Char(' ') + iface.name().toLower();
        const bool isVirtual = isVirtualAdapterName(lowerName);

        for (const QNetworkAddressEntry& entry : iface.addressEntries()) {
            const QHostAddress addr = entry.ip();
            if (addr.protocol() != QAbstractSocket::IPv4Protocol || addr.isNull() || addr.isLoopback()) {
                continue;
            }
            if (entry.prefixLength() > 0 && hasGw && addr.isInSubnet(gwAddr, entry.prefixLength())) {
                if (!isVirtual) {
                    return addr.toString();
                }
                if (subnetMatch.isEmpty()) {
                    subnetMatch = addr.toString();
                }
            }
            if (isPrivateOrCgnatIpv4(addr) && !isVpnIpv4(addr)) {
                if (!isVirtual && preferredLan.isEmpty()) {
                    preferredLan = addr.toString();
                } else if (fallbackPrivate.isEmpty()) {
                    fallbackPrivate = addr.toString();
                }
            }
        }
    }

    if (!subnetMatch.isEmpty()) {
        return subnetMatch;
    }
    if (!preferredLan.isEmpty()) {
        return preferredLan;
    }
    return fallbackPrivate;
}

}  // namespace FaustLan
