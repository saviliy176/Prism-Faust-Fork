// SPDX-License-Identifier: GPL-3.0-only
#include "PackStore.h"

#include <archive.h>
#include <archive_entry.h>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLockFile>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QTemporaryDir>
#include <QUuid>
#include <QtEndian>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <memory>

#include "archive/ArchiveWriter.h"
#include "settings/INIFile.h"

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace SharedPacks {
namespace {
const QString StatePath = QStringLiteral(".faustpack/state.json");
const QString PendingPath = QStringLiteral(".faustpack/pending.json");
const QString ComponentsPath = QStringLiteral("mmc-pack.json");

bool linkLike(const QString& path)
{
    if (QFileInfo(path).isSymLink()) return true;
#ifdef Q_OS_WIN
    const auto wide = path.toStdWString();
    const DWORD attributes = GetFileAttributesW(wide.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
#else
    return false;
#endif
}

Result<QString> rootPath(const QString& root, bool mustExist = true)
{
    if (root.isEmpty() || !QDir::isAbsolutePath(root)) return std::unexpected{ QStringLiteral("The instance path must be absolute") };
    const QString clean = QDir::cleanPath(root);
    QFileInfo info(clean);
    if (QDir(clean).isRoot() || linkLike(clean) || (info.exists() && !info.isDir()) || (mustExist && !info.exists())) {
        return std::unexpected{ QStringLiteral("The instance directory is missing, linked or invalid") };
    }
    return clean;
}

Result<QString> safePath(const QString& root, const QString& relative)
{
    TRY(rootPath(root))
    if (relative.isEmpty() || relative.size() > 1024 || relative.contains('\\') || relative.contains(':') ||
        QDir::isAbsolutePath(relative) || QDir::cleanPath(relative) != relative) {
        return std::unexpected{ QStringLiteral("Unsafe instance-relative path") };
    }
    QString current = root;
    const auto segments = relative.split('/');
    for (int i = 0; i < segments.size(); ++i) {
        const auto& segment = segments[i];
        if (segment.isEmpty() || segment == QStringLiteral(".") || segment == QStringLiteral("..")) {
            return std::unexpected{ QStringLiteral("Unsafe instance-relative path segment") };
        }
        current = QDir(current).filePath(segment);
        const QFileInfo info(current);
        if (linkLike(current) || (i + 1 < segments.size() && info.exists() && !info.isDir())) {
            return std::unexpected{ QStringLiteral("Linked or non-directory path component: %1").arg(relative) };
        }
    }
    return current;
}

Result<> makeParent(const QString& root, const QString& relative)
{
    TRY_INTO(const auto path, safePath(root, relative))
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) return std::unexpected{ QStringLiteral("Could not create a pack directory") };
    TRY(safePath(root, relative))
    return {};
}

Result<QByteArray> readBytes(const QString& path, qint64 limit)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || file.size() < 0 || file.size() > limit) {
        return std::unexpected{ QStringLiteral("Could not read bounded pack data: %1").arg(path) };
    }
    const auto bytes = file.read(limit + 1);
    if (file.error() != QFileDevice::NoError || bytes.size() > limit || !file.atEnd()) {
        return std::unexpected{ QStringLiteral("Pack data is unreadable or oversized: %1").arg(path) };
    }
    return bytes;
}

Result<QJsonObject> readObject(const QString& path, qint64 limit = 4 * 1024 * 1024)
{
    TRY_INTO(const auto bytes, readBytes(path, limit))
    QJsonParseError error;
    const auto document = QJsonDocument::fromJson(bytes, &error);
    if (error.error != QJsonParseError::NoError || !document.isObject()) return std::unexpected{ QStringLiteral("Invalid pack JSON: %1").arg(path) };
    return document.object();
}

Result<> writeBytes(const QString& root, const QString& relative, const QByteArray& bytes)
{
    TRY(makeParent(root, relative))
    TRY_INTO(const auto path, safePath(root, relative))
    QSaveFile file(path);
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) {
        return std::unexpected{ QStringLiteral("Could not atomically write pack file: %1").arg(relative) };
    }
    return {};
}

Result<> writeObject(const QString& root, const QString& relative, const QJsonObject& object)
{
    return writeBytes(root, relative, QJsonDocument(object).toJson(QJsonDocument::Indented));
}

Result<> copyAtomic(const QString& source, const QString& root, const QString& relative)
{
    if (!QFileInfo(source).isFile() || linkLike(source)) return std::unexpected{ QStringLiteral("The source pack file is not regular") };
    QFile input(source);
    if (!input.open(QIODevice::ReadOnly) || input.size() > MaximumFileSize) return std::unexpected{ QStringLiteral("Could not read pack file for copying") };
    TRY(makeParent(root, relative))
    TRY_INTO(const auto destination, safePath(root, relative))
    QSaveFile output(destination);
    output.setDirectWriteFallback(false);
    if (!output.open(QIODevice::WriteOnly)) return std::unexpected{ QStringLiteral("Could not prepare file: %1").arg(relative) };
    qint64 size = 0;
    while (!input.atEnd()) {
        const auto bytes = input.read(64 * 1024);
        if (bytes.isEmpty() && input.error() != QFileDevice::NoError) return std::unexpected{ QStringLiteral("Read failed while copying a pack file") };
        size += bytes.size();
        if (size > MaximumFileSize || output.write(bytes) != bytes.size()) return std::unexpected{ QStringLiteral("Could not copy a bounded pack file") };
    }
    if (!output.commit()) return std::unexpected{ QStringLiteral("Could not commit pack file: %1").arg(relative) };
    return {};
}

