// SPDX-License-Identifier: GPL-3.0-only
#include "SharedPack.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSet>
#include <cmath>
#include <limits>

namespace SharedPacks {
namespace {
bool safeText(const QString& value, int maximum, bool emptyAllowed = false)
{
    if (value.size() > maximum || (!emptyAllowed && value.trimmed().isEmpty())) {
        return false;
    }
    for (QChar c : value) {
        if (c.unicode() < 32 && c != '\n' && c != '\t') {
            return false;
        }
    }
    return !value.contains(QChar::Null);
}

bool validPackId(const QString& value)
{
    static const QRegularExpression pattern(QStringLiteral("^[A-Z0-9]{8}$"));
    return pattern.match(value).hasMatch();
}

bool validHash(const QString& value)
{
    static const QRegularExpression pattern(QStringLiteral("^[0-9a-f]{64}$"));
    return pattern.match(value).hasMatch();
}

Result<qint64> integer(const QJsonValue& value, qint64 maximum, const QString& field)
{
    if (!value.isDouble()) {
        return std::unexpected{ QStringLiteral("%1 must be an integer").arg(field) };
    }
    const double d = value.toDouble();
    if (!std::isfinite(d) || d < 0 || std::floor(d) != d || d > double(maximum)) {
        return std::unexpected{ QStringLiteral("%1 is outside its supported range").arg(field) };
    }
    return qint64(d);
}

Result<> validateComponents(const QJsonObject& object)
{
    if (object.value(QStringLiteral("formatVersion")).toInt(-1) != 1 || !object.value(QStringLiteral("components")).isArray()) {
        return std::unexpected{ QStringLiteral("The Minecraft component list is invalid") };
    }
    const auto components = object.value(QStringLiteral("components")).toArray();
    if (components.isEmpty() || components.size() > 64) {
        return std::unexpected{ QStringLiteral("The component list must contain between 1 and 64 components") };
    }
    QSet<QString> seen;
    bool minecraft = false;
    static const QRegularExpression uidPattern(QStringLiteral("^[A-Za-z0-9_.-]{1,128}$"));
    static const QRegularExpression versionPattern(QStringLiteral("^[A-Za-z0-9_.+@-]{1,128}$"));
    for (const auto value : components) {
        if (!value.isObject()) {
            return std::unexpected{ QStringLiteral("A Minecraft component is not an object") };
        }
        const auto component = value.toObject();
        const QString uid = component.value(QStringLiteral("uid")).toString();
        const QString version = component.value(QStringLiteral("version")).toString();
        if (!uidPattern.match(uid).hasMatch() || !versionPattern.match(version).hasMatch() || seen.contains(uid.toCaseFolded())) {
            return std::unexpected{ QStringLiteral("A Minecraft component has an invalid or duplicate identity") };
        }
        seen.insert(uid.toCaseFolded());
        minecraft = minecraft || uid == QStringLiteral("net.minecraft");
        for (auto it = component.begin(); it != component.end(); ++it) {
            static const QSet<QString> allowed = { QStringLiteral("uid"), QStringLiteral("version"), QStringLiteral("important") };
            if (!allowed.contains(it.key())) {
                return std::unexpected{ QStringLiteral("The shared component list contains unsupported settings") };
            }
        }
        if (component.contains(QStringLiteral("important")) && !component.value(QStringLiteral("important")).isBool()) {
            return std::unexpected{ QStringLiteral("Component importance must be a boolean") };
        }
    }
    if (!minecraft) {
        return std::unexpected{ QStringLiteral("The pack does not specify a Minecraft version") };
    }
    return {};
}
}

Result<> validateManagedPath(const QString& path)
{
    if (path.isEmpty() || path.size() > 240 || path.normalized(QString::NormalizationForm_C) != path || path.contains('\\') ||
        QDir::isAbsolutePath(path) || path.startsWith('/') || path.contains(':') || path.contains(QChar::Null)) {
        return std::unexpected{ QStringLiteral("Unsafe shared-pack path: %1").arg(path) };
    }
    const auto parts = path.split('/');
    static const QRegularExpression reserved(QStringLiteral("^(CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])(?:\\..*)?$"), QRegularExpression::CaseInsensitiveOption);
    for (const auto& part : parts) {
        if (part.isEmpty() || part == QStringLiteral(".") || part == QStringLiteral("..") || part.endsWith(' ') || part.endsWith('.') ||
            reserved.match(part).hasMatch()) {
            return std::unexpected{ QStringLiteral("Unsafe shared-pack path segment: %1").arg(path) };
        }
        for (QChar c : part) {
            if (c.unicode() < 32 || QStringLiteral("<>\"|?*").contains(c)) {
                return std::unexpected{ QStringLiteral("Unsupported shared-pack filename: %1").arg(path) };
            }
        }
    }
    bool allowed = path == QStringLiteral("icon.png");
    for (const auto& prefix : { "minecraft/mods/", "minecraft/config/", "minecraft/resourcepacks/", "minecraft/shaderpacks/" }) {
        allowed = allowed || path.startsWith(QLatin1String(prefix));
    }
    if (!allowed || (path.startsWith(QStringLiteral("minecraft/mods/")) && !path.endsWith(QStringLiteral(".jar"), Qt::CaseInsensitive))) {
        return std::unexpected{ QStringLiteral("This file is outside the shared-pack allowlist: %1").arg(path) };
    }
    static const QRegularExpression sensitive(QStringLiteral("(?:^|[/_.-])(accounts?|credentials?|passwords?|secrets?|tokens?|launcher_profiles)(?:[/_.-]|$)"), QRegularExpression::CaseInsensitiveOption);
    if (sensitive.match(path).hasMatch()) {
        return std::unexpected{ QStringLiteral("Credential or account files cannot be shared: %1").arg(path) };
    }
    return {};
}

QJsonObject FileEntry::toJson() const
{
    return { { QStringLiteral("path"), path }, { QStringLiteral("size"), double(size) }, { QStringLiteral("sha256"), sha256 } };
}

QString InviteCode::encode() const
{
    if (repositoryId == 0 || !validPackId(packId)) {
        return {};
    }
    return QStringLiteral("FAUST-%1-%2").arg(QString::number(repositoryId, 36).toUpper(), packId);
}

Result<InviteCode> InviteCode::parse(const QString& text)
{
    static const QRegularExpression pattern(QStringLiteral("^FAUST-([0-9A-Z]{1,13})-([0-9A-Z]{8})$"));
    const auto normalized = text.trimmed().toUpper();
    const auto match = pattern.match(normalized);
    if (!match.hasMatch()) {
        return std::unexpected{ QStringLiteral("Enter a code in the form FAUST-REPOSITORY-PACKID") };
    }
    bool ok = false;
    const quint64 id = match.captured(1).toULongLong(&ok, 36);
    if (!ok || id == 0) {
        return std::unexpected{ QStringLiteral("The invitation repository ID is invalid") };
    }
    return InviteCode{ id, match.captured(2) };
}

QString newPackId()
{
    const QString alphabet = QStringLiteral("ABCDEFGHJKLMNPQRSTUVWXYZ23456789");
    QString result;
    result.reserve(8);
    for (int i = 0; i < 8; ++i) {
        result.append(alphabet.at(QRandomGenerator::system()->bounded(int(alphabet.size()))));
    }
    return result;
}

Result<QString> sha256File(const QString& path, qint64 maximumSize)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || file.size() < 0 || file.size() > maximumSize) {
        return std::unexpected{ QStringLiteral("Could not read a bounded file: %1").arg(path) };
    }
    QCryptographicHash hash(QCryptographicHash::Sha256);
    qint64 total = 0;
    while (!file.atEnd()) {
        const auto bytes = file.read(64 * 1024);
        if (bytes.isEmpty() && file.error() != QFileDevice::NoError) {
            return std::unexpected{ QStringLiteral("A file read failed: %1").arg(path) };
        }
        total += bytes.size();
        if (total > maximumSize) {
            return std::unexpected{ QStringLiteral("The file grew beyond its supported size: %1").arg(path) };
        }
        hash.addData(bytes);
    }
    return QString::fromLatin1(hash.result().toHex());
}

