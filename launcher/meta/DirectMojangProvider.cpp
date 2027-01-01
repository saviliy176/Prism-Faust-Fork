// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Prism Launcher - Minecraft Launcher
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, version 3.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include "DirectMojangProvider.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QMutexLocker>
#include <QUrl>
#include <algorithm>
#include <functional>

#include "Application.h"
#include "BuildConfig.h"
#include "FileSystem.h"
#include "Json.h"
#include "Version.h"
#include "meta/BaseEntity.h"
#include "net/ApiRequest.h"
#include "net/ChecksumValidator.h"
#include "net/NetJob.h"
#include "settings/SettingsObject.h"

namespace {

constexpr const char* kCacheRoot = "meta/mojang_direct";
constexpr const char* kFabricLoaderIndexUrl = "https://meta.fabricmc.net/v2/versions/loader";
constexpr const char* kFabricGameVersionsUrl = "https://meta.fabricmc.net/v2/versions/game";
constexpr const char* kFabricIntermediaryIndexUrl = "https://meta.fabricmc.net/v2/versions/intermediary";
constexpr const char* kFabricMavenUrl = "https://maven.fabricmc.net/";

constexpr const char* kQuiltLoaderIndexUrl = "https://meta.quiltmc.org/v3/versions/loader";
constexpr const char* kQuiltGameVersionsUrl = "https://meta.quiltmc.org/v3/versions/game";
constexpr const char* kQuiltHashedIndexUrl = "https://meta.quiltmc.org/v3/versions/hashed";
constexpr const char* kQuiltMavenUrl = "https://maven.quiltmc.org/repository/release/";

constexpr const char* kForgePromotionsUrl = "https://files.minecraftforge.net/net/minecraftforge/forge/promotions_slim.json";
constexpr const char* kNeoForgeReleasesUrl = "https://maven.neoforged.net/api/maven/versions/releases/net/neoforged/neoforge";
constexpr const char* kFallbackRefMcVersion = "1.21.4";

struct ManifestEntry {
    QString url;
    QString sha1;
    QString type;
    QString releaseTime;
};

struct MemoryCache {
    QMutex mutex;
    bool manifestLoaded = false;
    QString latestRelease;
    QHash<QString, ManifestEntry> manifestEntries;
    QString fabricRefMc;
    QString quiltRefMc;
};

MemoryCache& cache()
{
    static MemoryCache s_cache;
    return s_cache;
}

enum class EntityKind {
    None,
    Index,
    McIndex,
    McVersion,
    FabricLoaderIndex,
    FabricLoaderVersion,
    FabricIntermediaryIndex,
    FabricIntermediaryVersion,
    QuiltLoaderIndex,
    QuiltLoaderVersion,
    QuiltHashedIndex,
    QuiltHashedVersion,
    ForgeIndex,
    NeoForgeIndex,
};

struct ParsedEntity {
    EntityKind kind = EntityKind::None;
    QString version;
};

bool isSafeVersionSegment(const QString& ver)
{
    return !ver.isEmpty() && !ver.contains('/') && !ver.contains('\\') && !ver.contains(QStringLiteral(".."));
}

ParsedEntity parseEntityPath(const QString& localFilename)
{
    if (localFilename == QLatin1String("index.json")) {
        return { EntityKind::Index, {} };
    }
    if (localFilename == QLatin1String("net.minecraft/index.json")) {
        return { EntityKind::McIndex, {} };
    }
    if (localFilename == QLatin1String("net.fabricmc.fabric-loader/index.json")) {
        return { EntityKind::FabricLoaderIndex, {} };
    }
    if (localFilename == QLatin1String("net.fabricmc.intermediary/index.json")) {
        return { EntityKind::FabricIntermediaryIndex, {} };
    }
    if (localFilename == QLatin1String("org.quiltmc.quilt-loader/index.json")) {
        return { EntityKind::QuiltLoaderIndex, {} };
    }
    if (localFilename == QLatin1String("org.quiltmc.hashed/index.json")) {
        return { EntityKind::QuiltHashedIndex, {} };
    }
    if (localFilename == QLatin1String("net.minecraftforge/index.json")) {
        return { EntityKind::ForgeIndex, {} };
    }
    if (localFilename == QLatin1String("net.neoforged/index.json")) {
        return { EntityKind::NeoForgeIndex, {} };
    }

    auto extractVersion = [&](const QString& prefix, EntityKind kind) -> ParsedEntity {
        if (localFilename.startsWith(prefix) && localFilename.endsWith(QLatin1String(".json"))) {
            const QString ver = localFilename.mid(prefix.size(), localFilename.size() - prefix.size() - 5);
            if (isSafeVersionSegment(ver)) {
                return { kind, ver };
            }
        }
        return {};
    };

    if (auto p = extractVersion(QStringLiteral("net.minecraft/"), EntityKind::McVersion); p.kind != EntityKind::None) {
        return p;
    }
    if (auto p = extractVersion(QStringLiteral("net.fabricmc.fabric-loader/"), EntityKind::FabricLoaderVersion);
        p.kind != EntityKind::None) {
        return p;
    }
    if (auto p = extractVersion(QStringLiteral("net.fabricmc.intermediary/"), EntityKind::FabricIntermediaryVersion);
        p.kind != EntityKind::None) {
        return p;
    }
    if (auto p = extractVersion(QStringLiteral("org.quiltmc.quilt-loader/"), EntityKind::QuiltLoaderVersion);
        p.kind != EntityKind::None) {
        return p;
    }
    if (auto p = extractVersion(QStringLiteral("org.quiltmc.hashed/"), EntityKind::QuiltHashedVersion); p.kind != EntityKind::None) {
        return p;
    }

    return {};
}

QString cacheFilePath(const QString& relativePath)
{
    return QDir(QString::fromLatin1(kCacheRoot)).absoluteFilePath(relativePath);
}

QString isoUtcNow()
{
    return QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
}

QUrl prismMetaIndexUrl(const QString& uid)
{
    QString metaOverride;
    if (APPLICATION && APPLICATION->settings()) {
        metaOverride = APPLICATION->settings()->get(QStringLiteral("MetaURLOverride")).toString().trimmed();
    }
    const QUrl base = metaOverride.isEmpty() ? QUrl(BuildConfig.META_URL) : QUrl(metaOverride);
    return base.resolved(QUrl(uid + QStringLiteral("/index.json")));
}

QJsonObject buildSyntheticIndex()
{
    QJsonArray packages;
    auto addPkg = [&packages](const char* uid, const char* name) {
        QJsonObject obj;
        obj.insert(QStringLiteral("uid"), QString::fromLatin1(uid));
        obj.insert(QStringLiteral("name"), QString::fromLatin1(name));
        packages.append(obj);
    };

    addPkg("net.minecraft", "Minecraft");
    addPkg("net.fabricmc.fabric-loader", "Fabric Loader");
    addPkg("net.fabricmc.intermediary", "Intermediary Mappings");
    addPkg("org.quiltmc.quilt-loader", "Quilt Loader");
    addPkg("org.quiltmc.hashed", "Hashed Mappings");
    addPkg("net.minecraftforge", "Forge");
    addPkg("net.neoforged", "NeoForge");

    QJsonObject root;
    root.insert(QStringLiteral("formatVersion"), 1);
    root.insert(QStringLiteral("packages"), packages);
    return root;
}

Result<QJsonObject> parseAndCacheMojangManifest(const QByteArray& rawData, bool saveToDisk)
{
    TRY_INTO(const auto manifestObj, Json::requireObject(rawData, QStringLiteral("version_manifest_v2.json")));
    TRY_INTO(const auto versionsArr, Json::requireArray(manifestObj, QStringLiteral("versions")));

    QString latestRelease;
    if (manifestObj.contains(QStringLiteral("latest")) && manifestObj.value(QStringLiteral("latest")).isObject()) {
        latestRelease = manifestObj.value(QStringLiteral("latest")).toObject().value(QStringLiteral("release")).toString();
    }

    QHash<QString, ManifestEntry> entries;
    entries.reserve(versionsArr.size());

    QJsonArray convertedVersions;
    for (const auto& val : versionsArr) {
        if (!val.isObject()) {
            continue;
        }
        const QJsonObject vObj = val.toObject();
        const QString id = vObj.value(QStringLiteral("id")).toString();
        const QString url = vObj.value(QStringLiteral("url")).toString();
        const QString releaseTime = vObj.value(QStringLiteral("releaseTime")).toString();
        const QString type = vObj.value(QStringLiteral("type")).toString();
        const QString sha1 = vObj.value(QStringLiteral("sha1")).toString();

        if (id.isEmpty() || url.isEmpty() || releaseTime.isEmpty()) {
            continue;
        }

        entries.insert(id, ManifestEntry{ .url = url, .sha1 = sha1, .type = type, .releaseTime = releaseTime });

        QJsonObject outVer;
        outVer.insert(QStringLiteral("version"), id);
        outVer.insert(QStringLiteral("type"), type);
        outVer.insert(QStringLiteral("releaseTime"), releaseTime);
        outVer.insert(QStringLiteral("recommended"), !latestRelease.isEmpty() && id == latestRelease);
        convertedVersions.append(outVer);
    }

    if (convertedVersions.isEmpty()) {
        return std::unexpected(QStringLiteral("Mojang version manifest contains no valid versions"));
    }

    if (saveToDisk) {
        const QString diskPath = cacheFilePath(QStringLiteral("manifest_v2.json"));
        if (auto writeRes = FS::write(diskPath, rawData); !writeRes) {
            qWarning() << "Failed to write Mojang manifest cache:" << diskPath << writeRes.error();
        }
    }

    {
        QMutexLocker lock(&cache().mutex);
        cache().manifestEntries = std::move(entries);
        cache().latestRelease = latestRelease;
        cache().manifestLoaded = true;
    }

    QJsonObject result;
    result.insert(QStringLiteral("formatVersion"), 1);
    result.insert(QStringLiteral("uid"), QStringLiteral("net.minecraft"));
    result.insert(QStringLiteral("name"), QStringLiteral("Minecraft"));
    result.insert(QStringLiteral("versions"), convertedVersions);
    return result;
}

QJsonObject buildMojangVersionListFromMemory()
{
    QMutexLocker lock(&cache().mutex);
    QJsonArray convertedVersions;
    for (auto it = cache().manifestEntries.cbegin(); it != cache().manifestEntries.cend(); ++it) {
        QJsonObject outVer;
        outVer.insert(QStringLiteral("version"), it.key());
        outVer.insert(QStringLiteral("type"), it.value().type);
        outVer.insert(QStringLiteral("releaseTime"), it.value().releaseTime);
        outVer.insert(QStringLiteral("recommended"), !cache().latestRelease.isEmpty() && it.key() == cache().latestRelease);
        convertedVersions.append(outVer);
    }

    QJsonObject result;
    result.insert(QStringLiteral("formatVersion"), 1);
    result.insert(QStringLiteral("uid"), QStringLiteral("net.minecraft"));
    result.insert(QStringLiteral("name"), QStringLiteral("Minecraft"));
    result.insert(QStringLiteral("versions"), convertedVersions);
    return result;
}

Result<QJsonObject> convertMojangVersionJson(const QByteArray& rawData, const QString& version)
{
    TRY_INTO(const auto src, Json::requireObject(rawData, QStringLiteral("net.minecraft/%1.json").arg(version)));

    QJsonObject out;
    out.insert(QStringLiteral("formatVersion"), 1);
    out.insert(QStringLiteral("uid"), QStringLiteral("net.minecraft"));
    out.insert(QStringLiteral("name"), QStringLiteral("Minecraft"));
    out.insert(QStringLiteral("version"), version);
    out.insert(QStringLiteral("order"), -2);

    static const QStringList kCopyKeys = {
        QStringLiteral("id"),
        QStringLiteral("mainClass"),
        QStringLiteral("type"),
        QStringLiteral("assets"),
        QStringLiteral("assetIndex"),
        QStringLiteral("downloads"),
        QStringLiteral("libraries"),
        QStringLiteral("releaseTime"),
        QStringLiteral("time"),
        QStringLiteral("minimumLauncherVersion"),
    };
    for (const auto& key : kCopyKeys) {
        if (src.contains(key)) {
            out.insert(key, src.value(key));
        }
    }

    if (!out.contains(QStringLiteral("releaseTime")) || out.value(QStringLiteral("releaseTime")).toString().isEmpty()) {
        out.insert(QStringLiteral("releaseTime"), isoUtcNow());
    }

    if (src.contains(QStringLiteral("minecraftArguments")) && src.value(QStringLiteral("minecraftArguments")).isString()) {
        out.insert(QStringLiteral("minecraftArguments"), src.value(QStringLiteral("minecraftArguments")).toString());
    } else if (src.contains(QStringLiteral("arguments")) && src.value(QStringLiteral("arguments")).isObject()) {
        const QJsonObject argsObj = src.value(QStringLiteral("arguments")).toObject();
        if (argsObj.contains(QStringLiteral("game")) && argsObj.value(QStringLiteral("game")).isArray()) {
            QStringList flatArgs;
            for (const auto& item : argsObj.value(QStringLiteral("game")).toArray()) {
                if (item.isString()) {
                    flatArgs.append(item.toString());
                }
            }
            if (!flatArgs.isEmpty()) {
                out.insert(QStringLiteral("minecraftArguments"), flatArgs.join(QLatin1Char(' ')));
            }
        }
    }

    if (src.contains(QStringLiteral("javaVersion")) && src.value(QStringLiteral("javaVersion")).isObject()) {
        const QJsonObject javaObj = src.value(QStringLiteral("javaVersion")).toObject();
        if (javaObj.contains(QStringLiteral("majorVersion")) && javaObj.value(QStringLiteral("majorVersion")).isDouble()) {
            out.insert(QStringLiteral("compatibleJavaMajors"), QJsonArray{ javaObj.value(QStringLiteral("majorVersion")).toInt() });
        }
        if (javaObj.contains(QStringLiteral("component")) && javaObj.value(QStringLiteral("component")).isString()) {
            out.insert(QStringLiteral("compatibleJavaName"), javaObj.value(QStringLiteral("component")).toString());
        }
    }

    return out;
}

bool isStableLoaderVersion(const QJsonObject& obj, const QString& version)
{
    if (obj.contains(QStringLiteral("stable")) && obj.value(QStringLiteral("stable")).isBool()) {
        return obj.value(QStringLiteral("stable")).toBool();
    }
    return !version.contains(QLatin1String("-beta"), Qt::CaseInsensitive) &&
           !version.contains(QLatin1String("-alpha"), Qt::CaseInsensitive) &&
           !version.contains(QLatin1String("-pre"), Qt::CaseInsensitive) &&
           !version.contains(QLatin1String("-rc"), Qt::CaseInsensitive);
}

Result<QJsonObject> convertLoaderIndexArray(const QByteArray& rawData,
                                            const QString& uid,
                                            const QString& name,
                                            bool markVolatileWithMcReq)
{
    TRY_INTO(const auto arr, Json::requireArray(rawData, uid + QStringLiteral("/index.json")));

    const QDateTime baseTime = QDateTime::currentDateTimeUtc();
    bool markedRecommended = false;
    QJsonArray versionsOut;

    for (qsizetype i = 0; i < arr.size(); ++i) {
        if (!arr.at(i).isObject()) {
            continue;
        }
        const QJsonObject entry = arr.at(i).toObject();
        const QString version = entry.value(QStringLiteral("version")).toString();
        if (version.isEmpty()) {
            continue;
        }

        const bool stable = isStableLoaderVersion(entry, version);
        const bool recommended = !markVolatileWithMcReq && stable && !markedRecommended;
        if (recommended) {
            markedRecommended = true;
        }

        QJsonObject outVer;
        outVer.insert(QStringLiteral("version"), version);
        outVer.insert(QStringLiteral("type"), stable ? QStringLiteral("release") : QStringLiteral("snapshot"));
        outVer.insert(QStringLiteral("releaseTime"), baseTime.addSecs(-static_cast<qint64>(i)).toString(Qt::ISODate));
        outVer.insert(QStringLiteral("recommended"), recommended);

        if (markVolatileWithMcReq) {
            outVer.insert(QStringLiteral("volatile"), true);
            QJsonObject mcReq;
            mcReq.insert(QStringLiteral("uid"), QStringLiteral("net.minecraft"));
            mcReq.insert(QStringLiteral("equals"), version);
            outVer.insert(QStringLiteral("requires"), QJsonArray{ mcReq });
        }

        versionsOut.append(outVer);
    }

    if (versionsOut.isEmpty()) {
        return std::unexpected(QStringLiteral("No valid versions returned for %1").arg(uid));
    }

    QJsonObject result;
    result.insert(QStringLiteral("formatVersion"), 1);
    result.insert(QStringLiteral("uid"), uid);
    result.insert(QStringLiteral("name"), name);
    result.insert(QStringLiteral("versions"), versionsOut);
    return result;
}

QString pickRefMcVersion(const QByteArray& rawData)
{
    auto arrRes = Json::requireArray(rawData, QStringLiteral("game versions"));
    if (!arrRes) {
        return QString::fromLatin1(kFallbackRefMcVersion);
    }
    QString firstAny;
    for (const auto& val : *arrRes) {
        if (!val.isObject()) {
            continue;
        }
        const QJsonObject obj = val.toObject();
        const QString ver = obj.value(QStringLiteral("version")).toString();
        if (ver.isEmpty()) {
            continue;
        }
        if (firstAny.isEmpty()) {
            firstAny = ver;
        }
        if (obj.value(QStringLiteral("stable")).toBool()) {
            return ver;
        }
    }
    return firstAny.isEmpty() ? QString::fromLatin1(kFallbackRefMcVersion) : firstAny;
}

Result<QJsonObject> convertLoaderProfileJson(const QByteArray& rawData,
                                             const QString& uid,
                                             const QString& name,
                                             const QString& version,
                                             const QString& requiresUid,
                                             const QStringList& stripPrefixes)
{
    TRY_INTO(const auto profile, Json::requireObject(rawData, QStringLiteral("%1/%2.json").arg(uid, version)));

    QJsonObject out;
    out.insert(QStringLiteral("formatVersion"), 1);
    out.insert(QStringLiteral("uid"), uid);
    out.insert(QStringLiteral("name"), name);
    out.insert(QStringLiteral("version"), version);
    out.insert(QStringLiteral("order"), 10);
    out.insert(QStringLiteral("type"), QStringLiteral("release"));

    const QString relTime = profile.value(QStringLiteral("releaseTime")).toString();
    out.insert(QStringLiteral("releaseTime"), relTime.isEmpty() ? isoUtcNow() : relTime);

    if (profile.contains(QStringLiteral("mainClass"))) {
        out.insert(QStringLiteral("mainClass"), profile.value(QStringLiteral("mainClass")));
    }

    QJsonObject req;
    req.insert(QStringLiteral("uid"), requiresUid);
    out.insert(QStringLiteral("requires"), QJsonArray{ req });

    QJsonArray libsOut;
    if (profile.contains(QStringLiteral("libraries")) && profile.value(QStringLiteral("libraries")).isArray()) {
        for (const auto& libVal : profile.value(QStringLiteral("libraries")).toArray()) {
            if (!libVal.isObject()) {
                continue;
            }
            const QJsonObject libObj = libVal.toObject();
            const QString libName = libObj.value(QStringLiteral("name")).toString();
            bool skip = false;
            for (const auto& prefix : stripPrefixes) {
                if (libName.startsWith(prefix)) {
                    skip = true;
                    break;
                }
            }
            if (!skip) {
                libsOut.append(libObj);
            }
        }
    }
    out.insert(QStringLiteral("libraries"), libsOut);
    return out;
}

QJsonObject buildSyntheticMappingVersion(const QString& uid,
                                         const QString& name,
                                         const QString& mcVersion,
                                         const QString& mavenCoordinate,
                                         const QString& mavenUrl)
{
    QJsonObject mcReq;
    mcReq.insert(QStringLiteral("uid"), QStringLiteral("net.minecraft"));
    mcReq.insert(QStringLiteral("equals"), mcVersion);

    QJsonArray libs;
    bool skipHashedJar = false;
    if (uid == QLatin1String("org.quiltmc.hashed")) {
        const QString firstSeg = mcVersion.section(QLatin1Char('.'), 0, 0);
        bool ok = false;
        const int major = firstSeg.toInt(&ok);
        if (ok && major >= 26) {
            skipHashedJar = true;
        }
    }
    if (!skipHashedJar) {
        QJsonObject lib;
        lib.insert(QStringLiteral("name"), mavenCoordinate);
        lib.insert(QStringLiteral("url"), mavenUrl);
        libs.append(lib);
    }

    QJsonObject out;
    out.insert(QStringLiteral("formatVersion"), 1);
    out.insert(QStringLiteral("uid"), uid);
    out.insert(QStringLiteral("name"), name);
    out.insert(QStringLiteral("version"), mcVersion);
    out.insert(QStringLiteral("order"), 11);
    out.insert(QStringLiteral("volatile"), true);
    out.insert(QStringLiteral("type"), QStringLiteral("release"));
    out.insert(QStringLiteral("releaseTime"), isoUtcNow());
    out.insert(QStringLiteral("requires"), QJsonArray{ mcReq });
    out.insert(QStringLiteral("libraries"), libs);
    return out;
}

Result<QJsonObject> convertForgePromotionsToVersionList(const QByteArray& rawData)
{
    TRY_INTO(const auto root, Json::requireObject(rawData, QStringLiteral("promotions_slim.json")));
    TRY_INTO(const auto promos, Json::requireObject(root, QStringLiteral("promos")));

    struct ForgeEntry {
        QString mcVersion;
        QString forgeVersion;
        bool recommended = false;
    };

    QHash<QString, ForgeEntry> deduped;
    for (auto it = promos.constBegin(); it != promos.constEnd(); ++it) {
        const QString key = it.key();
        const QString forgeVer = it.value().toString();
        if (forgeVer.isEmpty()) {
            continue;
        }

        QString mcVer;
        bool recommended = false;
        if (key.endsWith(QLatin1String("-recommended"))) {
            mcVer = key.left(key.size() - 12);
            recommended = true;
        } else if (key.endsWith(QLatin1String("-latest"))) {
            mcVer = key.left(key.size() - 7);
        } else {
            continue;
        }

        if (mcVer.isEmpty()) {
            continue;
        }

        auto existing = deduped.find(forgeVer);
        if (existing == deduped.end()) {
            deduped.insert(forgeVer, ForgeEntry{ .mcVersion = mcVer, .forgeVersion = forgeVer, .recommended = recommended });
        } else if (recommended) {
            existing->recommended = true;
        }
    }

    QList<ForgeEntry> entries = deduped.values();
    if (entries.isEmpty()) {
        return std::unexpected(QStringLiteral("Forge promotions JSON contains no versions"));
    }

    std::ranges::sort(entries, [](const ForgeEntry& a, const ForgeEntry& b) {
        const ::Version mcA(a.mcVersion);
        const ::Version mcB(b.mcVersion);
        if (mcA != mcB) {
            return mcA > mcB;
        }
        return ::Version(a.forgeVersion) > ::Version(b.forgeVersion);
    });

    const QDateTime baseTime = QDateTime::currentDateTimeUtc();
    QJsonArray versionsOut;
    for (qsizetype i = 0; i < entries.size(); ++i) {
        const auto& e = entries.at(i);
        QJsonObject mcReq;
        mcReq.insert(QStringLiteral("uid"), QStringLiteral("net.minecraft"));
        mcReq.insert(QStringLiteral("equals"), e.mcVersion);

        QJsonObject outVer;
        outVer.insert(QStringLiteral("version"), e.forgeVersion);
        outVer.insert(QStringLiteral("type"), QStringLiteral("release"));
        outVer.insert(QStringLiteral("recommended"), e.recommended);
        outVer.insert(QStringLiteral("releaseTime"), baseTime.addSecs(-static_cast<qint64>(i)).toString(Qt::ISODate));
        outVer.insert(QStringLiteral("requires"), QJsonArray{ mcReq });
        versionsOut.append(outVer);
    }

    QJsonObject result;
    result.insert(QStringLiteral("formatVersion"), 1);
    result.insert(QStringLiteral("uid"), QStringLiteral("net.minecraftforge"));
    result.insert(QStringLiteral("name"), QStringLiteral("Forge"));
    result.insert(QStringLiteral("versions"), versionsOut);
    return result;
}

QString deriveMcVersionForNeoForge(const QString& neoVersion)
{
    const QString core = neoVersion.section(QLatin1Char('-'), 0, 0);
    const QStringList parts = core.split(QLatin1Char('.'));
    if (parts.size() < 2) {
        return {};
    }

    bool okMaj = false;
    bool okMin = false;
    const int maj = parts.at(0).toInt(&okMaj);
    const int min = parts.at(1).toInt(&okMin);
    if (!okMaj || !okMin) {
        return {};
    }

    if (maj == 47) {
        return QStringLiteral("1.20.1");
    }
    if (maj >= 20 && maj < 26) {
        return min == 0 ? QStringLiteral("1.%1").arg(maj) : QStringLiteral("1.%1.%2").arg(maj).arg(min);
    }
    if (maj >= 26) {
        if (parts.size() >= 3) {
            bool okPatch = false;
            const int patch = parts.at(2).toInt(&okPatch);
            if (okPatch && patch > 0) {
                return QStringLiteral("%1.%2.%3").arg(maj).arg(min).arg(patch);
            }
        }
        return QStringLiteral("%1.%2").arg(maj).arg(min);
    }

    return {};
}

Result<QJsonObject> convertNeoForgeReleasesToVersionList(const QByteArray& rawData)
{
    TRY_INTO(const auto root, Json::requireObject(rawData, QStringLiteral("neoforge releases")));
    TRY_INTO(const auto versionsArr, Json::requireArray(root, QStringLiteral("versions")));

    QStringList versionStrings;
    versionStrings.reserve(versionsArr.size());
    for (const auto& val : versionsArr) {
        const QString ver = val.toString();
        if (!ver.isEmpty()) {
            versionStrings.append(ver);
        }
    }

    if (versionStrings.isEmpty()) {
        return std::unexpected(QStringLiteral("NeoForge Maven API contains no versions"));
    }

    const QDateTime baseTime = QDateTime::currentDateTimeUtc();
    QJsonArray versionsOut;
    bool markedRecommended = false;
    qsizetype outIdx = 0;

    for (qsizetype i = versionStrings.size() - 1; i >= 0; --i) {
        const QString& ver = versionStrings.at(i);
        const bool isBeta = ver.contains(QLatin1String("-beta"), Qt::CaseInsensitive) ||
                            ver.contains(QLatin1String("-alpha"), Qt::CaseInsensitive);
        const bool recommended = !isBeta && !markedRecommended;
        if (recommended) {
            markedRecommended = true;
        }

        QJsonObject outVer;
        outVer.insert(QStringLiteral("version"), ver);
        outVer.insert(QStringLiteral("type"), isBeta ? QStringLiteral("snapshot") : QStringLiteral("release"));
        outVer.insert(QStringLiteral("recommended"), recommended);
        outVer.insert(QStringLiteral("releaseTime"), baseTime.addSecs(-static_cast<qint64>(outIdx++)).toString(Qt::ISODate));

        const QString mcVer = deriveMcVersionForNeoForge(ver);
        if (!mcVer.isEmpty()) {
            QJsonObject mcReq;
            mcReq.insert(QStringLiteral("uid"), QStringLiteral("net.minecraft"));
            mcReq.insert(QStringLiteral("equals"), mcVer);
            outVer.insert(QStringLiteral("requires"), QJsonArray{ mcReq });
        }

        versionsOut.append(outVer);
    }

    QJsonObject result;
    result.insert(QStringLiteral("formatVersion"), 1);
    result.insert(QStringLiteral("uid"), QStringLiteral("net.neoforged"));
    result.insert(QStringLiteral("name"), QStringLiteral("NeoForge"));
    result.insert(QStringLiteral("versions"), versionsOut);
    return result;
}

}  // namespace