Result<> removeFile(const QString& root, const QString& relative)
{
    TRY_INTO(const auto path, safePath(root, relative))
    const QFileInfo info(path);
    if (!info.exists()) return {};
    if (!info.isFile() || !QFile::remove(path)) return std::unexpected{ QStringLiteral("Could not remove a managed file: %1").arg(relative) };
    return {};
}

Result<QString> sourceFile(const QString& root, const QString& canonical)
{
    TRY(validateManagedPath(canonical))
    QString actual = canonical;
    if (canonical.startsWith(QStringLiteral("minecraft/"))) {
        const bool modern = QFileInfo(QDir(root).filePath(QStringLiteral("minecraft"))).isDir();
        const bool legacy = QFileInfo(QDir(root).filePath(QStringLiteral(".minecraft"))).isDir();
        if (modern && legacy) return std::unexpected{ QStringLiteral("The instance has both minecraft and .minecraft game directories") };
        if (!modern && legacy) actual = QStringLiteral(".minecraft/") + canonical.mid(10);
    }
    return safePath(root, actual);
}

Result<> checkConfig(const QString& path, const QByteArray& bytes)
{
    if (!path.startsWith(QStringLiteral("minecraft/config/"))) return {};
    static const QRegularExpression pattern(QStringLiteral("\\b(?:access[_-]?token|refresh[_-]?token|client[_-]?secret|api[_-]?key|password|authorization)\\b[\"']?\\s*[:=]\\s*[\"']?([^\\r\\n\"',;}]+)"), QRegularExpression::CaseInsensitiveOption);
    auto matches = pattern.globalMatch(QString::fromUtf8(bytes));
    while (matches.hasNext()) {
        const QString value = matches.next().captured(1).trimmed();
        if (!value.isEmpty() && value != QStringLiteral("null") && value != QStringLiteral("false") && value != QStringLiteral("0")) {
            return std::unexpected{ QStringLiteral("Configuration contains a credential-like value; exclude this file: %1").arg(path) };
        }
    }
    return {};
}

Result<std::unique_ptr<QLockFile>> lockRoot(const QString& root)
{
    TRY(rootPath(root))
    TRY(makeParent(root, QStringLiteral(".faustpack/operation.lock")))
    TRY_INTO(const auto path, safePath(root, QStringLiteral(".faustpack/operation.lock")))
    auto lock = std::make_unique<QLockFile>(path);
    lock->setStaleLockTime(30000);
    if (!lock->tryLock(0)) return std::unexpected{ QStringLiteral("Another shared-pack operation is using this instance") };
    return lock;
}

Result<> validateCode(const Manifest& manifest, const QString& code)
{
    TRY_INTO(const auto invitation, InviteCode::parse(code))
    if (invitation.repositoryId != manifest.repositoryId || invitation.packId != manifest.packId) {
        return std::unexpected{ QStringLiteral("The invitation does not identify this pack") };
    }
    return {};
}

Result<> preflightZip(const QString& path, int expectedEntries)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || file.size() < 22 || file.size() > MaximumArchiveSize) return std::unexpected{ QStringLiteral("The ZIP archive size is invalid") };
    const qint64 tailOffset = std::max<qint64>(0, file.size() - 65557);
    if (!file.seek(tailOffset)) return std::unexpected{ QStringLiteral("Could not seek within the ZIP archive") };
    const auto tail = file.read(65557);
    for (qsizetype position = tail.size() - 22; position >= 0; --position) {
        if (tail.mid(position, 4) != QByteArray("PK\x05\x06", 4)) continue;
        const auto* bytes = reinterpret_cast<const uchar*>(tail.constData() + position);
        const quint16 comment = qFromLittleEndian<quint16>(bytes + 20);
        if (position + 22 + comment != tail.size()) continue;
        const quint16 disk = qFromLittleEndian<quint16>(bytes + 4);
        const quint16 centralDisk = qFromLittleEndian<quint16>(bytes + 6);
        const quint16 diskCount = qFromLittleEndian<quint16>(bytes + 8);
        const quint16 count = qFromLittleEndian<quint16>(bytes + 10);
        const quint32 size = qFromLittleEndian<quint32>(bytes + 12);
        const quint32 offset = qFromLittleEndian<quint32>(bytes + 16);
        if (disk || centralDisk || diskCount != count || count == 65535 || size == 0xffffffffU || offset == 0xffffffffU ||
            count > MaximumFiles || count != expectedEntries || size > 16U * 1024 * 1024 ||
            quint64(offset) + quint64(size) > quint64(tailOffset + position)) {
            return std::unexpected{ QStringLiteral("Unsupported, oversized or inconsistent ZIP directory") };
        }
        return {};
    }
    return std::unexpected{ QStringLiteral("The ZIP end-of-directory record is missing") };
}

