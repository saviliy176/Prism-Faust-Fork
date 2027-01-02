// SPDX-License-Identifier: GPL-3.0-only

#include <QHostAddress>
#include <QTest>
#include <QUrl>

#include "lan/LanInvite.h"
#include "lan/UpnpPortMapper.h"

using namespace FaustLan;

class LanShareTest : public QObject {
    Q_OBJECT

   private slots:
    void inviteRoundTripIpv4AndMetadata()
    {
        InviteInfo original;
        original.version = 1;
        original.host = QStringLiteral("203.0.113.42");
        original.port = 51423;
        original.mcVersion = QStringLiteral("1.21.4");
        original.loader = QStringLiteral("Fabric");
        original.instanceName = QStringLiteral("Survival SMP");
        original.hostPlayer = QStringLiteral("Faust");
        original.mode = QStringLiteral("upnp");

        const QString encoded = encodeInvite(original);
        QVERIFY(encoded.startsWith(QStringLiteral("faust://join/")));

        const InviteInfo parsed = parseInvite(encoded);
        QVERIFY(parsed.isJoinable());
        QCOMPARE(parsed.version, 1);
        QCOMPARE(parsed.host, original.host);
        QCOMPARE(parsed.port, original.port);
        QCOMPARE(parsed.mcVersion, original.mcVersion);
        QCOMPARE(parsed.loader, original.loader);
        QCOMPARE(parsed.instanceName, original.instanceName);
        QCOMPARE(parsed.hostPlayer, original.hostPlayer);
        QCOMPARE(parsed.mode, original.mode);
        QCOMPARE(parsed.hostPortString(), QStringLiteral("203.0.113.42:51423"));
    }

    void inviteRoundTripIpv6AndCyrillic()
    {
        InviteInfo original;
        original.host = QStringLiteral("2001:db8::42");
        original.port = 25565;
        original.mcVersion = QStringLiteral("1.20.1");
        original.loader = QStringLiteral("Forge");
        // "Мир Друзей" and "Алексей" encoded via ASCII escapes for MSVC safety
        original.instanceName = QStringLiteral("\u041C\u0438\u0440 \u0414\u0440\u0443\u0437\u0435\u0439");
        original.hostPlayer = QStringLiteral("\u0410\u043B\u0435\u043A\u0441\u0435\u0439");
        original.mode = QStringLiteral("ipv6");

        const QString encoded = encodeInvite(original);
        QVERIFY(encoded.startsWith(QStringLiteral("faust://join/")));

        const InviteInfo parsed = parseInvite(encoded);
        QVERIFY(parsed.isJoinable());
        QCOMPARE(parsed.host, QStringLiteral("2001:db8::42"));
        QCOMPARE(parsed.port, quint16(25565));
        QCOMPARE(parsed.instanceName, original.instanceName);
        QCOMPARE(parsed.hostPlayer, original.hostPlayer);
        QCOMPARE(parsed.hostPortString(), QStringLiteral("[2001:db8::42]:25565"));
    }

    void inviteParsesRawAddressesAndRejectsInvalid()
    {
        const InviteInfo ipv4 = parseInvite(QStringLiteral("192.168.1.50:54321"));
        QVERIFY(ipv4.isJoinable());
        QCOMPARE(ipv4.host, QStringLiteral("192.168.1.50"));
        QCOMPARE(ipv4.port, quint16(54321));
        QCOMPARE(ipv4.hostPortString(), QStringLiteral("192.168.1.50:54321"));

        const InviteInfo ipv6 = parseInvite(QStringLiteral("[2001:db8::1]:25565"));
        QVERIFY(ipv6.isJoinable());
        QCOMPARE(ipv6.host, QStringLiteral("2001:db8::1"));
        QCOMPARE(ipv6.port, quint16(25565));
        QCOMPARE(ipv6.hostPortString(), QStringLiteral("[2001:db8::1]:25565"));

        const InviteInfo domain = parseInvite(QStringLiteral("mc.example.org:25566"));
        QVERIFY(domain.isJoinable());
        QCOMPARE(domain.host, QStringLiteral("mc.example.org"));
        QCOMPARE(domain.port, quint16(25566));

        const InviteInfo wrapped = parseInvite(QStringLiteral("faust://join/198.51.100.7:40000"));
        QVERIFY(wrapped.isJoinable());
        QCOMPARE(wrapped.host, QStringLiteral("198.51.100.7"));
        QCOMPARE(wrapped.port, quint16(40000));

        QVERIFY(!parseInvite(QString()).isJoinable());
        QVERIFY(!parseInvite(QStringLiteral("   ")).isJoinable());
        QVERIFY(!parseInvite(QStringLiteral("not-an-invite")).isJoinable());
        QVERIFY(!parseInvite(QStringLiteral("192.168.1.50:0")).isJoinable());
        QVERIFY(!parseInvite(QStringLiteral("192.168.1.50:99999")).isJoinable());
        QVERIFY(!parseInvite(QStringLiteral("2001:db8::1:25565")).isJoinable());
        QVERIFY(!parseInvite(QStringLiteral("faust://join/!!!not-base64!!!")).isJoinable());
    }