Result<> Manifest::validate() const
{
    if (repositoryId == 0 || !validPackId(packId) || revision < 1 || revision > 1000000) {
        return std::unexpected{ QStringLiteral("Invalid shared-pack repository, ID or revision") };
    }
    if (!safeText(title, 128) || title.contains('\n') || title.contains('\r') || !safeText(description, 8192, true)) {
        return std::unexpected{ QStringLiteral("The pack title or description is invalid") };
    }
    if (!safeText(serverAddress, 255, true) || serverAddress.contains('\n') || serverAddress.contains('\r')) {
        return std::unexpected{ QStringLiteral("The server address is invalid") };
    }
    if (!coverPng.isEmpty()) {
        const QByteArray signature("\x89PNG\r\n\x1a\n", 8);
        if (coverPng.size() > 256 * 1024 || coverPng.size() < 33 || !coverPng.startsWith(signature) || coverPng.mid(12, 4) != "IHDR") {
            return std::unexpected{ QStringLiteral("The pack cover must be a bounded PNG image") };
        }
        const auto number = [this](int offset) {
            quint32 result = 0;
            for (int i = 0; i < 4; ++i) result = (result << 8) | quint8(coverPng[offset + i]);
            return result;
        };
        if (number(8) != 13 || number(16) == 0 || number(20) == 0 || number(16) > 640 || number(20) > 640) {
            return std::unexpected{ QStringLiteral("The pack cover dimensions exceed 640 by 640 pixels") };
        }
    }
    TRY(validateComponents(components))
    if (files.size() > MaximumFiles || archiveSize <= 0 || archiveSize > MaximumArchiveSize || !validHash(archiveSha256)) {
        return std::unexpected{ QStringLiteral("The pack archive metadata exceeds supported limits or is invalid") };
    }
    qint64 total = 0;
    QSet<QString> seen;
    QHash<QString, QString> directoryCases;
    for (const auto& file : files) {
        TRY(validateManagedPath(file.path))
        if (file.size < 0 || file.size > MaximumFileSize || !validHash(file.sha256) || seen.contains(file.path.toCaseFolded())) {
            return std::unexpected{ QStringLiteral("Invalid, oversized or duplicate pack file: %1").arg(file.path) };
        }
        if (file.path.startsWith(QStringLiteral("minecraft/config/")) && file.size > 8 * 1024 * 1024) {
            return std::unexpected{ QStringLiteral("A shared configuration file exceeds 8 MiB") };
        }
        if (total > MaximumTotalSize - file.size) {
            return std::unexpected{ QStringLiteral("The expanded pack exceeds 4 GiB") };
        }
        total += file.size;
        seen.insert(file.path.toCaseFolded());
        QString prefix;
        for (const auto& segment : file.path.split('/')) {
            prefix = prefix.isEmpty() ? segment : prefix + '/' + segment;
            const QString folded = prefix.toCaseFolded();
            if (directoryCases.contains(folded) && directoryCases.value(folded) != prefix) {
                return std::unexpected{ QStringLiteral("Pack paths contain a case-only alias") };
            }
            directoryCases.insert(folded, prefix);
        }
    }
    for (const auto& file : files) {
        QString parent = QFileInfo(file.path).path();
        while (parent != QStringLiteral(".") && !parent.isEmpty()) {
            if (seen.contains(parent.toCaseFolded())) {
                return std::unexpected{ QStringLiteral("A pack file is also another file's parent directory") };
            }
            parent = QFileInfo(parent).path();
        }
    }
    return {};
}