Result<> processArchive(const QString& path, const Manifest& manifest, const QString& extractRoot = {})
{
    TRY(manifest.validate())
    const QFileInfo info(path);
    if (!info.isFile() || linkLike(path) || info.size() != manifest.archiveSize) return std::unexpected{ QStringLiteral("The downloaded archive has an unexpected size or type") };
    TRY_INTO(const auto archiveHash, sha256File(path, MaximumArchiveSize))
    if (archiveHash != manifest.archiveSha256) return std::unexpected{ QStringLiteral("The downloaded ZIP checksum does not match") };
    TRY(preflightZip(path, manifest.files.size()))
    std::unique_ptr<archive, decltype(&archive_read_free)> reader(archive_read_new(), &archive_read_free);
    if (!reader) return std::unexpected{ QStringLiteral("Could not allocate the ZIP reader") };
    archive_read_support_filter_none(reader.get());
    archive_read_support_format_zip(reader.get());
    const auto wide = path.toStdWString();
    if (archive_read_open_filename_w(reader.get(), wide.c_str(), 64 * 1024) != ARCHIVE_OK) return std::unexpected{ QStringLiteral("Could not open the shared-pack ZIP") };
    QHash<QString, FileEntry> expected;
    for (const auto& file : manifest.files) expected.insert(file.path, file);
    QSet<QString> seen;
    archive_entry* entry = nullptr;
    int status = 0;
    while ((status = archive_read_next_header(reader.get(), &entry)) == ARCHIVE_OK) {
        const char* raw = archive_entry_pathname_utf8(entry);
        if (!raw) return std::unexpected{ QStringLiteral("A ZIP filename is not UTF-8") };
        const QString name = QString::fromUtf8(raw);
        TRY(validateManagedPath(name))
        if (name.contains(QChar::ReplacementCharacter) || !expected.contains(name) || seen.contains(name.toCaseFolded()) ||
            archive_entry_filetype(entry) != AE_IFREG || archive_entry_symlink(entry) || archive_entry_hardlink(entry) ||
            archive_entry_is_encrypted(entry) == 1) {
            return std::unexpected{ QStringLiteral("The ZIP contains an unexpected, linked, encrypted or duplicate file") };
        }
        seen.insert(name.toCaseFolded());
        const auto expectedFile = expected.value(name);
        if (archive_entry_size(entry) != expectedFile.size) return std::unexpected{ QStringLiteral("A ZIP entry size differs from its manifest") };
        std::unique_ptr<QSaveFile> output;
        if (!extractRoot.isEmpty()) {
            TRY(makeParent(extractRoot, name))
            TRY_INTO(const auto destination, safePath(extractRoot, name))
            output = std::make_unique<QSaveFile>(destination);
            output->setDirectWriteFallback(false);
            if (!output->open(QIODevice::WriteOnly)) return std::unexpected{ QStringLiteral("Could not stage a shared-pack file") };
        }
        QCryptographicHash hash(QCryptographicHash::Sha256);
        QByteArray configBytes;
        qint64 total = 0;
        char buffer[64 * 1024];
        la_ssize_t count = 0;
        while ((count = archive_read_data(reader.get(), buffer, sizeof buffer)) > 0) {
            if (total > expectedFile.size - count) return std::unexpected{ QStringLiteral("A ZIP entry expands beyond its declared size") };
            total += count;
            hash.addData(QByteArrayView(buffer, count));
            if (name.startsWith(QStringLiteral("minecraft/config/"))) configBytes.append(buffer, count);
            if (output && output->write(buffer, count) != count) return std::unexpected{ QStringLiteral("Could not write staged ZIP data") };
        }
        if (count < 0 || total != expectedFile.size || QString::fromLatin1(hash.result().toHex()) != expectedFile.sha256) {
            return std::unexpected{ QStringLiteral("A shared-pack file failed checksum or size verification: %1").arg(name) };
        }
        TRY(checkConfig(name, configBytes))
        if (output && !output->commit()) return std::unexpected{ QStringLiteral("Could not commit a staged shared-pack file") };
    }
    if (status != ARCHIVE_EOF || seen.size() != expected.size()) return std::unexpected{ QStringLiteral("The ZIP is incomplete or missing declared files") };
    return {};
}

QJsonObject sanitizedComponents(const QJsonObject& source)
{
    QJsonArray components;
    for (const auto value : source.value(QStringLiteral("components")).toArray()) {
        const auto object = value.toObject();
        QJsonObject component{ { QStringLiteral("uid"), object.value(QStringLiteral("uid")) },
            { QStringLiteral("version"), object.value(QStringLiteral("version")) } };
        if (object.contains(QStringLiteral("important"))) component.insert(QStringLiteral("important"), object.value(QStringLiteral("important")));
        components.append(component);
    }
    return { { QStringLiteral("formatVersion"), 1 }, { QStringLiteral("components"), components } };
}

bool validSnapshotId(const QString& id)
{
    static const QRegularExpression pattern(QStringLiteral("^[A-Za-z0-9-]{1,96}$"));
    return pattern.match(id).hasMatch();
}

bool snapshotPathAllowed(const QString& path)
{
    return path == StatePath || path == ComponentsPath || bool(validateManagedPath(path));
}