namespace Meta {

class DirectMojangLoadTask : public Task {
   public:
    DirectMojangLoadTask(BaseEntity* entity, Net::Mode mode, bool forceReload)
        : m_entity(entity), m_mode(mode), m_forceReload(forceReload)
    {}

    bool canAbort() const override { return m_netJob ? m_netJob->canAbort() : false; }

    bool abort() override
    {
        m_aborted = true;
        if (m_netJob) {
            Task::abort();
            return m_netJob->abort();
        }
        return Task::abort();
    }

   protected:
    void executeTask() override
    {
        const auto parsed = parseEntityPath(m_entity->localFilename());
        switch (parsed.kind) {
            case EntityKind::Index:
                finishWithObject(buildSyntheticIndex());
                return;
            case EntityKind::McIndex:
                loadMinecraftIndex();
                return;
            case EntityKind::McVersion:
                loadMinecraftVersion(parsed.version);
                return;
            case EntityKind::FabricLoaderIndex:
                loadLoaderIndex(QStringLiteral("net.fabricmc.fabric-loader"),
                                QStringLiteral("Fabric Loader"),
                                QUrl(QString::fromLatin1(kFabricLoaderIndexUrl)),
                                cacheFilePath(QStringLiteral("fabric_loader_index.json")),
                                false);
                return;
            case EntityKind::FabricLoaderVersion:
                loadLoaderVersion(QStringLiteral("net.fabricmc.fabric-loader"),
                                    QStringLiteral("Fabric Loader"),
                                    parsed.version,
                                    QStringLiteral("net.fabricmc.intermediary"),
                                    QStringLiteral("https://meta.fabricmc.net/v2/versions/loader/%1/%2/profile/json"),
                                    QUrl(QString::fromLatin1(kFabricGameVersionsUrl)),
                                    { QStringLiteral("net.fabricmc:intermediary:") },
                                    true);
                return;
            case EntityKind::FabricIntermediaryIndex:
                loadLoaderIndex(QStringLiteral("net.fabricmc.intermediary"),
                                QStringLiteral("Intermediary Mappings"),
                                QUrl(QString::fromLatin1(kFabricIntermediaryIndexUrl)),
                                cacheFilePath(QStringLiteral("fabric_intermediary_index.json")),
                                true);
                return;
            case EntityKind::FabricIntermediaryVersion:
                finishWithObject(buildSyntheticMappingVersion(QStringLiteral("net.fabricmc.intermediary"),
                                                              QStringLiteral("Intermediary Mappings"),
                                                              parsed.version,
                                                              QStringLiteral("net.fabricmc:intermediary:%1").arg(parsed.version),
                                                              QString::fromLatin1(kFabricMavenUrl)));
                return;
            case EntityKind::QuiltLoaderIndex:
                loadLoaderIndex(QStringLiteral("org.quiltmc.quilt-loader"),
                                QStringLiteral("Quilt Loader"),
                                QUrl(QString::fromLatin1(kQuiltLoaderIndexUrl)),
                                cacheFilePath(QStringLiteral("quilt_loader_index.json")),
                                false);
                return;
            case EntityKind::QuiltLoaderVersion:
                loadLoaderVersion(QStringLiteral("org.quiltmc.quilt-loader"),
                                    QStringLiteral("Quilt Loader"),
                                    parsed.version,
                                    QStringLiteral("org.quiltmc.hashed"),
                                    QStringLiteral("https://meta.quiltmc.org/v3/versions/loader/%1/%2/profile/json"),
                                    QUrl(QString::fromLatin1(kQuiltGameVersionsUrl)),
                                    { QStringLiteral("org.quiltmc:hashed:"), QStringLiteral("net.fabricmc:intermediary:") },
                                    false);
                return;
            case EntityKind::QuiltHashedIndex:
                loadLoaderIndex(QStringLiteral("org.quiltmc.hashed"),
                                QStringLiteral("Hashed Mappings"),
                                QUrl(QString::fromLatin1(kQuiltHashedIndexUrl)),
                                cacheFilePath(QStringLiteral("quilt_hashed_index.json")),
                                true);
                return;
            case EntityKind::QuiltHashedVersion:
                finishWithObject(buildSyntheticMappingVersion(QStringLiteral("org.quiltmc.hashed"),
                                                              QStringLiteral("Hashed Mappings"),
                                                              parsed.version,
                                                              QStringLiteral("org.quiltmc:hashed:%1").arg(parsed.version),
                                                              QString::fromLatin1(kQuiltMavenUrl)));
                return;
            case EntityKind::ForgeIndex:
                loadForgeOrNeoForgeIndex(QStringLiteral("net.minecraftforge"),
                                         cacheFilePath(QStringLiteral("forge_index.json")),
                                         QUrl(QString::fromLatin1(kForgePromotionsUrl)),
                                         &convertForgePromotionsToVersionList);
                return;
            case EntityKind::NeoForgeIndex:
                loadForgeOrNeoForgeIndex(QStringLiteral("net.neoforged"),
                                         cacheFilePath(QStringLiteral("neoforge_index.json")),
                                         QUrl(QString::fromLatin1(kNeoForgeReleasesUrl)),
                                         &convertNeoForgeReleasesToVersionList);
                return;
            case EntityKind::None:
                emitFailed(tr("Direct Mojang provider does not handle %1").arg(m_entity->localFilename()));
                return;
        }
    }

