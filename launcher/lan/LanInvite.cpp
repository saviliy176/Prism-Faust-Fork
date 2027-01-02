// SPDX-License-Identifier: GPL-3.0-only
#include "lan/LanInvite.h"

#include <QAbstractSocket>
#include <QByteArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QUrl>
#include <QUrlQuery>

#include <cmath>

namespace FaustLan {

namespace {

QString stripBrackets(const QString& host)
{
    QString cleaned = host.trimmed();
    if (cleaned.startsWith(QLatin1Char('[')) && cleaned.endsWith(QLatin1Char(']')) && cleaned.size() >= 2) {
        cleaned = cleaned.mid(1, cleaned.size() - 2).trimmed();
    }
    return cleaned;
}

bool isSafeHostToken(const QString& host)
{
    if (host.isEmpty() || host.size() > 253) {
        return false;
    }
    for (const QChar ch : host) {
        if (ch.isSpace() || ch == QLatin1Char('/') || ch == QLatin1Char('\\') || ch == QLatin1Char('?') || ch == QLatin1Char('#')) {
            return false;
        }
        if (ch.unicode() < 0x21 || ch.unicode() == 0x7F) {
            return false;
        }
    }
    return true;
}

bool isValidPortNumber(qint64 value)
{
    return value >= 1 && value <= 65535;
}

bool parsePortString(const QString& portText, quint16* outPort)
{
    if (portText.isEmpty() || portText.size() > 5) {
        return false;
    }
    for (const QChar ch : portText) {
        if (!ch.isDigit()) {
            return false;
        }
    }
    bool ok = false;
    const uint parsed = portText.toUInt(&ok);
    if (!ok || !isValidPortNumber(static_cast<qint64>(parsed))) {
        return false;
    }
    if (outPort != nullptr) {
        *outPort = static_cast<quint16>(parsed);
    }
    return true;
}

bool isValidDomainOrIpv4(const QString& host)
{
    const QHostAddress addr(host);
    if (addr.protocol() == QAbstractSocket::IPv4Protocol) {
        return true;
    }
    if (addr.protocol() == QAbstractSocket::IPv6Protocol) {
        return false;
    }
    static const QRegularExpression kDomainRx(
        QStringLiteral("^(?:[A-Za-z0-9](?:[A-Za-z0-9_-]{0,61}[A-Za-z0-9])?)(?:\\.(?:[A-Za-z0-9](?:[A-Za-z0-9_-]{0,61}[A-Za-z0-9])?))*$"));
    return kDomainRx.match(host).hasMatch();
}

InviteInfo tryParseHostPort(const QString& input)
{
    InviteInfo info;
    const QString trimmed = input.trimmed();
    if (trimmed.isEmpty()) {
        return info;
    }

    // [ipv6]:port
    if (trimmed.startsWith(QLatin1Char('['))) {
        const qsizetype closeIdx = trimmed.indexOf(QLatin1Char(']'));
        if (closeIdx <= 1 || closeIdx + 1 >= trimmed.size() || trimmed.at(closeIdx + 1) != QLatin1Char(':')) {
            return info;
        }
        const QString host = trimmed.mid(1, closeIdx - 1).trimmed();
        const QString portText = trimmed.mid(closeIdx + 2).trimmed();
        quint16 port = 0;
        if (!parsePortString(portText, &port)) {
            return info;
        }
        const QHostAddress addr(host);
        if (addr.protocol() != QAbstractSocket::IPv6Protocol) {
            return info;
        }
        info.valid = true;
        info.version = 1;
        info.host = host;
        info.port = port;
        return info;
    }

    // host:port (single colon only so bare IPv6 without brackets does not misparse)
    const qsizetype firstColon = trimmed.indexOf(QLatin1Char(':'));
    const qsizetype lastColon = trimmed.lastIndexOf(QLatin1Char(':'));
    if (firstColon <= 0 || firstColon != lastColon) {
        return info;
    }

    const QString host = trimmed.left(firstColon).trimmed();
    const QString portText = trimmed.mid(firstColon + 1).trimmed();
    quint16 port = 0;
    if (!parsePortString(portText, &port) || !isValidDomainOrIpv4(host)) {
        return info;
    }

    info.valid = true;
    info.version = 1;
    info.host = host;
    info.port = port;
    return info;
}

bool isBase64UrlToken(const QString& token)
{
    if (token.isEmpty()) {
        return false;
    }
    for (const QChar ch : token) {
        const ushort c = ch.unicode();
        const bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '=';
        if (!ok) {
            return false;
        }
    }
    return true;
}

InviteInfo tryParseJsonInvite(const QString& base64Token)
{
    InviteInfo info;
    QString token = base64Token.trimmed();
    while (token.endsWith(QLatin1Char('/'))) {
        token.chop(1);
    }
    if (!isBase64UrlToken(token)) {
        return info;
    }

    QByteArray raw = token.toLatin1();
    const qsizetype remainder = raw.size() % 4;
    if (remainder == 1) {
        return info;
    }
    if (remainder > 0 && !raw.endsWith('=')) {
        raw.append(QByteArray(4 - remainder, '='));
    }
    const auto decodedResult = QByteArray::fromBase64Encoding(raw, QByteArray::Base64UrlEncoding | QByteArray::AbortOnBase64DecodingErrors);
    if (decodedResult.decodingStatus != QByteArray::Base64DecodingStatus::Ok) {
        return info;
    }

    QJsonParseError parseError{};
    const QJsonDocument doc = QJsonDocument::fromJson(decodedResult.decoded, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        return info;
    }

    const QJsonObject obj = doc.object();
    const auto readStr = [&obj](const QString& shortKey, const QString& fullKey) -> QString {
        if (obj.contains(shortKey) && obj.value(shortKey).isString()) {
            return obj.value(shortKey).toString().trimmed();
        }
        if (obj.contains(fullKey) && obj.value(fullKey).isString()) {
            return obj.value(fullKey).toString().trimmed();
        }
        return {};
    };

    QString host = stripBrackets(readStr(QStringLiteral("h"), QStringLiteral("host")));
    if (!isSafeHostToken(host)) {
        return info;
    }

    const QJsonValue portVal = obj.contains(QStringLiteral("p")) ? obj.value(QStringLiteral("p")) : obj.value(QStringLiteral("port"));
    qint64 portNum = 0;
    if (portVal.isDouble()) {
        const double d = portVal.toDouble();
        if (!std::isfinite(d) || d < 1.0 || d > 65535.0) {
            return info;
        }
        portNum = static_cast<qint64>(d);
        if (static_cast<double>(portNum) != d) {
            return info;
        }
    } else if (portVal.isString()) {
        quint16 parsedPort = 0;
        if (!parsePortString(portVal.toString().trimmed(), &parsedPort)) {
            return info;
        }
        portNum = parsedPort;
    } else {
        return info;
    }

    if (!isValidPortNumber(portNum)) {
        return info;
    }

    int version = 1;
    const QJsonValue versionVal =
        obj.contains(QStringLiteral("v")) ? obj.value(QStringLiteral("v")) : obj.value(QStringLiteral("version"));
    if (versionVal.isDouble()) {
        const int parsedVersion = versionVal.toInt(1);
        if (parsedVersion > 0) {
            version = parsedVersion;
        }
    }

    info.valid = true;
    info.version = version;
    info.host = host;
    info.port = static_cast<quint16>(portNum);
    info.mcVersion = readStr(QStringLiteral("mc"), QStringLiteral("mcVersion"));
    info.loader = readStr(QStringLiteral("l"), QStringLiteral("loader"));
    info.instanceName = readStr(QStringLiteral("i"), QStringLiteral("instanceName"));
    info.hostPlayer = readStr(QStringLiteral("u"), QStringLiteral("hostPlayer"));
    info.mode = readStr(QStringLiteral("m"), QStringLiteral("mode"));
    return info;
}

QString stripOuterQuotes(QString text)
{
    text = text.trimmed();
    if (text.size() >= 2) {
        const QChar first = text.front();
        const QChar last = text.back();
        if ((first == QLatin1Char('"') && last == QLatin1Char('"')) || (first == QLatin1Char('\'') && last == QLatin1Char('\''))) {
            text = text.mid(1, text.size() - 2).trimmed();
        }
    }
    return text;
}

}  // namespace

QString InviteInfo::hostPortString() const
{
    const QString cleaned = stripBrackets(host);
    if (cleaned.isEmpty()) {
        return {};
    }

    const QHostAddress addr(cleaned);
    const bool isIpv6 = (addr.protocol() == QAbstractSocket::IPv6Protocol) || cleaned.contains(QLatin1Char(':'));
    if (port == 0) {
        return isIpv6 ? QStringLiteral("[%1]").arg(cleaned) : cleaned;
    }
    return isIpv6 ? QStringLiteral("[%1]:%2").arg(cleaned).arg(port) : QStringLiteral("%1:%2").arg(cleaned).arg(port);
}

QString encodeInvite(const InviteInfo& info)
{
    const QString host = stripBrackets(info.host);
    if (!isSafeHostToken(host) || info.port == 0) {
        return {};
    }

    QJsonObject obj;
    obj.insert(QStringLiteral("v"), info.version > 0 ? info.version : 1);
    obj.insert(QStringLiteral("h"), host);
    obj.insert(QStringLiteral("p"), static_cast<int>(info.port));
    if (!info.mcVersion.trimmed().isEmpty()) {
        obj.insert(QStringLiteral("mc"), info.mcVersion.trimmed());
    }
    if (!info.loader.trimmed().isEmpty()) {
        obj.insert(QStringLiteral("l"), info.loader.trimmed());
    }
    if (!info.instanceName.trimmed().isEmpty()) {
        obj.insert(QStringLiteral("i"), info.instanceName.trimmed());
    }
    if (!info.hostPlayer.trimmed().isEmpty()) {
        obj.insert(QStringLiteral("u"), info.hostPlayer.trimmed());
    }
    if (!info.mode.trimmed().isEmpty()) {
        obj.insert(QStringLiteral("m"), info.mode.trimmed());
    }

    const QByteArray json = QJsonDocument(obj).toJson(QJsonDocument::Compact);
    const QByteArray encoded = json.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
    return QStringLiteral("faust://join/") + QString::fromLatin1(encoded);
}

InviteInfo parseInvite(const QString& input)
{
    const QString trimmed = stripOuterQuotes(input);
    if (trimmed.isEmpty()) {
        return {};
    }

    if (trimmed.startsWith(QStringLiteral("faust://"), Qt::CaseInsensitive)) {
        QString payload = trimmed.mid(8);  // after "faust://"

        if (payload.contains(QLatin1Char('?'))) {
            const QUrl url(trimmed);
            const QUrlQuery query(url);
            for (const QString& key : { QStringLiteral("invite"), QStringLiteral("code"), QStringLiteral("data") }) {
                if (query.hasQueryItem(key)) {
                    const QString val = query.queryItemValue(key);
                    InviteInfo parsed = tryParseJsonInvite(val);
                    if (parsed.valid) {
                        return parsed;
                    }
                    parsed = tryParseHostPort(val);
                    if (parsed.valid) {
                        return parsed;
                    }
                }
            }
            const qsizetype qIdx = payload.indexOf(QLatin1Char('?'));
            payload = payload.left(qIdx);
        }

        const qsizetype hashIdx = payload.indexOf(QLatin1Char('#'));
        if (hashIdx >= 0) {
            payload = payload.left(hashIdx);
        }

        if (payload.startsWith(QStringLiteral("join/"), Qt::CaseInsensitive)) {
            payload = payload.mid(5);
        }
        while (payload.startsWith(QLatin1Char('/'))) {
            payload.remove(0, 1);
        }
        while (payload.endsWith(QLatin1Char('/'))) {
            payload.chop(1);
        }

        if (InviteInfo parsed = tryParseJsonInvite(payload); parsed.valid) {
            return parsed;
        }
        return tryParseHostPort(payload);
    }

    if (InviteInfo parsed = tryParseHostPort(trimmed); parsed.valid) {
        return parsed;
    }
    return tryParseJsonInvite(trimmed);
}

int extractLanPortFromLogLine(const QString& line)
{
    if (line.isEmpty()) {
        return 0;
    }

    // Reject player chat lines containing [CHAT]; allow only Minecraft's own
    // "[System] [CHAT]" prefix when it is not followed by a "<Player>" message.
    const qsizetype chatIdx = line.indexOf(QStringLiteral("[CHAT]"), 0, Qt::CaseInsensitive);
    if (chatIdx >= 0) {
        if (!line.contains(QStringLiteral("[System] [CHAT]"), Qt::CaseInsensitive)) {
            return 0;
        }
        const QString afterChat = line.mid(chatIdx + 6).trimmed();
        if (afterChat.startsWith(QLatin1Char('<'))) {
            return 0;
        }
    }

    // Patterns stored with ASCII escapes to avoid MSVC narrow code page issues when /utf-8 is unset.
    // Anchored to line start, log4j "]: ", or "[System] [CHAT] " to prevent false matches inside prose.
    // 1. English MC: "Local game hosted on port (\d{1,5})"
    // 2. Russian MC: "Локальный сервер запущен на порту (\d{1,5})"
    // 3. Older English MC: "Started serving on (\d{1,5})"
    static const QRegularExpression kPatterns[] = {
        QRegularExpression(
            QStringLiteral("(?:^|:\\s+|\\[System\\]\\s+\\[CHAT\\]\\s+)Local\\s+game\\s+hosted\\s+on\\s+port\\s+(\\d{1,5})(?!\\d)"),
            QRegularExpression::CaseInsensitiveOption),
        QRegularExpression(
            QStringLiteral("(?:^|:\\s+|\\[System\\]\\s+\\[CHAT\\]\\s+)"
                           "\u041B\u043E\u043A\u0430\u043B\u044C\u043D\u044B\u0439\\s+"
                           "\u0441\u0435\u0440\u0432\u0435\u0440\\s+"
                           "\u0437\u0430\u043F\u0443\u0449\u0435\u043D\\s+"
                           "\u043D\u0430\\s+"
                           "\u043F\u043E\u0440\u0442\u0443\\s+(\\d{1,5})(?!\\d)"),
            QRegularExpression::CaseInsensitiveOption),
        QRegularExpression(QStringLiteral("(?:^|:\\s+|\\[System\\]\\s+\\[CHAT\\]\\s+)Started\\s+serving\\s+on\\s+(\\d{1,5})(?!\\d)"),
                           QRegularExpression::CaseInsensitiveOption),
    };

    for (const QRegularExpression& rx : kPatterns) {
        const QRegularExpressionMatch match = rx.match(line);
        if (!match.hasMatch()) {
            continue;
        }
        bool ok = false;
        const int port = match.captured(1).toInt(&ok);
        if (ok && isValidPortNumber(port)) {
            return port;
        }
        return 0;
    }

    return 0;
}

bool isPrivateOrCgnatIpv4(const QHostAddress& addr)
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