QStringList transactionPaths(const Manifest& before, const Manifest& after)
{
    QSet<QString> paths;
    for (const auto& file : before.files) paths.insert(file.path);
    for (const auto& file : after.files) paths.insert(file.path);
    QStringList result(paths.begin(), paths.end());
    result.sort();
    result.append(ComponentsPath);
    result.append(StatePath);
    return result;
}

Result<QJsonObject> snapshotObject(const QString& root, const QString& id, bool verifyFiles = true)
{
    if (!validSnapshotId(id)) return std::unexpected{ QStringLiteral("Invalid pack snapshot ID") };
    TRY_INTO(const auto path, safePath(root, QStringLiteral(".faustpack/backups/%1/snapshot.json").arg(id)))
    TRY_INTO(const auto object, readObject(path, 16 * 1024 * 1024))
    if (object.value(QStringLiteral("schemaVersion")).toInt() != 1 || object.value(QStringLiteral("id")).toString() != id ||
        !object.value(QStringLiteral("files")).isArray()) return std::unexpected{ QStringLiteral("Invalid pack snapshot metadata") };
    const auto files = object.value(QStringLiteral("files")).toArray();
    if (files.size() > 2 * MaximumFiles + 2) return std::unexpected{ QStringLiteral("Pack snapshot has too many records") };
    QSet<QString> seen;
    for (const auto value : files) {
        const auto record = value.toObject();
        const QString relative = record.value(QStringLiteral("path")).toString();
        if (!value.isObject() || !snapshotPathAllowed(relative) || seen.contains(relative.toCaseFolded()) || !record.value(QStringLiteral("exists")).isBool()) {
            return std::unexpected{ QStringLiteral("Unsafe or duplicate pack snapshot record") };
        }
        seen.insert(relative.toCaseFolded());
        if (record.value(QStringLiteral("exists")).toBool()) {
            TRY_INTO(const auto file, safePath(root, QStringLiteral(".faustpack/backups/%1/files/%2").arg(id, relative)))
            const double size = record.value(QStringLiteral("size")).toDouble(-1);
            if (!std::isfinite(size) || size < 0 || size > MaximumFileSize || std::floor(size) != size) return std::unexpected{ QStringLiteral("A snapshot file has an invalid size") };
            if (verifyFiles) {
                if (QFileInfo(file).size() != qint64(size)) return std::unexpected{ QStringLiteral("A snapshot file has an invalid size") };
                TRY_INTO(const auto hash, sha256File(file))
                if (hash != record.value(QStringLiteral("sha256")).toString()) return std::unexpected{ QStringLiteral("A snapshot file failed its checksum") };
            }
        }
    }
    if (!seen.contains(StatePath.toCaseFolded()) || !seen.contains(ComponentsPath.toCaseFolded())) return std::unexpected{ QStringLiteral("Snapshot is missing pack metadata") };
    return object;
}

Result<QString> makeSnapshot(const QString& root, const LocalState& current, const QStringList& paths)
{
    static std::atomic<unsigned> counter{0};
    const QString now = QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
    const QString id = QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyyMMddTHHmmsszzz")) + '-' +
        QString::number(counter.fetch_add(1)).rightJustified(8, '0') + '-' + QUuid::createUuid().toString(QUuid::Id128).left(8);
    QJsonArray records;
    for (const auto& relative : paths) {
        if (!snapshotPathAllowed(relative)) return std::unexpected{ QStringLiteral("Unsafe snapshot input path") };
        TRY_INTO(const auto source, safePath(root, relative))
        const QFileInfo info(source);
        QJsonObject record{ { QStringLiteral("path"), relative }, { QStringLiteral("exists"), info.exists() } };
        if (info.exists()) {
            if (!info.isFile()) return std::unexpected{ QStringLiteral("A managed snapshot input is not a regular file") };
            const QString destination = QStringLiteral(".faustpack/backups/%1/files/%2").arg(id, relative);
            TRY(copyAtomic(source, root, destination))
            TRY_INTO(const auto copy, safePath(root, destination))
            TRY_INTO(const auto hash, sha256File(copy))
            record.insert(QStringLiteral("sha256"), hash);
            record.insert(QStringLiteral("size"), double(QFileInfo(copy).size()));
        }
        records.append(record);
    }
    const QJsonObject metadata{ { QStringLiteral("schemaVersion"), 1 }, { QStringLiteral("id"), id }, { QStringLiteral("createdAt"), now },
        { QStringLiteral("title"), current.manifest.title }, { QStringLiteral("revision"), current.manifest.revision }, { QStringLiteral("files"), records } };
    TRY(writeObject(root, QStringLiteral(".faustpack/backups/%1/snapshot.json").arg(id), metadata))
    return id;
}