   private:
    void finishWithObject(const QJsonObject& obj)
    {
        if (m_aborted || !isRunning()) {
            return;
        }
        auto res = m_entity->parse(obj);
        if (!res) {
            emitFailed(tr("Failed to parse metadata for %1: %2").arg(m_entity->localFilename(), res.error()));
            return;
        }
        m_entity->setLoadedDirect(BaseEntity::LoadStatus::Remote);
        emitSucceeded();
    }

    bool tryFinishFromJsonCache(const QString& diskPath)
    {
        if (!QFile::exists(diskPath)) {
            return false;
        }
        auto dataRes = FS::read(diskPath);
        if (!dataRes) {
            return false;
        }
        auto objRes = Json::requireObject(*dataRes, diskPath);
        if (!objRes) {
            qWarning() << "Corrupt direct metadata cache, removing:" << diskPath << objRes.error();
            FS::deletePath(diskPath);
            return false;
        }
        finishWithObject(*objRes);
        return true;
    }

    void downloadBytes(const QUrl& url,
                       const QString& expectedSha1,
                       std::function<void(const QByteArray&)> onSuccess,
                       std::function<void(const QString&)> onFailure)
    {
        auto job = NetJob::Ptr(new NetJob(tr("Download of direct meta %1").arg(url.toString()), APPLICATION->network()));
        auto [req, buf] = Net::ApiRequest::makeByteArray(url);
        if (!expectedSha1.isEmpty()) {
            req->addValidator(new Net::ChecksumValidator(QCryptographicHash::Algorithm::Sha1, expectedSha1));
        }
        job->addNetAction(req);
        job->setAskRetry(false);
        m_netJob = job;

        auto* jobPtr = job.get();
        connect(jobPtr, &Task::progress, this, &Task::setProgress);
        connect(jobPtr, &Task::stepProgress, this, &DirectMojangLoadTask::propagateStepProgress);
        connect(jobPtr, &Task::status, this, &Task::setStatus);
        connect(jobPtr, &Task::details, this, &Task::setDetails);

        connect(jobPtr, &Task::succeeded, this, [this, jobPtr, buf, onSuccess = std::move(onSuccess)]() {
            if (m_aborted || !isRunning()) {
                return;
            }
            const QByteArray data = *buf;
            NetJob::Ptr finishedJob;
            if (m_netJob.get() == jobPtr) {
                finishedJob = std::move(m_netJob);
            }
            onSuccess(data);
        });

        connect(jobPtr, &Task::failed, this, [this, jobPtr, onFailure = std::move(onFailure)](const QString& reason) {
            if (m_aborted || !isRunning()) {
                return;
            }
            NetJob::Ptr finishedJob;
            if (m_netJob.get() == jobPtr) {
                finishedJob = std::move(m_netJob);
            }
            onFailure(reason);
        });

        job->start();
    }