    void extractLanPortHandlesEnglishRussianAndLog4j()
    {
        QCOMPARE(extractLanPortFromLogLine(QStringLiteral("Local game hosted on port 51234")), 51234);
        QCOMPARE(
            extractLanPortFromLogLine(QStringLiteral("[19:30:12] [Render thread/INFO]: [System] [CHAT] Local game hosted on port 49152")),
            49152);
        // "Локальный сервер запущен на порту 54321"
        QCOMPARE(
            extractLanPortFromLogLine(QStringLiteral(
                "[20:01:05] [Server thread/INFO]: \u041B\u043E\u043A\u0430\u043B\u044C\u043D\u044B\u0439 "
                "\u0441\u0435\u0440\u0432\u0435\u0440 \u0437\u0430\u043F\u0443\u0449\u0435\u043D "
                "\u043D\u0430 \u043F\u043E\u0440\u0442\u0443 54321")),
            54321);

        QCOMPARE(extractLanPortFromLogLine(QStringLiteral("Connecting to server example.com:25565")), 0);
        QCOMPARE(extractLanPortFromLogLine(QStringLiteral("Player joined at coordinates 100 64 200")), 0);
        QCOMPARE(extractLanPortFromLogLine(QStringLiteral("Local game hosted on port 0")), 0);
        QCOMPARE(extractLanPortFromLogLine(QStringLiteral("Local game hosted on port 99999")), 0);
        QCOMPARE(extractLanPortFromLogLine(QString()), 0);
    }

    void addressClassificationMatchesExpectedRanges()
    {
        // RFC1918 & CGNAT
        QVERIFY(isPrivateOrCgnatIpv4(QHostAddress(QStringLiteral("192.168.1.5"))));
        QVERIFY(isPrivateOrCgnatIpv4(QHostAddress(QStringLiteral("10.0.0.1"))));
        QVERIFY(isPrivateOrCgnatIpv4(QHostAddress(QStringLiteral("172.16.4.2"))));
        QVERIFY(isPrivateOrCgnatIpv4(QHostAddress(QStringLiteral("100.80.1.2"))));
        QVERIFY(!isPrivateOrCgnatIpv4(QHostAddress(QStringLiteral("26.1.2.3"))));
        QVERIFY(!isPrivateOrCgnatIpv4(QHostAddress(QStringLiteral("8.8.8.8"))));
        QVERIFY(!isPrivateOrCgnatIpv4(QHostAddress(QStringLiteral("2001:db8::1"))));

        // IPv6 global unicast
        QVERIFY(isGlobalIpv6(QHostAddress(QStringLiteral("2001:db8::1"))));
        QVERIFY(!isGlobalIpv6(QHostAddress(QStringLiteral("fe80::1"))));
        QVERIFY(!isGlobalIpv6(QHostAddress(QStringLiteral("::1"))));
        QVERIFY(!isGlobalIpv6(QHostAddress(QStringLiteral("8.8.8.8"))));

        // Interface labels
        QCOMPARE(classifyInterfaceLabel(QStringLiteral("Ethernet"), QHostAddress(QStringLiteral("26.1.2.3"))),
                 QStringLiteral("Radmin VPN"));
        QCOMPARE(classifyInterfaceLabel(QStringLiteral("Radmin VPN"), QHostAddress(QStringLiteral("26.10.20.30"))),
                 QStringLiteral("Radmin VPN"));
        QCOMPARE(classifyInterfaceLabel(QStringLiteral("Tailscale"), QHostAddress(QStringLiteral("100.80.1.2"))),
                 QStringLiteral("Tailscale"));
        QCOMPARE(classifyInterfaceLabel(QStringLiteral("Ethernet"), QHostAddress(QStringLiteral("192.168.1.5"))),
                 QStringLiteral("Local LAN"));
        QCOMPARE(classifyInterfaceLabel(QStringLiteral("Ethernet"), QHostAddress(QStringLiteral("8.8.8.8"))),
                 QStringLiteral("Public IPv4"));
        QCOMPARE(classifyInterfaceLabel(QStringLiteral("Wi-Fi"), QHostAddress(QStringLiteral("2001:db8::1"))),
                 QStringLiteral("Global IPv6"));
    }