Result<> restoreSnapshot(const QString& root, const QString& id, const QSet<QString>& skip = {})
{
    TRY_INTO(const auto object, snapshotObject(root, id))
    for (const auto value : object.value(QStringLiteral("files")).toArray()) {
        const auto record = value.toObject();
        const QString relative = record.value(QStringLiteral("path")).toString();
        if (skip.contains(relative)) continue;
        TRY(safePath(root, relative))
    }
    for (const auto value : object.value(QStringLiteral("files")).toArray()) {
        const auto record = value.toObject();
        const QString relative = record.value(QStringLiteral("path")).toString();
        if (skip.contains(relative)) continue;
        if (record.value(QStringLiteral("exists")).toBool()) {
            TRY_INTO(const auto source, safePath(root, QStringLiteral(".faustpack/backups/%1/files/%2").arg(id, relative)))
            TRY(copyAtomic(source, root, relative))
        } else {
            TRY(removeFile(root, relative))
        }
    }
    return {};
}

Result<> recoverLocked(const QString& root)
{
    TRY_INTO(const auto path, safePath(root, PendingPath))
    if (!QFileInfo::exists(path)) return {};
    TRY_INTO(const auto pending, readObject(path, 4096))
    const QString id = pending.value(QStringLiteral("snapshotId")).toString();
    TRY(restoreSnapshot(root, id))
    TRY(removeFile(root, PendingPath))
    return {};
}

Result<> abortTransaction(const QString& root, const QString& snapshot, const QString& originalError)
{
    auto restore = restoreSnapshot(root, snapshot);
    if (!restore) return std::unexpected{ originalError + QStringLiteral("; recovery is pending: ") + restore.error() };
    auto remove = removeFile(root, PendingPath);
    if (!remove) return std::unexpected{ originalError + QStringLiteral("; recovery journal remains: ") + remove.error() };
    return std::unexpected{ originalError };
}
}

QJsonObject Diff::toJson() const
{
    return { { QStringLiteral("added"), QJsonArray::fromStringList(added) }, { QStringLiteral("changed"), QJsonArray::fromStringList(changed) },
        { QStringLiteral("removed"), QJsonArray::fromStringList(removed) }, { QStringLiteral("modifiedLocally"), QJsonArray::fromStringList(modifiedLocally) },
        { QStringLiteral("conflicts"), QJsonArray::fromStringList(conflicts) }, { QStringLiteral("componentsChanged"), componentsChanged } };
}

QJsonObject LocalState::toJson() const
{
    return { { QStringLiteral("schemaVersion"), 1 }, { QStringLiteral("manifest"), manifest.toJson() }, { QStringLiteral("code"), code },
        { QStringLiteral("installedAt"), installedAt }, { QStringLiteral("sourceRepository"), sourceRepository } };
}

QJsonObject Snapshot::toJson() const
{
    return { { QStringLiteral("id"), id }, { QStringLiteral("createdAt"), createdAt }, { QStringLiteral("title"), title }, { QStringLiteral("revision"), revision } };
}

Result<QStringList> PackStore::candidateFiles(const QString& instanceRoot)
{
    TRY_INTO(const auto root, rootPath(instanceRoot))
    const QString modern = QDir(root).filePath(QStringLiteral("minecraft"));
    const QString legacy = QDir(root).filePath(QStringLiteral(".minecraft"));
    if (QFileInfo(modern).isDir() && QFileInfo(legacy).isDir()) return std::unexpected{ QStringLiteral("Ambiguous game directories") };
    const QString game = QFileInfo(modern).isDir() ? modern : legacy;
    QStringList result;
    for (const auto folder : { "mods", "config", "resourcepacks", "shaderpacks" }) {
        const QString directory = QDir(game).filePath(QLatin1String(folder));
        if (!QFileInfo(directory).isDir() || linkLike(directory) || linkLike(game)) continue;
        QDirIterator it(directory, QDir::Files | QDir::NoDotAndDotDot | QDir::Hidden, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString file = it.next();
            if (linkLike(file)) continue;
            const QString canonical = QStringLiteral("minecraft/") + QDir(game).relativeFilePath(file);
            if (!validateManagedPath(canonical) || !sourceFile(root, canonical)) continue;
            result.append(canonical);
            if (result.size() > MaximumFiles) return std::unexpected{ QStringLiteral("Too many shareable instance files") };
        }
    }
    if (QFileInfo(QDir(root).filePath(QStringLiteral("icon.png"))).isFile() && !linkLike(QDir(root).filePath(QStringLiteral("icon.png")))) result.append(QStringLiteral("icon.png"));
    result.sort();
    return result;
}