    // 0.0.0.0/8 (this network / unspecified)
    if (a == 0u) {
        return true;
    }
    // 10.0.0.0/8 (RFC1918)
    if (a == 10u) {
        return true;
    }
    // 100.64.0.0/10 (RFC6598 CGNAT)
    if (a == 100u && b >= 64u && b <= 127u) {
        return true;
    }
    // 127.0.0.0/8 (loopback)
    if (a == 127u) {
        return true;
    }
    // 169.254.0.0/16 (link-local)
    if (a == 169u && b == 254u) {
        return true;
    }
    // 172.16.0.0/12 (RFC1918)
    if (a == 172u && b >= 16u && b <= 31u) {
        return true;
    }
    // 192.168.0.0/16 (RFC1918)
    if (a == 192u && b == 168u) {
        return true;
    }
    // 198.18.0.0/15 (RFC2544 benchmarking / Fake-IP TUN proxies)
    if (a == 198u && (b == 18u || b == 19u)) {
        return true;
    }

    // Note: Radmin VPN (26.0.0.0/8) and Hamachi (25.0.0.0/8) are NOT RFC1918/CGNAT.
    return false;
}

bool isGlobalIpv6(const QHostAddress& addr)
{
    if (addr.protocol() != QAbstractSocket::IPv6Protocol) {
        return false;
    }
    if (addr.isNull() || addr.isLoopback() || addr.isLinkLocal() || addr.isMulticast()) {
        return false;
    }

    const Q_IPV6ADDR bytes = addr.toIPv6Address();
    // Exclude Teredo tunneling (2001:0000::/32)
    if (bytes[0] == 0x20u && bytes[1] == 0x01u && bytes[2] == 0x00u && bytes[3] == 0x00u) {
        return false;
    }
    // Global unicast IPv6: 2000::/3
    return (bytes[0] & 0xE0u) == 0x20u;
}