    void fetchMojangManifest(std::function<void(const QJsonObject&)> onSuccess, std::function<void(const QString&)> onFailure)
    {
        const QUrl primaryUrl(DirectMojangProvider::manifestUrl());
        const QUrl fallbackUrl(QString::fromLatin1(DirectMojangProvider::kFallbackManifestUrl));

        auto handleBytes = [onSuccess, onFailure](const QByteArray& data) {
            auto parsed = parseAndCacheMojangManifest(data, true);
            if (!parsed) {
                onFailure(parsed.error());
                return;
            }
            onSuccess(*parsed);
        };

        downloadBytes(
            primaryUrl,
            {},
            handleBytes,
            [this, primaryUrl, fallbackUrl, handleBytes, onFailure](const QString& primaryErr) {
                if (primaryUrl != fallbackUrl) {
                    qWarning() << "Primary Mojang manifest failed, retrying fallback:" << primaryErr;
                    downloadBytes(fallbackUrl, {}, handleBytes, onFailure);
                    return;
                }
                onFailure(primaryErr);
            });
    }

    void loadMinecraftIndex()
    {
        const QString diskPath = cacheFilePath(QStringLiteral("manifest_v2.json"));
        bool hasMemory = false;
        {
            QMutexLocker lock(&cache().mutex);
            hasMemory = cache().manifestLoaded;
        }

        if (m_mode == Net::Mode::Offline) {
            if (hasMemory) {
                finishWithObject(buildMojangVersionListFromMemory());
                return;
            }
            auto dataRes = FS::read(diskPath);
            if (!dataRes) {
                emitFailed(tr("Offline mode: Mojang version manifest cache not found."));
                return;
            }
            auto parsed = parseAndCacheMojangManifest(*dataRes, false);
            if (!parsed) {
                emitFailed(parsed.error());
                return;
            }
            finishWithObject(*parsed);
            return;
        }

        if (!m_forceReload && hasMemory && QFile::exists(diskPath)) {
            finishWithObject(buildMojangVersionListFromMemory());
            return;
        }

        fetchMojangManifest([this](const QJsonObject& obj) { finishWithObject(obj); },
                            [this](const QString& reason) { emitFailed(reason); });
    }