Result<ExportedPack> PackStore::build(const QString& instanceRoot, const QStringList& selectedPaths, const BuildOptions& options, const QString& outputDirectory)
{
    TRY_INTO(const auto root, rootPath(instanceRoot))
    if (selectedPaths.size() > MaximumFiles) return std::unexpected{ QStringLiteral("Too many selected files") };
    if (!QDir::isAbsolutePath(outputDirectory) || !QDir().mkpath(outputDirectory) || linkLike(outputDirectory)) return std::unexpected{ QStringLiteral("Invalid export directory") };
    const QString archivePath = QDir(outputDirectory).filePath(QStringLiteral("faustpack.zip"));
    const QString manifestPath = QDir(outputDirectory).filePath(QStringLiteral("faustpack.json"));
    if (QFileInfo::exists(archivePath) || QFileInfo::exists(manifestPath)) return std::unexpected{ QStringLiteral("The export directory already contains a shared pack") };
    TRY_INTO(const auto componentPath, safePath(root, ComponentsPath))
    TRY_INTO(const auto components, readObject(componentPath))
    Manifest manifest;
    manifest.repositoryId = options.repositoryId;
    manifest.packId = options.packId.isEmpty() ? newPackId() : options.packId;
    manifest.revision = options.revision;
    manifest.title = options.title;
    manifest.description = options.description;
    manifest.serverAddress = options.serverAddress;
    manifest.coverPng = options.coverPng;
    manifest.components = sanitizedComponents(components);
    QSet<QString> seen;
    QStringList sorted = selectedPaths;
    qint64 totalSize = 0;
    sorted.sort();
    for (const auto& relative : sorted) {
        TRY(validateManagedPath(relative))
        if (seen.contains(relative.toCaseFolded())) return std::unexpected{ QStringLiteral("Duplicate selected pack path") };
        seen.insert(relative.toCaseFolded());
        TRY_INTO(const auto file, sourceFile(root, relative))
        const QFileInfo info(file);
        if (!info.isFile() || info.size() < 0 || info.size() > MaximumFileSize) return std::unexpected{ QStringLiteral("Selected file is missing or too large: %1").arg(relative) };
        if (totalSize > MaximumTotalSize - info.size()) return std::unexpected{ QStringLiteral("Selected files exceed 4 GiB") };
        totalSize += info.size();
        if (relative.startsWith(QStringLiteral("minecraft/config/"))) {
            TRY_INTO(const auto bytes, readBytes(file, 8 * 1024 * 1024))
            TRY(checkConfig(relative, bytes))
        }
        TRY_INTO(const auto hash, sha256File(file))
        manifest.files.append({ relative, info.size(), hash });
    }
    MMCZip::ArchiveWriter writer(archivePath);
    TRY(writer.open())
    for (const auto& entry : manifest.files) {
        TRY_INTO(const auto file, sourceFile(root, entry.path))
        TRY(writer.addFile(file, entry.path))
        if (QFileInfo(archivePath).size() > MaximumArchiveSize) return std::unexpected{ QStringLiteral("The exported ZIP exceeds 2 GiB") };
    }
    TRY(writer.close())
    manifest.archiveSize = QFileInfo(archivePath).size();
    TRY_INTO(manifest.archiveSha256, sha256File(archivePath, MaximumArchiveSize))
    TRY(manifest.validate())
    TRY(processArchive(archivePath, manifest))
    const auto bytes = manifest.toBytes();
    if (bytes.size() > 4 * 1024 * 1024) return std::unexpected{ QStringLiteral("The manifest exceeds 4 MiB") };
    TRY(writeBytes(outputDirectory, QStringLiteral("faustpack.json"), bytes))
    return ExportedPack{ manifest, manifestPath, archivePath };
}

Result<LocalState> PackStore::state(const QString& instanceRoot)
{
    TRY_INTO(const auto root, rootPath(instanceRoot))
    TRY_INTO(const auto path, safePath(root, StatePath))
    TRY_INTO(const auto object, readObject(path))
    if (object.value(QStringLiteral("schemaVersion")).toInt() != 1 || !object.value(QStringLiteral("manifest")).isObject()) return std::unexpected{ QStringLiteral("This instance has no valid shared-pack state") };
    TRY_INTO(const auto manifest, Manifest::fromJson(object.value(QStringLiteral("manifest")).toObject()))
    LocalState result{ manifest, object.value(QStringLiteral("code")).toString(), object.value(QStringLiteral("installedAt")).toString(), object.value(QStringLiteral("sourceRepository")).toString() };
    TRY(validateCode(manifest, result.code))
    return result;
}

Result<Diff> PackStore::diff(const QString& instanceRoot, const Manifest& next)
{
    TRY(next.validate())
    TRY_INTO(const auto current, state(instanceRoot))
    if (current.manifest.repositoryId != next.repositoryId || current.manifest.packId != next.packId) return std::unexpected{ QStringLiteral("The update belongs to a different shared pack") };
    QHash<QString, FileEntry> old;
    QHash<QString, FileEntry> wanted;
    QHash<QString, QString> oldCases;
    for (const auto& entry : current.manifest.files) old.insert(entry.path, entry);
    for (const auto& entry : current.manifest.files) oldCases.insert(entry.path.toCaseFolded(), entry.path);
    for (const auto& entry : next.files) wanted.insert(entry.path, entry);
    Diff result;
    result.componentsChanged = current.manifest.components != next.components;
    for (const auto& entry : current.manifest.files) {
        TRY_INTO(const auto file, safePath(instanceRoot, entry.path))
        if (!wanted.contains(entry.path)) result.removed.append(entry.path);
        if (!QFileInfo(file).isFile()) {
            result.modifiedLocally.append(entry.path);
        } else {
            TRY_INTO(const auto hash, sha256File(file))
            if (hash != entry.sha256) result.modifiedLocally.append(entry.path);
        }
    }
    for (const auto& entry : next.files) {
        if (oldCases.contains(entry.path.toCaseFolded()) && oldCases.value(entry.path.toCaseFolded()) != entry.path) {
            result.conflicts.append(entry.path);
            continue;
        }
        TRY_INTO(const auto file, safePath(instanceRoot, entry.path))
        if (!old.contains(entry.path)) {
            result.added.append(entry.path);
            if (QFileInfo::exists(file)) {
                if (!QFileInfo(file).isFile()) result.conflicts.append(entry.path);
                else {
                    TRY_INTO(const auto hash, sha256File(file))
                    if (hash != entry.sha256) result.conflicts.append(entry.path);
                }
            }
        } else if (old.value(entry.path).sha256 != entry.sha256 || old.value(entry.path).size != entry.size || result.modifiedLocally.contains(entry.path)) {
            result.changed.append(entry.path);
        }
    }
    return result;
}