QJsonObject Manifest::toJson() const
{
    QJsonArray entries;
    for (const auto& file : files) {
        entries.append(file.toJson());
    }
    QJsonObject result{ { QStringLiteral("schemaVersion"), SchemaVersion }, { QStringLiteral("repositoryId"), QString::number(repositoryId) },
        { QStringLiteral("packId"), packId }, { QStringLiteral("revision"), revision }, { QStringLiteral("title"), title },
        { QStringLiteral("description"), description }, { QStringLiteral("components"), components }, { QStringLiteral("files"), entries },
        { QStringLiteral("archive"), QJsonObject{ { QStringLiteral("size"), double(archiveSize) }, { QStringLiteral("sha256"), archiveSha256 } } } };
    if (!serverAddress.isEmpty()) {
        result.insert(QStringLiteral("serverAddress"), serverAddress);
    }
    if (!coverPng.isEmpty()) result.insert(QStringLiteral("coverPng"), QString::fromLatin1(coverPng.toBase64()));
    return result;
}

QByteArray Manifest::toBytes() const
{
    return QJsonDocument(toJson()).toJson(QJsonDocument::Indented);
}

Result<Manifest> Manifest::fromJson(const QJsonObject& json)
{
    if (json.value(QStringLiteral("schemaVersion")).toInt(-1) != SchemaVersion) {
        return std::unexpected{ QStringLiteral("Unsupported shared-pack schema version") };
    }
    Manifest result;
    const auto repository = json.value(QStringLiteral("repositoryId"));
    bool idOk = false;
    if (repository.isString()) {
        result.repositoryId = repository.toString().toULongLong(&idOk, 10);
    } else {
        auto numeric = integer(repository, 9007199254740991LL, QStringLiteral("repositoryId"));
        if (numeric) {
            result.repositoryId = quint64(*numeric);
            idOk = true;
        }
    }
    if (!idOk) {
        return std::unexpected{ QStringLiteral("Invalid repository ID") };
    }
    TRY_INTO(const auto revisionNumber, integer(json.value(QStringLiteral("revision")), 1000000, QStringLiteral("revision")))
    result.revision = int(revisionNumber);
    result.packId = json.value(QStringLiteral("packId")).toString();
    result.title = json.value(QStringLiteral("title")).toString();
    result.description = json.value(QStringLiteral("description")).toString();
    if (!json.value(QStringLiteral("components")).isObject() || !json.value(QStringLiteral("files")).isArray() ||
        !json.value(QStringLiteral("archive")).isObject()) {
        return std::unexpected{ QStringLiteral("Shared-pack manifest fields have invalid types") };
    }
    result.components = json.value(QStringLiteral("components")).toObject();
    const auto entries = json.value(QStringLiteral("files")).toArray();
    if (entries.size() > MaximumFiles) {
        return std::unexpected{ QStringLiteral("Too many files in shared pack") };
    }
    for (const auto& value : entries) {
        if (!value.isObject()) {
            return std::unexpected{ QStringLiteral("A shared-pack file entry is invalid") };
        }
        const auto object = value.toObject();
        TRY_INTO(const auto size, integer(object.value(QStringLiteral("size")), MaximumFileSize, QStringLiteral("file.size")))
        result.files.append({ object.value(QStringLiteral("path")).toString(), size, object.value(QStringLiteral("sha256")).toString() });
    }
    const auto archive = json.value(QStringLiteral("archive")).toObject();
    TRY_INTO(result.archiveSize, integer(archive.value(QStringLiteral("size")), MaximumArchiveSize, QStringLiteral("archive.size")))
    result.archiveSha256 = archive.value(QStringLiteral("sha256")).toString();
    result.serverAddress = json.value(QStringLiteral("serverAddress")).toString();
    if (json.contains(QStringLiteral("coverPng"))) {
        const QString encoded = json.value(QStringLiteral("coverPng")).toString();
        if (!json.value(QStringLiteral("coverPng")).isString() || encoded.size() > 350000) {
            return std::unexpected{ QStringLiteral("The pack cover encoding is invalid") };
        }
        result.coverPng = QByteArray::fromBase64(encoded.toLatin1());
        if (QString::fromLatin1(result.coverPng.toBase64()) != encoded) {
            return std::unexpected{ QStringLiteral("The pack cover is not canonical base64") };
        }
    }
    TRY(result.validate())
    return result;
}

Result<Manifest> Manifest::fromBytes(const QByteArray& bytes)
{
    if (bytes.isEmpty() || bytes.size() > 4 * 1024 * 1024) {
        return std::unexpected{ QStringLiteral("Shared-pack manifest must be between 1 byte and 4 MiB") };
    }
    QJsonParseError error;
    const auto document = QJsonDocument::fromJson(bytes, &error);
    if (error.error != QJsonParseError::NoError || !document.isObject()) {
        return std::unexpected{ QStringLiteral("Shared-pack manifest is not a valid JSON object") };
    }
    return fromJson(document.object());
}
}