    void loadMinecraftVersion(const QString& version)
    {
        const QString diskPath = cacheFilePath(QStringLiteral("net.minecraft/%1.json").arg(version));
        if (m_mode == Net::Mode::Offline) {
            if (!tryFinishFromJsonCache(diskPath)) {
                emitFailed(tr("Offline mode: cached metadata for Minecraft %1 not found.").arg(version));
            }
            return;
        }

        if (!m_forceReload && tryFinishFromJsonCache(diskPath)) {
            return;
        }

        auto fetchFromEntry = [this, version, diskPath](const ManifestEntry& entry) {
            downloadBytes(
                QUrl(entry.url),
                entry.sha1,
                [this, version, diskPath](const QByteArray& raw) {
                    auto converted = convertMojangVersionJson(raw, version);
                    if (!converted) {
                        emitFailed(converted.error());
                        return;
                    }
                    if (auto writeRes = FS::write(diskPath, Json::toText(*converted)); !writeRes) {
                        qWarning() << "Failed to cache converted Minecraft version JSON:" << diskPath << writeRes.error();
                    }
                    finishWithObject(*converted);
                },
                [this](const QString& reason) { emitFailed(reason); });
        };

        auto lookupEntry = [version]() -> std::optional<ManifestEntry> {
            QMutexLocker lock(&cache().mutex);
            auto it = cache().manifestEntries.find(version);
            if (it == cache().manifestEntries.end()) {
                return std::nullopt;
            }
            return it.value();
        };

        if (auto entry = lookupEntry(); entry.has_value() && !m_forceReload) {
            fetchFromEntry(*entry);
            return;
        }

        // Try disk manifest before network if manifest isn't loaded yet and not forcing reload
        bool manifestLoaded = false;
        {
            QMutexLocker lock(&cache().mutex);
            manifestLoaded = cache().manifestLoaded;
        }
        if (!manifestLoaded && !m_forceReload) {
            const QString manifestDisk = cacheFilePath(QStringLiteral("manifest_v2.json"));
            if (auto dataRes = FS::read(manifestDisk); dataRes) {
                (void)parseAndCacheMojangManifest(*dataRes, false);
                if (auto entry = lookupEntry(); entry.has_value()) {
                    fetchFromEntry(*entry);
                    return;
                }
            }
        }

        fetchMojangManifest(
            [this, version, lookupEntry, fetchFromEntry](const QJsonObject&) {
                auto entry = lookupEntry();
                if (!entry.has_value()) {
                    emitFailed(tr("Minecraft version '%1' was not found in Mojang manifest.").arg(version));
                    return;
                }
                fetchFromEntry(*entry);
            },
            [this](const QString& reason) { emitFailed(reason); });
    }