Result<> PackStore::verifyArchive(const QString& archivePath, const Manifest& manifest)
{
    return processArchive(archivePath, manifest);
}

Result<> PackStore::install(const QString& instanceRoot, const QString& instanceName, const Manifest& manifest, const QString& archivePath,
                           const QString& code, const QString& sourceRepository)
{
    TRY(manifest.validate())
    TRY(validateCode(manifest, code))
    TRY_INTO(const auto root, rootPath(instanceRoot, false))
    const QString name = instanceName.trimmed();
    if (name.isEmpty() || name.size() > 128) return std::unexpected{ QStringLiteral("Choose an instance name between 1 and 128 characters") };
    for (QChar c : name) if (c.unicode() < 32) return std::unexpected{ QStringLiteral("The instance name contains control characters") };
    const QFileInfo target(root);
    if (target.exists() && !QDir(root).entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System).isEmpty()) {
        return std::unexpected{ QStringLiteral("The installation directory is not empty") };
    }
    const QString parent = target.absolutePath();
    if (!QDir().mkpath(parent) || linkLike(parent)) return std::unexpected{ QStringLiteral("The installation parent directory is invalid") };
    const QString lockName = QString::fromLatin1(QCryptographicHash::hash(root.toUtf8(), QCryptographicHash::Sha256).toHex().left(20));
    QLockFile lock(QDir(parent).filePath(QStringLiteral(".faustpack-install-%1.lock").arg(lockName)));
    if (!lock.tryLock(0)) return std::unexpected{ QStringLiteral("Another installation is using this destination") };
    QTemporaryDir stage(QDir(parent).filePath(QStringLiteral(".faustpack-install-XXXXXX")));
    if (!stage.isValid()) return std::unexpected{ QStringLiteral("Could not create the installation staging directory") };
    TRY(processArchive(archivePath, manifest, stage.path()))
    TRY(writeObject(stage.path(), ComponentsPath, manifest.components))
    INIFile settings;
    settings.set(QStringLiteral("ConfigVersion"), QStringLiteral("1.3"));
    settings.set(QStringLiteral("InstanceType"), QStringLiteral("OneSix"));
    settings.set(QStringLiteral("name"), name);
    settings.set(QStringLiteral("iconKey"), QStringLiteral("default"));
    if (!manifest.serverAddress.isEmpty()) settings.set(QStringLiteral("JoinServerOnLaunchAddress"), manifest.serverAddress);
    if (!settings.saveFile(QDir(stage.path()).filePath(QStringLiteral("instance.cfg")))) return std::unexpected{ QStringLiteral("Could not write the new instance settings") };
    const LocalState local{ manifest, code.trimmed().toUpper(), QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs), sourceRepository };
    TRY(writeObject(stage.path(), StatePath, local.toJson()))
    if (QFileInfo::exists(root)) {
        TRY(rootPath(root))
        if (!QDir(root).entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System).isEmpty() || !QDir().rmdir(root)) return std::unexpected{ QStringLiteral("The installation destination changed during staging") };
    }
    if (!QDir().rename(stage.path(), root)) return std::unexpected{ QStringLiteral("Could not atomically install the prepared instance") };
    stage.setAutoRemove(false);
    return {};
}

Result<QString> PackStore::update(const QString& instanceRoot, const Manifest& manifest, const QString& archivePath,
                                 const QString& code, const QString& sourceRepository)
{
    TRY(manifest.validate())
    TRY(validateCode(manifest, code))
    TRY_INTO(const auto root, rootPath(instanceRoot))
    TRY_INTO(auto&& lock, lockRoot(root))
    TRY(recoverLocked(root))
    TRY_INTO(const auto current, state(root))
    if (manifest.repositoryId != current.manifest.repositoryId || manifest.packId != current.manifest.packId || manifest.revision <= current.manifest.revision) {
        return std::unexpected{ QStringLiteral("An update must be a newer revision of the same shared pack") };
    }
    TRY_INTO(const auto plan, diff(root, manifest))
    if (!plan.conflicts.isEmpty()) return std::unexpected{ QStringLiteral("Unmanaged files conflict with the update: %1").arg(plan.conflicts.join(QStringLiteral(", "))) };
    QTemporaryDir stage;
    if (!stage.isValid()) return std::unexpected{ QStringLiteral("Could not create update staging") };
    TRY(processArchive(archivePath, manifest, stage.path()))
    const auto paths = transactionPaths(current.manifest, manifest);
    for (const auto& relative : paths) TRY(safePath(root, relative))
    TRY_INTO(const auto snapshot, makeSnapshot(root, current, paths))
    TRY(writeObject(root, PendingPath, { { QStringLiteral("schemaVersion"), 1 }, { QStringLiteral("snapshotId"), snapshot } }))
    const auto apply = [&]() -> Result<> {
        QSet<QString> nextPaths;
        for (const auto& entry : manifest.files) {
            nextPaths.insert(entry.path);
            TRY_INTO(const auto source, safePath(stage.path(), entry.path))
            TRY(copyAtomic(source, root, entry.path))
        }
        for (const auto& entry : current.manifest.files) if (!nextPaths.contains(entry.path)) TRY(removeFile(root, entry.path))
        TRY(writeObject(root, ComponentsPath, manifest.components))
        LocalState local{ manifest, code.trimmed().toUpper(), QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs), sourceRepository };
        TRY(writeObject(root, StatePath, local.toJson()))
        TRY(removeFile(root, PendingPath))
        return {};
    };
    if (const auto status = apply(); !status) {
        const auto aborted = abortTransaction(root, snapshot, status.error());
        return std::unexpected{ aborted.error() };
    }
    return snapshot;
}