QString classifyInterfaceLabel(const QString& ifaceName, const QHostAddress& addr)
{
    const QString lower = ifaceName.toLower();

    if (addr.protocol() == QAbstractSocket::IPv6Protocol) {
        if (isGlobalIpv6(addr)) {
            return QStringLiteral("Global IPv6");
        }
        if (lower.contains(QStringLiteral("tailscale"))) {
            return QStringLiteral("Tailscale");
        }
        if (lower.contains(QStringLiteral("zerotier")) || lower.startsWith(QStringLiteral("zt"))) {
            return QStringLiteral("ZeroTier");
        }
        if (lower.contains(QStringLiteral("radmin"))) {
            return QStringLiteral("Radmin VPN");
        }
        if (lower.contains(QStringLiteral("hamachi"))) {
            return QStringLiteral("Hamachi");
        }
        return QStringLiteral("Local IPv6");
    }

    if (lower.contains(QStringLiteral("radmin"))) {
        return QStringLiteral("Radmin VPN");
    }
    if (lower.contains(QStringLiteral("tailscale"))) {
        return QStringLiteral("Tailscale");
    }
    if (lower.contains(QStringLiteral("zerotier")) || lower.startsWith(QStringLiteral("zt"))) {
        return QStringLiteral("ZeroTier");
    }
    if (lower.contains(QStringLiteral("hamachi"))) {
        return QStringLiteral("Hamachi");
    }

    if (addr.protocol() == QAbstractSocket::IPv4Protocol) {
        bool ok = false;
        const quint32 ip = addr.toIPv4Address(&ok);
        if (ok) {
            const quint32 a = (ip >> 24) & 0xFFu;
            const quint32 b = (ip >> 16) & 0xFFu;
            if (a == 26u) {
                return QStringLiteral("Radmin VPN");
            }
            if (a == 25u) {
                return QStringLiteral("Hamachi");
            }
            if (a == 100u && b >= 64u && b <= 127u) {
                return QStringLiteral("CGNAT");
            }
            if (a == 10u || (a == 172u && b >= 16u && b <= 31u) || (a == 192u && b == 168u)) {
                return QStringLiteral("Local LAN");
            }
            return QStringLiteral("Public IPv4");
        }
    }

    return QStringLiteral("Local LAN");
}

}  // namespace FaustLan