    void loadLoaderIndex(const QString& uid,
                         const QString& name,
                         const QUrl& url,
                         const QString& diskPath,
                         bool markVolatileWithMcReq)
    {
        auto parseRaw = [uid, name, markVolatileWithMcReq](const QByteArray& raw) {
            return convertLoaderIndexArray(raw, uid, name, markVolatileWithMcReq);
        };

        if (m_mode == Net::Mode::Offline || (!m_forceReload && QFile::exists(diskPath))) {
            if (auto dataRes = FS::read(diskPath); dataRes) {
                if (auto converted = parseRaw(*dataRes); converted) {
                    finishWithObject(*converted);
                    return;
                }
                FS::deletePath(diskPath);
            }
            if (m_mode == Net::Mode::Offline) {
                emitFailed(tr("Offline mode: cached metadata for %1 not found.").arg(uid));
                return;
            }
        }

        downloadBytes(
            url,
            {},
            [this, diskPath, parseRaw](const QByteArray& raw) {
                auto converted = parseRaw(raw);
                if (!converted) {
                    emitFailed(converted.error());
                    return;
                }
                if (auto writeRes = FS::write(diskPath, raw); !writeRes) {
                    qWarning() << "Failed to cache loader index:" << diskPath << writeRes.error();
                }
                finishWithObject(*converted);
            },
            [this](const QString& reason) { emitFailed(reason); });
    }