Result<QList<Snapshot>> PackStore::snapshots(const QString& instanceRoot)
{
    TRY_INTO(const auto root, rootPath(instanceRoot))
    TRY_INTO(const auto directory, safePath(root, QStringLiteral(".faustpack/backups")))
    QList<Snapshot> result;
    const auto names = QDir(directory).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::Reversed);
    for (const auto& name : names) {
        auto object = snapshotObject(root, name, false);
        if (!object) continue;
        result.append({ name, object->value(QStringLiteral("createdAt")).toString(), object->value(QStringLiteral("title")).toString(), object->value(QStringLiteral("revision")).toInt() });
    }
    return result;
}

Result<> PackStore::rollback(const QString& instanceRoot, const QString& snapshotId)
{
    TRY_INTO(const auto root, rootPath(instanceRoot))
    TRY_INTO(auto&& lock, lockRoot(root))
    TRY(recoverLocked(root))
    TRY_INTO(const auto current, state(root))
    QString id = snapshotId;
    if (id.isEmpty()) {
        TRY_INTO(const auto available, snapshots(root))
        if (available.isEmpty()) return std::unexpected{ QStringLiteral("No shared-pack snapshot is available") };
        id = available.first().id;
    }
    TRY_INTO(const auto target, snapshotObject(root, id))
    TRY_INTO(const auto targetStatePath, safePath(root, QStringLiteral(".faustpack/backups/%1/files/%2").arg(id, StatePath)))
    TRY_INTO(const auto targetState, readObject(targetStatePath))
    TRY_INTO(const auto targetManifest, Manifest::fromJson(targetState.value(QStringLiteral("manifest")).toObject()))
    if (targetManifest.repositoryId != current.manifest.repositoryId || targetManifest.packId != current.manifest.packId) {
        return std::unexpected{ QStringLiteral("The snapshot belongs to another shared pack") };
    }
    QStringList paths;
    QSet<QString> currentPaths;
    for (const auto& entry : current.manifest.files) currentPaths.insert(entry.path);
    currentPaths.insert(StatePath);
    currentPaths.insert(ComponentsPath);
    QSet<QString> skip;
    for (const auto value : target.value(QStringLiteral("files")).toArray()) {
        const auto record = value.toObject();
        const QString relative = record.value(QStringLiteral("path")).toString();
        paths.append(relative);
        TRY_INTO(const auto actual, safePath(root, relative))
        if (!currentPaths.contains(relative) && QFileInfo::exists(actual)) {
            if (!record.value(QStringLiteral("exists")).toBool()) {
                skip.insert(relative);
            } else {
                TRY_INTO(const auto hash, sha256File(actual))
                if (hash != record.value(QStringLiteral("sha256")).toString()) return std::unexpected{ QStringLiteral("An unmanaged file conflicts with rollback: %1").arg(relative) };
            }
        }
    }
    for (const auto& relative : currentPaths) if (!paths.contains(relative)) paths.append(relative);
    paths.removeAll(ComponentsPath);
    paths.removeAll(StatePath);
    paths.append(ComponentsPath);
    paths.append(StatePath);
    TRY_INTO(const auto guard, makeSnapshot(root, current, paths))
    TRY(writeObject(root, PendingPath, { { QStringLiteral("schemaVersion"), 1 }, { QStringLiteral("snapshotId"), guard } }))
    auto result = restoreSnapshot(root, id, skip);
    if (result) {
        QSet<QString> restored;
        for (const auto& file : targetManifest.files) restored.insert(file.path);
        for (const auto& file : current.manifest.files) {
            if (!restored.contains(file.path)) {
                result = removeFile(root, file.path);
                if (!result) break;
            }
        }
    }
    if (result) result = removeFile(root, PendingPath);
    if (!result) return abortTransaction(root, guard, result.error());
    return {};
}

Result<> PackStore::recover(const QString& instanceRoot)
{
    TRY_INTO(const auto root, rootPath(instanceRoot))
    TRY_INTO(auto&& lock, lockRoot(root))
    return recoverLocked(root);
}
}