    void upnpParsersHandleSsdpDeviceXmlAndSoap()
    {
        const QByteArray ssdp =
            "HTTP/1.1 200 OK\r\n"
            "CACHE-CONTROL: max-age=1800\r\n"
            "ST: urn:schemas-upnp-org:device:InternetGatewayDevice:1\r\n"
            "location: http://192.168.1.1:5000/rootDesc.xml\r\n"
            "\r\n";
        QCOMPARE(UpnpPortMapper::parseSsdpLocation(ssdp), QUrl(QStringLiteral("http://192.168.1.1:5000/rootDesc.xml")));
        QVERIFY(!UpnpPortMapper::parseSsdpLocation("HTTP/1.1 200 OK\r\nST: upnp:rootdevice\r\n\r\n").isValid());
        QVERIFY(!UpnpPortMapper::parseSsdpLocation("LOCATION: ftp://192.168.1.1/bad.xml\r\n").isValid());

        const QByteArray wanIpXml =
            "<?xml version=\"1.0\"?>"
            "<root xmlns=\"urn:schemas-upnp-org:device-1-0\">"
            "<device><serviceList>"
            "<service>"
            "<serviceType>urn:schemas-upnp-org:service:WANPPPConnection:1</serviceType>"
            "<controlURL>/ctl/PPP</controlURL>"
            "</service>"
            "<service>"
            "<serviceType>urn:schemas-upnp-org:service:WANIPConnection:1</serviceType>"
            "<controlURL>/ctl/IPConn</controlURL>"
            "</service>"
            "</serviceList></device></root>";
        QString serviceType;
        const QString ipControlUrl =
            UpnpPortMapper::parseControlUrl(wanIpXml, QUrl(QStringLiteral("http://192.168.1.1:5000/rootDesc.xml")), &serviceType);
        QCOMPARE(ipControlUrl, QStringLiteral("http://192.168.1.1:5000/ctl/IPConn"));
        QCOMPARE(serviceType, QStringLiteral("urn:schemas-upnp-org:service:WANIPConnection:1"));

        const QByteArray wanPppXml =
            "<?xml version=\"1.0\"?>"
            "<root><URLBase>http://192.168.0.1:49000/</URLBase>"
            "<device><serviceList><service>"
            "<serviceType>urn:schemas-upnp-org:service:WANPPPConnection:1</serviceType>"
            "<controlURL>igdupnp/control/WANPPPConn1</controlURL>"
            "</service></serviceList></device></root>";
        serviceType.clear();
        const QString pppControlUrl =
            UpnpPortMapper::parseControlUrl(wanPppXml, QUrl(QStringLiteral("http://192.168.0.1:49000/desc.xml")), &serviceType);
        QCOMPARE(pppControlUrl, QStringLiteral("http://192.168.0.1:49000/igdupnp/control/WANPPPConn1"));
        QCOMPARE(serviceType, QStringLiteral("urn:schemas-upnp-org:service:WANPPPConnection:1"));

        const QByteArray ipResp =
            "<?xml version=\"1.0\"?>"
            "<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\">"
            "<s:Body><u:GetExternalIPAddressResponse xmlns:u=\"urn:schemas-upnp-org:service:WANIPConnection:1\">"
            "<NewExternalIPAddress>203.0.113.99</NewExternalIPAddress>"
            "</u:GetExternalIPAddressResponse></s:Body></s:Envelope>";
        QCOMPARE(UpnpPortMapper::parseExternalIpSoap(ipResp), QStringLiteral("203.0.113.99"));
        QVERIFY(!UpnpPortMapper::isSoapFault(ipResp));

        const QByteArray zeroIpResp = "<NewExternalIPAddress>0.0.0.0</NewExternalIPAddress>";
        QVERIFY(UpnpPortMapper::parseExternalIpSoap(zeroIpResp).isEmpty());

        const QByteArray faultXml =
            "<?xml version=\"1.0\"?>"
            "<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\">"
            "<s:Body><s:Fault><faultcode>s:Client</faultcode><faultstring>UPnPError</faultstring>"
            "<detail><UPnPError><errorCode>718</errorCode><errorDescription>ConflictInMappingEntry</errorDescription>"
            "</UPnPError></detail></s:Fault></s:Body></s:Envelope>";
        QString faultErr;
        QVERIFY(UpnpPortMapper::isSoapFault(faultXml, &faultErr));
        QVERIFY(!faultErr.isEmpty());
    }
};

QTEST_GUILESS_MAIN(LanShareTest)
#include "LanShare_test.moc"