    void loadLoaderVersion(const QString& uid,
                           const QString& name,
                           const QString& version,
                           const QString& requiresUid,
                           const QString& profileUrlTemplate,
                           const QUrl& gameVersionsUrl,
                           const QStringList& stripPrefixes,
                           bool isFabric)
    {
        const QString diskPath = cacheFilePath(QStringLiteral("%1/%2.json").arg(uid, version));
        if (m_mode == Net::Mode::Offline) {
            if (!tryFinishFromJsonCache(diskPath)) {
                emitFailed(tr("Offline mode: cached metadata for %1 %2 not found.").arg(uid, version));
            }
            return;
        }

        if (!m_forceReload && tryFinishFromJsonCache(diskPath)) {
            return;
        }

        auto fetchProfile = [this, uid, name, version, requiresUid, profileUrlTemplate, stripPrefixes, diskPath](const QString& refMc) {
            const QUrl url(profileUrlTemplate.arg(refMc, version));
            downloadBytes(
                url,
                {},
                [this, uid, name, version, requiresUid, stripPrefixes, diskPath](const QByteArray& raw) {
                    auto converted = convertLoaderProfileJson(raw, uid, name, version, requiresUid, stripPrefixes);
                    if (!converted) {
                        emitFailed(converted.error());
                        return;
                    }
                    if (auto writeRes = FS::write(diskPath, Json::toText(*converted)); !writeRes) {
                        qWarning() << "Failed to cache loader profile:" << diskPath << writeRes.error();
                    }
                    finishWithObject(*converted);
                },
                [this](const QString& reason) { emitFailed(reason); });
        };

        QString cachedRef;
        {
            QMutexLocker lock(&cache().mutex);
            cachedRef = isFabric ? cache().fabricRefMc : cache().quiltRefMc;
        }

        if (!m_forceReload && !cachedRef.isEmpty()) {
            fetchProfile(cachedRef);
            return;
        }

        downloadBytes(
            gameVersionsUrl,
            {},
            [isFabric, fetchProfile](const QByteArray& raw) {
                const QString refMc = pickRefMcVersion(raw);
                {
                    QMutexLocker lock(&cache().mutex);
                    if (isFabric) {
                        cache().fabricRefMc = refMc;
                    } else {
                        cache().quiltRefMc = refMc;
                    }
                }
                fetchProfile(refMc);
            },
            [fetchProfile](const QString& reason) {
                qWarning() << "Failed to query loader game versions, using fallback MC version:" << reason;
                fetchProfile(QString::fromLatin1(kFallbackRefMcVersion));
            });
    }

    using FallbackConverter = Result<QJsonObject> (*)(const QByteArray&);

    void loadForgeOrNeoForgeIndex(const QString& uid,
                                  const QString& diskPath,
                                  const QUrl& officialFallbackUrl,
                                  FallbackConverter fallbackConverter)
    {
        if (m_mode == Net::Mode::Offline) {
            if (!tryFinishFromJsonCache(diskPath)) {
                emitFailed(tr("Offline mode: cached metadata for %1 not found.").arg(uid));
            }
            return;
        }

        if (!m_forceReload && tryFinishFromJsonCache(diskPath)) {
            return;
        }

        auto runFallback = [this, diskPath, officialFallbackUrl, fallbackConverter]() {
            downloadBytes(
                officialFallbackUrl,
                {},
                [this, diskPath, fallbackConverter](const QByteArray& raw) {
                    auto converted = fallbackConverter(raw);
                    if (!converted) {
                        emitFailed(converted.error());
                        return;
                    }
                    if (auto writeRes = FS::write(diskPath, Json::toText(*converted)); !writeRes) {
                        qWarning() << "Failed to cache fallback index:" << diskPath << writeRes.error();
                    }
                    finishWithObject(*converted);
                },
                [this](const QString& reason) { emitFailed(reason); });
        };

        const QUrl prismUrl = prismMetaIndexUrl(uid);
        downloadBytes(
            prismUrl,
            {},
            [this, uid, diskPath, runFallback](const QByteArray& raw) {
                auto objRes = Json::requireObject(raw, uid + QStringLiteral("/index.json"));
                if (!objRes) {
                    qWarning() << "Invalid Prism Meta index for" << uid << ", falling back to official API:" << objRes.error();
                    runFallback();
                    return;
                }
                auto parseRes = m_entity->parse(*objRes);
                if (!parseRes) {
                    qWarning() << "Failed to parse Prism Meta index for" << uid << ", falling back to official API:" << parseRes.error();
                    runFallback();
                    return;
                }
                if (auto writeRes = FS::write(diskPath, raw); !writeRes) {
                    qWarning() << "Failed to cache index:" << diskPath << writeRes.error();
                }
                m_entity->setLoadedDirect(BaseEntity::LoadStatus::Remote);
                emitSucceeded();
            },
            [uid, runFallback](const QString& reason) {
                qWarning() << "Prism Meta index unavailable for" << uid << ", falling back to official API:" << reason;
                runFallback();
            });
    }

    BaseEntity* m_entity = nullptr;
    Net::Mode m_mode = Net::Mode::Online;
    bool m_forceReload = false;
    bool m_aborted = false;
    NetJob::Ptr m_netJob;
};

namespace DirectMojangProvider {

bool isDirectMode()
{
    if (!APPLICATION || !APPLICATION->settings()) {
        return false;
    }
    return APPLICATION->settings()->get(QStringLiteral("DownloadSourceMode")).toString() == QLatin1String(kModeMojangDirect);
}

QString manifestUrl()
{
    if (APPLICATION && APPLICATION->settings()) {
        const QString overrideUrl = APPLICATION->settings()->get(QStringLiteral("MojangManifestURLOverride")).toString().trimmed();
        if (!overrideUrl.isEmpty()) {
            return overrideUrl;
        }
    }
    return QString::fromLatin1(kDefaultManifestUrl);
}

bool handlesEntity(const QString& localFilename)
{
    return parseEntityPath(localFilename).kind != EntityKind::None;
}

Task::Ptr createLoadTask(BaseEntity* entity, Net::Mode mode, bool forceReload)
{
    return Task::Ptr(new DirectMojangLoadTask(entity, mode, forceReload));
}

void clearMemoryCache()
{
    QMutexLocker lock(&cache().mutex);
    cache().manifestLoaded = false;
    cache().latestRelease.clear();
    cache().manifestEntries.clear();
    cache().fabricRefMc.clear();
    cache().quiltRefMc.clear();
}

}  // namespace DirectMojangProvider
}  // namespace Meta
