// SPDX-License-Identifier: GPL-3.0-only
#include "GitHubPackService.h"

#include "GitHubCredentialStore.h"
#include "SharedPack.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QNetworkReply>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTimer>
#include <QUrlQuery>
#include <QUuid>
#include <cmath>

namespace SharedPacks {
namespace {
constexpr qint64 MaximumJsonBytes = 8LL * 1024 * 1024;
constexpr qint64 MaximumManifestBytes = 4LL * 1024 * 1024;
constexpr int MaximumReleasePages = 20;
constexpr int MaximumRedirects = 5;

QUrl api(const QString& path)
{
    return QUrl(QStringLiteral("https://api.github.com") + path);
}

bool repositoryNameValid(const QString& name)
{
    static const QRegularExpression pattern(QStringLiteral("^[A-Za-z0-9][A-Za-z0-9-]{0,38}/[A-Za-z0-9_.-]{1,100}$"));
    return pattern.match(name).hasMatch() && name.section('/', 1) != QLatin1String(".") && name.section('/', 1) != QLatin1String("..");
}

bool tokenValid(const QByteArray& token)
{
    if (token.isEmpty() || token.size() > 4096) {
        return false;
    }
    for (const char c : token) {
        if (static_cast<unsigned char>(c) < 33 || static_cast<unsigned char>(c) > 126) {
            return false;
        }
    }
    return true;
}

quint64 positiveId(const QJsonValue& value)
{
    const double number = value.toDouble(-1);
    if (!std::isfinite(number) || number < 1 || number > 9007199254740991.0 || std::floor(number) != number) {
        return 0;
    }
    return quint64(number);
}

bool downloadHostAllowed(const QUrl& url)
{
    if (url.scheme() != QLatin1String("https") || !url.userInfo().isEmpty() ||
        (url.port(-1) != -1 && url.port() != 443)) {
        return false;
    }
    const auto host = url.host().toLower();
    return host == QLatin1String("api.github.com") || host == QLatin1String("github.com") ||
           host.endsWith(QLatin1String(".githubusercontent.com")) ||
           (host.startsWith(QLatin1String("github-production-release-asset-")) && host.endsWith(QLatin1String(".s3.amazonaws.com")));
}

QNetworkRequest requestFor(const QUrl& url, const QByteArray& token = {}, const QByteArray& accept = "application/vnd.github+json")
{
    QNetworkRequest request(url);
    request.setRawHeader("User-Agent", "Prism-Faust-Pack-Sharing");
    request.setRawHeader("Accept", accept);
    request.setRawHeader("X-GitHub-Api-Version", "2022-11-28");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setTransferTimeout(30000);
    if (!token.isEmpty()) {
        request.setRawHeader("Authorization", "Bearer " + token);
    }
    return request;
}

QString releaseTag(const QString& packId, int revision)
{
    return QStringLiteral("faustpack-%1-v%2").arg(packId).arg(revision);
}

QString assetDigest(const QJsonObject& asset)
{
    const auto value = asset.value(QStringLiteral("digest")).toString().toLower();
    return value.startsWith(QLatin1String("sha256:")) ? value.mid(7) : QString();
}
}

GitHubPackService::GitHubPackService(QObject* parent) : QObject(parent), m_network(this)
{
    qRegisterMetaType<RemotePack>();
}

GitHubPackService::~GitHubPackService()
{
    ++m_generation;
    if (m_reply) {
        m_reply->disconnect(this);
        m_reply->abort();
    }
    if (m_process) {
        m_process->disconnect(this);
        m_process->kill();
    }
    m_token.fill('\0');
}

void GitHubPackService::setToken(const QString& token)
{
    if (m_busy) {
        emit failed(tr("Wait for the current pack operation before changing the GitHub account."));
        return;
    }
    m_token.fill('\0');
    m_token.clear();
    m_login.clear();
    QByteArray next = token.trimmed().toUtf8();
    if (!next.isEmpty() && !tokenValid(next)) {
        next.fill('\0');
        emit failed(tr("The GitHub token contains invalid characters or exceeds the supported length."));
        return;
    }
    m_token = next;
}

bool GitHubPackService::rememberCredential(QString* error) const
{
    if (m_token.isEmpty() || m_login.isEmpty()) {
        if (error) {
            *error = tr("Verify the GitHub account before remembering it on this device.");
        }
        return false;
    }
    return GitHubCredentialStore::save(QString::fromUtf8(m_token), m_login, error);
}

QString GitHubPackService::makeCode(quint64 repositoryId, const QString& packId)
{
    return InviteCode{ repositoryId, packId }.encode();
}

bool GitHubPackService::parseCode(const QString& code, quint64* repositoryId, QString* packId, QString* error)
{
    const auto parsed = InviteCode::parse(code);
    if (!parsed) {
        if (error) {
            *error = parsed.error();
        }
        return false;
    }
    if (repositoryId) {
        *repositoryId = parsed->repositoryId;
    }
    if (packId) {
        *packId = parsed->packId;
    }
    if (error) {
        error->clear();
    }
    return true;
}

bool GitHubPackService::begin()
{
    if (m_busy) {
        emit failed(tr("Another pack operation is already running."));
        return false;
    }
    ++m_generation;
    m_ownedDraftId = 0;
    m_publishing = false;
    m_cleaning = false;
    m_downloadFile.reset();
    m_downloadHash.reset();
    m_busy = true;
    emit busyChanged(true);
    return true;
}

void GitHubPackService::finish()
{
    m_reply.clear();
    m_process.clear();
    m_downloadFile.reset();
    m_downloadHash.reset();
    if (m_busy) {
        m_busy = false;
        emit busyChanged(false);
    }
}

void GitHubPackService::fail(const QString& message)
{
    ++m_generation;
    if (m_reply) {
        m_reply->abort();
        m_reply.clear();
    }
    if (m_process) {
        m_process->kill();
        m_process.clear();
    }
    if (m_downloadFile) {
        m_downloadFile->cancelWriting();
    }
    m_downloadFile.reset();
    m_downloadHash.reset();
    const auto draft = m_ownedDraftId;
    const bool publicationMayHaveCompleted = m_publishing;
    m_publishing = false;
    m_ownedDraftId = 0;
    const QString finalMessage = message + (publicationMayHaveCompleted ?
        tr(" GitHub may already have received the publish request. Resolve the invitation or inspect the repository's releases before retrying.") : QString());
    if (draft > 0 && !publicationMayHaveCompleted && repositoryNameValid(m_repository) && !m_token.isEmpty()) {
        m_cleaning = true;
        emit status(tr("Cleaning up the incomplete pack draft…"));
        const auto cleanupGeneration = m_generation;
        auto request = requestFor(api(QStringLiteral("/repos/%1/releases/%2").arg(m_repository).arg(draft)), m_token);
        request.setTransferTimeout(15000);
        auto* reply = m_network.sendCustomRequest(request, "DELETE");
        m_reply = reply;
        reply->setReadBufferSize(64 * 1024);
        connect(reply, &QNetworkReply::readyRead, this, [reply] { reply->readAll(); });
        connect(reply, &QNetworkReply::finished, this, [this, reply, finalMessage, cleanupGeneration] {
            const int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            reply->deleteLater();
            if (cleanupGeneration != m_generation) {
                return;
            }
            m_reply.clear();
            m_cleaning = false;
            const QString suffix = (statusCode == 204 || statusCode == 404) ? QString() :
                tr(" The unpublished draft could not be removed automatically; it remains in your repository's draft releases.");
            finish();
            emit failed(finalMessage + suffix);
        });
        return;
    }
    finish();
    emit failed(finalMessage);
}

void GitHubPackService::cancel()
{
    if (m_busy && !m_cleaning) {
        fail(tr("Pack operation cancelled."));
    }
}

bool GitHubPackService::validApiUrl(const QUrl& url, bool authenticated) const
{
    if (url.scheme() != QLatin1String("https") || !url.userInfo().isEmpty() ||
        (url.port(-1) != -1 && url.port() != 443)) {
        return false;
    }
    const auto host = url.host().toLower();
    return host == QLatin1String("api.github.com") || (authenticated && host == QLatin1String("uploads.github.com"));
}

QString GitHubPackService::replyError(QNetworkReply* reply, const QByteArray& body) const
{
    const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (code == 401) {
        return tr("GitHub rejected the token. Connect a valid GitHub account and try again.");
    }
    if (code == 403 && reply->rawHeader("X-RateLimit-Remaining") == "0") {
        const auto reset = QDateTime::fromSecsSinceEpoch(reply->rawHeader("X-RateLimit-Reset").toLongLong()).toLocalTime();
        return tr("GitHub's request limit was reached. Try again after %1.").arg(reset.toString(Qt::ISODate));
    }
    if (code == 403) {
        return tr("GitHub denied this request. Publishing needs Contents read/write access to the selected public repository.");
    }
    if (code == 404) {
        return tr("GitHub could not find the public repository or pack release.");
    }
    if (code == 422) {
        return tr("GitHub rejected this release. The revision may already exist, or the repository has no commits. Refresh the pack and publish a new revision.");
    }
    QString message = QJsonDocument::fromJson(body).object().value(QStringLiteral("message")).toString().left(400);
    if (!m_token.isEmpty()) {
        message.replace(QString::fromUtf8(m_token), QStringLiteral("[redacted]"));
    }
    if (code > 0) {
        return message.isEmpty() ? tr("GitHub returned HTTP %1.").arg(code) : tr("GitHub returned HTTP %1: %2").arg(code).arg(message);
    }
    return tr("Could not complete the HTTPS request to %1 (network error %2). Check your connection and TLS settings.")
        .arg(reply->url().host()).arg(int(reply->error()));
}

void GitHubPackService::requestJson(const QUrl& url, const QByteArray& method, const QJsonValue& data, bool authenticated,
                                   JsonCallback callback)
{
    if (!validApiUrl(url, authenticated) || (authenticated && !tokenValid(m_token))) {
        fail(tr("A valid GitHub connection is required for this request."));
        return;
    }
    auto request = requestFor(url, authenticated ? m_token : QByteArray());
    if (method == "GET") {
        request.setRawHeader("Cache-Control", "no-cache");
        request.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
    }
    QByteArray payload;
    if (!data.isUndefined() && !data.isNull()) {
        payload = data.isArray() ? QJsonDocument(data.toArray()).toJson(QJsonDocument::Compact) :
                                  QJsonDocument(data.toObject()).toJson(QJsonDocument::Compact);
        request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    }
    QNetworkReply* reply = method == "GET" ? m_network.get(request) : m_network.sendCustomRequest(request, method, payload);
    m_reply = reply;
    reply->setReadBufferSize(256 * 1024);
    const auto generation = m_generation;
    auto bytes = std::make_shared<QByteArray>();
    connect(reply, &QNetworkReply::readyRead, this, [this, reply, bytes, generation] {
        if (generation != m_generation) {
            return;
        }
        const auto chunk = reply->readAll();
        if (bytes->size() + chunk.size() > MaximumJsonBytes) {
            fail(tr("GitHub returned a response larger than the supported metadata limit."));
            return;
        }
        bytes->append(chunk);
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, bytes, callback = std::move(callback), generation] {
        reply->deleteLater();
        if (generation != m_generation) {
            return;
        }
        m_reply.clear();
        bytes->append(reply->readAll());
        if (bytes->size() > MaximumJsonBytes) {
            fail(tr("GitHub returned too much metadata."));
            return;
        }
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (reply->error() != QNetworkReply::NoError || code < 200 || code >= 300) {
            fail(replyError(reply, *bytes));
            return;
        }
        QJsonParseError error;
        const auto document = QJsonDocument::fromJson(*bytes, &error);
        if (error.error != QJsonParseError::NoError || document.isNull()) {
            fail(tr("GitHub returned invalid JSON metadata."));
            return;
        }
        callback(document.isArray() ? QJsonValue(document.array()) : QJsonValue(document.object()));
    });
}

void GitHubPackService::requestBytes(const QUrl& url, qint64 maximumBytes, BytesCallback callback, int redirectCount)
{
    if (!downloadHostAllowed(url) || maximumBytes <= 0 || redirectCount > MaximumRedirects) {
        fail(tr("The pack asset uses an unsupported download address or too many redirects."));
        return;
    }
    auto* reply = m_network.get(requestFor(url, {}, "application/octet-stream"));
    m_reply = reply;
    reply->setReadBufferSize(256 * 1024);
    const auto generation = m_generation;
    auto bytes = std::make_shared<QByteArray>();
    connect(reply, &QNetworkReply::readyRead, this, [this, reply, bytes, maximumBytes, generation] {
        if (generation != m_generation) {
            return;
        }
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (code >= 300 && code < 400) {
            reply->readAll();
            return;
        }
        const auto chunk = reply->readAll();
        if (bytes->size() + chunk.size() > maximumBytes) {
            fail(tr("The pack manifest exceeds its download size limit."));
            return;
        }
        bytes->append(chunk);
    });
    connect(reply, &QNetworkReply::finished, this,
        [this, reply, bytes, maximumBytes, callback = std::move(callback), redirectCount, generation] {
        reply->deleteLater();
        if (generation != m_generation) {
            return;
        }
        m_reply.clear();
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (code >= 300 && code < 400) {
            const auto target = reply->url().resolved(reply->attribute(QNetworkRequest::RedirectionTargetAttribute).toUrl());
            requestBytes(target, maximumBytes, callback, redirectCount + 1);
            return;
        }
        bytes->append(reply->readAll());
        if (reply->error() != QNetworkReply::NoError || code < 200 || code >= 300) {
            fail(replyError(reply, *bytes));
            return;
        }
        if (bytes->size() > maximumBytes) {
            fail(tr("The downloaded pack manifest exceeds its size limit."));
            return;
        }
        callback(*bytes);
    });
}

void GitHubPackService::verifyAccount()
{
    if (!begin()) {
        return;
    }
    emit status(tr("Checking your GitHub connection…"));
    requestJson(api(QStringLiteral("/user")), "GET", {}, true, [this](const QJsonValue& value) {
        m_login = value.toObject().value(QStringLiteral("login")).toString();
        if (m_login.isEmpty()) {
            fail(tr("GitHub did not return an account name."));
            return;
        }
        const auto login = m_login;
        finish();
        emit accountVerified(login);
    });
}

void GitHubPackService::importGitCredentialManager(const QString& userName)
{
    if (!begin()) {
        return;
    }
    static const QRegularExpression userPattern(QStringLiteral("^[A-Za-z0-9-]{1,39}$"));
    if (!userName.isEmpty() && !userPattern.match(userName).hasMatch()) {
        fail(tr("The GitHub user name is invalid."));
        return;
    }
    QString executable = QStandardPaths::findExecutable(QStringLiteral("git"));
#ifdef Q_OS_WIN
    if (executable.isEmpty()) {
        const QStringList candidates = { QDir(qEnvironmentVariable("ProgramFiles")).filePath("Git/cmd/git.exe"),
            QDir(qEnvironmentVariable("LOCALAPPDATA")).filePath("Programs/Git/cmd/git.exe") };
        for (const auto& candidate : candidates) {
            if (QFileInfo(candidate).isFile()) {
                executable = candidate;
                break;
            }
        }
    }
#endif
    if (executable.isEmpty()) {
        fail(tr("Git Credential Manager is unavailable. Enter a GitHub repository token to connect."));
        return;
    }
    auto* process = new QProcess(this);
    m_process = process;
    auto environment = QProcessEnvironment::systemEnvironment();
    environment.insert(QStringLiteral("PATH"), QFileInfo(executable).absolutePath() + QDir::listSeparator() + environment.value("PATH"));
    environment.insert(QStringLiteral("GIT_TERMINAL_PROMPT"), QStringLiteral("0"));
    environment.insert(QStringLiteral("GCM_INTERACTIVE"), QStringLiteral("Never"));
    process->setProcessEnvironment(environment);
    const auto generation = m_generation;
    auto* timeout = new QTimer(process);
    timeout->setSingleShot(true);
    timeout->setInterval(15000);
    connect(timeout, &QTimer::timeout, this, [this, generation] {
        if (generation == m_generation) {
            fail(tr("Git Credential Manager did not respond in time. Enter a GitHub token to connect."));
        }
    });
    connect(process, &QProcess::started, this, [process, userName, timeout] {
        QByteArray query("protocol=https\nhost=github.com\n");
        if (!userName.isEmpty()) {
            query += "username=" + userName.toUtf8() + '\n';
        }
        query += '\n';
        process->write(query);
        process->closeWriteChannel();
        timeout->start();
    });
    connect(process, &QProcess::readyReadStandardOutput, this, [this, process, generation] {
        if (generation == m_generation && process->bytesAvailable() > 65536) {
            fail(tr("Git Credential Manager returned an invalid response."));
        }
    });
    connect(process, &QProcess::readyReadStandardError, this, [process] { process->readAllStandardError(); });
    connect(process, &QProcess::errorOccurred, this, [this, process, generation](QProcess::ProcessError error) {
        if (generation == m_generation && error == QProcess::FailedToStart) {
            process->deleteLater();
            fail(tr("Could not start Git Credential Manager. Enter a GitHub token to connect."));
        }
    });
    connect(process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this,
        [this, process, timeout, generation](int exitCode, QProcess::ExitStatus exitStatus) {
        timeout->stop();
        process->deleteLater();
        if (generation != m_generation) {
            return;
        }
        m_process.clear();
        QByteArray output = process->readAllStandardOutput();
        process->readAllStandardError();
        QByteArray token;
        for (const auto& line : output.split('\n')) {
            if (line.startsWith("password=")) {
                token = line.mid(9).trimmed();
            }
        }
        output.fill('\0');
        if (exitCode != 0 || exitStatus != QProcess::NormalExit || !tokenValid(token)) {
            token.fill('\0');
            fail(tr("No saved GitHub login was available. Enter a GitHub repository token to connect."));
            return;
        }
        m_token.fill('\0');
        m_token = token;
        token.fill('\0');
        requestJson(api(QStringLiteral("/user")), "GET", {}, true, [this](const QJsonValue& value) {
            m_login = value.toObject().value(QStringLiteral("login")).toString();
            if (m_login.isEmpty()) {
                fail(tr("GitHub did not return an account name."));
                return;
            }
            const auto login = m_login;
            finish();
            emit accountVerified(login);
        });
    });
    emit status(tr("Checking the existing GitHub login on this device…"));
    process->start(executable, { QStringLiteral("-c"), QStringLiteral("credential.interactive=false"),
        QStringLiteral("credential"), QStringLiteral("fill") });
}

void GitHubPackService::inspectRepository(const QString& repository)
{
    if (!begin()) {
        return;
    }
    if (!repositoryNameValid(repository.trimmed())) {
        fail(tr("Enter a GitHub repository as owner/name."));
        return;
    }
    requestJson(api(QStringLiteral("/repos/%1").arg(repository.trimmed())), "GET", {}, !m_token.isEmpty(),
        [this](const QJsonValue& value) {
        const auto object = value.toObject();
        const auto id = positiveId(object.value(QStringLiteral("id")));
        const auto name = object.value(QStringLiteral("full_name")).toString();
        if (!id || !repositoryNameValid(name) || object.value(QStringLiteral("private")).toBool(true)) {
            fail(tr("Pack invitations require a public GitHub repository so recipients can install without signing in."));
            return;
        }
        finish();
        emit repositoryReady(name, id);
    });
}

void GitHubPackService::resolve(const QString& code)
{
    if (!begin()) {
        return;
    }
    QString error;
    if (!parseCode(code, &m_repositoryId, &m_packId, &error)) {
        fail(error);
        return;
    }
    m_release = {};
    m_highestRevision = 0;
    emit status(tr("Looking up the shared pack…"));
    requestJson(api(QStringLiteral("/repositories/%1").arg(m_repositoryId)), "GET", {}, false,
        [this](const QJsonValue& value) {
        const auto object = value.toObject();
        m_repository = object.value(QStringLiteral("full_name")).toString();
        if (positiveId(object.value(QStringLiteral("id"))) != m_repositoryId || !repositoryNameValid(m_repository) ||
            object.value(QStringLiteral("private")).toBool(true)) {
            fail(tr("The invitation does not point to a public GitHub repository."));
            return;
        }
        listPackReleases(1);
    });
}

void GitHubPackService::listPackReleases(int page)
{
    QUrl url = api(QStringLiteral("/repos/%1/releases").arg(m_repository));
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("per_page"), QStringLiteral("100"));
    query.addQueryItem(QStringLiteral("page"), QString::number(page));
    // Each lookup/page needs a fresh cache key: the public GitHub releases
    // endpoint can otherwise serve the previous revision immediately after publication.
    query.addQueryItem(QStringLiteral("faust_refresh"), QUuid::createUuid().toString(QUuid::WithoutBraces));
    url.setQuery(query);
    requestJson(url, "GET", {}, false,
        [this, page](const QJsonValue& value) {
        if (!value.isArray()) {
            fail(tr("GitHub returned an invalid pack release list."));
            return;
        }
        const QRegularExpression tagPattern(QStringLiteral("^faustpack-%1-v([1-9][0-9]{0,6})$").arg(QRegularExpression::escape(m_packId)));
        const auto releases = value.toArray();
        for (const auto& entry : releases) {
            const auto release = entry.toObject();
            if (release.value(QStringLiteral("draft")).toBool(true)) {
                continue;
            }
            const auto match = tagPattern.match(release.value(QStringLiteral("tag_name")).toString());
            if (!match.hasMatch()) {
                continue;
            }
            const int revision = match.captured(1).toInt();
            if (revision > 1000000) {
                continue;
            }
            if (revision > m_highestRevision) {
                m_highestRevision = revision;
                m_release = release;
            }
        }
        if (releases.size() == 100) {
            if (page >= MaximumReleasePages) {
                fail(tr("This repository has too many releases to resolve safely. Use a dedicated repository for shared packs."));
            } else {
                listPackReleases(page + 1);
            }
            return;
        }
        if (m_release.isEmpty()) {
            fail(tr("No published version of this pack was found. Check the invitation code or ask its author to publish it."));
            return;
        }
        resolveRelease();
    });
}

void GitHubPackService::resolveRelease()
{
    QJsonObject manifestAsset;
    QJsonObject archiveAsset;
    for (const auto& entry : m_release.value(QStringLiteral("assets")).toArray()) {
        const auto asset = entry.toObject();
        if (asset.value(QStringLiteral("name")).toString() == QLatin1String("faustpack.json")) {
            if (!manifestAsset.isEmpty()) {
                fail(tr("The pack release contains duplicate manifest assets."));
                return;
            }
            manifestAsset = asset;
        } else if (asset.value(QStringLiteral("name")).toString() == QLatin1String("faustpack.zip")) {
            if (!archiveAsset.isEmpty()) {
                fail(tr("The pack release contains duplicate archives."));
                return;
            }
            archiveAsset = asset;
        }
    }
    const auto manifestId = positiveId(manifestAsset.value(QStringLiteral("id")));
    const auto archiveId = positiveId(archiveAsset.value(QStringLiteral("id")));
    const auto manifestSize = positiveId(manifestAsset.value(QStringLiteral("size")));
    const auto archiveSize = positiveId(archiveAsset.value(QStringLiteral("size")));
    if (!manifestId || !archiveId || !manifestSize || !archiveSize || manifestSize > MaximumManifestBytes || archiveSize > quint64(MaximumArchiveSize) ||
        manifestAsset.value(QStringLiteral("state")).toString() != QLatin1String("uploaded") ||
        archiveAsset.value(QStringLiteral("state")).toString() != QLatin1String("uploaded")) {
        fail(tr("This pack release is missing valid manifest or archive assets."));
        return;
    }
    requestBytes(api(QStringLiteral("/repos/%1/releases/assets/%2").arg(m_repository).arg(manifestId)), MaximumManifestBytes,
        [this, manifestAsset, archiveAsset, archiveId, archiveSize, manifestSize](const QByteArray& bytes) {
        if (quint64(bytes.size()) != manifestSize || (!assetDigest(manifestAsset).isEmpty() &&
            QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex()) != assetDigest(manifestAsset))) {
            fail(tr("The pack manifest does not match its published size or SHA-256."));
            return;
        }
        const auto parsed = Manifest::fromBytes(bytes);
        if (!parsed) {
            fail(parsed.error());
            return;
        }
        if (parsed->repositoryId != m_repositoryId || parsed->packId != m_packId || parsed->revision != m_highestRevision ||
            quint64(parsed->archiveSize) != archiveSize || (!assetDigest(archiveAsset).isEmpty() && parsed->archiveSha256 != assetDigest(archiveAsset))) {
            fail(tr("The published pack identity or archive metadata does not match the invitation."));
            return;
        }
        RemotePack pack;
        pack.manifest = parsed->toJson();
        pack.repository = m_repository;
        pack.repositoryId = m_repositoryId;
        pack.releaseId = qint64(positiveId(m_release.value(QStringLiteral("id"))));
        pack.archiveAssetId = qint64(archiveId);
        pack.archiveUrl = api(QStringLiteral("/repos/%1/releases/assets/%2").arg(m_repository).arg(archiveId));
        pack.archiveSha256 = parsed->archiveSha256;
        pack.archiveBytes = parsed->archiveSize;
        pack.code = makeCode(m_repositoryId, m_packId);
        finish();
        emit resolved(pack);
    });
}

void GitHubPackService::publish(const QString& repository, const QJsonObject& manifest, const QString& archivePath)
{
    if (!begin()) {
        return;
    }
    const auto parsed = Manifest::fromJson(manifest);
    if (!parsed) {
        fail(parsed.error());
        return;
    }
    m_repository = repository.trimmed();
    if (!repositoryNameValid(m_repository) || !tokenValid(m_token)) {
        fail(tr("Connect GitHub and choose a public repository as owner/name before publishing."));
        return;
    }
    const QFileInfo archive(archivePath);
    if (!archive.isFile() || archive.isSymLink() || archive.size() != parsed->archiveSize || archive.size() > MaximumArchiveSize) {
        fail(tr("The exported archive is missing or its size changed. Build the pack again before publishing."));
        return;
    }
    m_repositoryId = parsed->repositoryId;
    m_packId = parsed->packId;
    m_manifest = parsed->toJson();
    m_archivePath = archive.absoluteFilePath();
    m_archiveHash = parsed->archiveSha256;
    m_archiveSize = parsed->archiveSize;
    emit status(tr("Checking the publishing repository…"));
    requestJson(api(QStringLiteral("/repos/%1").arg(m_repository)), "GET", {}, true, [this](const QJsonValue& value) {
        const auto repository = value.toObject();
        if (repository.value(QStringLiteral("private")).toBool(true)) {
            fail(tr("Publish invitation packs in a public repository so friends can install without a GitHub account."));
            return;
        }
        if (positiveId(repository.value(QStringLiteral("id"))) != m_repositoryId) {
            fail(tr("The export belongs to a different repository. Select the repository and build the pack again."));
            return;
        }
        m_repository = repository.value(QStringLiteral("full_name")).toString();
        m_targetBranch = repository.value(QStringLiteral("default_branch")).toString();
        if (!repositoryNameValid(m_repository) || m_targetBranch.isEmpty()) {
            fail(tr("GitHub did not return a valid repository branch."));
            return;
        }
        createDraft();
    });
}

void GitHubPackService::createDraft()
{
    const int revision = m_manifest.value(QStringLiteral("revision")).toInt();
    QJsonObject payload{{QStringLiteral("tag_name"), releaseTag(m_packId, revision)},
        {QStringLiteral("target_commitish"), m_targetBranch},
        {QStringLiteral("name"), QStringLiteral("%1 — pack revision %2").arg(m_manifest.value(QStringLiteral("title")).toString()).arg(revision)},
        {QStringLiteral("body"), tr("Shared Minecraft pack. Invitation: `%1`\n\n%2").arg(makeCode(m_repositoryId, m_packId),
            m_manifest.value(QStringLiteral("description")).toString())},
        {QStringLiteral("draft"), true}, {QStringLiteral("prerelease"), true}, {QStringLiteral("make_latest"), QStringLiteral("false")}};
    emit status(tr("Creating an unpublished pack revision…"));
    requestJson(api(QStringLiteral("/repos/%1/releases").arg(m_repository)), "POST", payload, true,
        [this](const QJsonValue& value) {
        m_release = value.toObject();
        const qint64 draftId = qint64(positiveId(m_release.value(QStringLiteral("id"))));
        if (!draftId || !m_release.value(QStringLiteral("draft")).toBool()) {
            fail(tr("GitHub did not create a valid unpublished pack revision."));
            return;
        }
        m_ownedDraftId = draftId;
        const QByteArray bytes = QJsonDocument(m_manifest).toJson(QJsonDocument::Indented);
        uploadAsset(QStringLiteral("faustpack.json"), bytes, "application/json", [this](const QJsonValue&) { uploadArchive(); });
    });
}

void GitHubPackService::uploadAsset(const QString& name, const QByteArray& payload, const QByteArray& mime, JsonCallback callback)
{
    QUrl url(m_release.value(QStringLiteral("upload_url")).toString().section('{', 0, 0));
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("name"), name);
    url.setQuery(query);
    if (!validApiUrl(url, true) || url.host() != QLatin1String("uploads.github.com")) {
        fail(tr("GitHub returned an invalid asset upload address."));
        return;
    }
    auto request = requestFor(url, m_token);
    request.setHeader(QNetworkRequest::ContentTypeHeader, QString::fromLatin1(mime));
    auto* reply = m_network.post(request, payload);
    m_reply = reply;
    const auto generation = m_generation;
    connect(reply, &QNetworkReply::uploadProgress, this, &GitHubPackService::progress);
    connect(reply, &QNetworkReply::readyRead, this, [this, reply, generation] {
        if (generation == m_generation && reply->bytesAvailable() > MaximumJsonBytes) {
            fail(tr("GitHub returned too much upload metadata."));
        }
    });
    connect(reply, &QNetworkReply::finished, this,
        [this, reply, payload, callback = std::move(callback), generation] {
        reply->deleteLater();
        if (generation != m_generation) {
            return;
        }
        m_reply.clear();
        const auto bytes = reply->readAll();
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (bytes.size() > MaximumJsonBytes || reply->error() != QNetworkReply::NoError || code != 201) {
            fail(replyError(reply, bytes.left(MaximumJsonBytes)));
            return;
        }
        const auto asset = QJsonDocument::fromJson(bytes).object();
        if (asset.value(QStringLiteral("state")).toString() != QLatin1String("uploaded") ||
            qint64(positiveId(asset.value(QStringLiteral("size")))) != payload.size() ||
            (!assetDigest(asset).isEmpty() && assetDigest(asset) != QString::fromLatin1(QCryptographicHash::hash(payload, QCryptographicHash::Sha256).toHex()))) {
            fail(tr("GitHub did not confirm the manifest upload correctly."));
            return;
        }
        callback(asset);
    });
}

void GitHubPackService::uploadArchive()
{
    auto* file = new QFile(m_archivePath, this);
    if (!file->open(QIODevice::ReadOnly) || file->size() != m_archiveSize) {
        file->deleteLater();
        fail(tr("The exported archive changed before upload. Build the pack again."));
        return;
    }
    QUrl url(m_release.value(QStringLiteral("upload_url")).toString().section('{', 0, 0));
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("name"), QStringLiteral("faustpack.zip"));
    url.setQuery(query);
    if (!validApiUrl(url, true) || url.host() != QLatin1String("uploads.github.com")) {
        file->deleteLater();
        fail(tr("GitHub returned an invalid archive upload address."));
        return;
    }
    auto request = requestFor(url, m_token);
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/zip"));
    request.setHeader(QNetworkRequest::ContentLengthHeader, m_archiveSize);
    auto* reply = m_network.post(request, file);
    file->setParent(reply);
    m_reply = reply;
    const auto generation = m_generation;
    connect(reply, &QNetworkReply::uploadProgress, this, &GitHubPackService::progress);
    connect(reply, &QNetworkReply::readyRead, this, [this, reply, generation] {
        if (generation == m_generation && reply->bytesAvailable() > MaximumJsonBytes) {
            fail(tr("GitHub returned too much archive-upload metadata."));
        }
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, generation] {
        reply->deleteLater();
        if (generation != m_generation) {
            return;
        }
        m_reply.clear();
        const auto bytes = reply->readAll();
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (bytes.size() > MaximumJsonBytes || reply->error() != QNetworkReply::NoError || code != 201) {
            fail(replyError(reply, bytes.left(MaximumJsonBytes)));
            return;
        }
        const auto asset = QJsonDocument::fromJson(bytes).object();
        if (asset.value(QStringLiteral("state")).toString() != QLatin1String("uploaded") ||
            qint64(positiveId(asset.value(QStringLiteral("size")))) != m_archiveSize ||
            (!assetDigest(asset).isEmpty() && assetDigest(asset) != m_archiveHash)) {
            fail(tr("The uploaded archive did not match its declared size or SHA-256."));
            return;
        }
        publishDraft();
    });
    emit status(tr("Uploading the verified pack archive…"));
}

void GitHubPackService::publishDraft()
{
    emit status(tr("Publishing the complete pack revision…"));
    m_publishing = true;
    requestJson(api(QStringLiteral("/repos/%1/releases/%2").arg(m_repository).arg(m_ownedDraftId)), "PATCH",
        QJsonObject{{QStringLiteral("draft"), false}, {QStringLiteral("prerelease"), true},
            {QStringLiteral("make_latest"), QStringLiteral("false")}}, true,
        [this](const QJsonValue& value) {
        const auto release = value.toObject();
        if (release.value(QStringLiteral("draft")).toBool(true) ||
            qint64(positiveId(release.value(QStringLiteral("id")))) != m_ownedDraftId ||
            release.value(QStringLiteral("tag_name")).toString() != releaseTag(m_packId, m_manifest.value(QStringLiteral("revision")).toInt())) {
            // A successful publish must never be deleted as cleanup.
            if (!release.value(QStringLiteral("draft")).toBool(true)) {
                m_ownedDraftId = 0;
            }
            fail(tr("GitHub did not confirm the published pack revision."));
            return;
        }
        RemotePack pack;
        pack.manifest = m_manifest;
        pack.repository = m_repository;
        pack.repositoryId = m_repositoryId;
        pack.releaseId = m_ownedDraftId;
        pack.archiveSha256 = m_archiveHash;
        pack.archiveBytes = m_archiveSize;
        pack.code = makeCode(m_repositoryId, m_packId);
        for (const auto& entry : release.value(QStringLiteral("assets")).toArray()) {
            const auto asset = entry.toObject();
            if (asset.value(QStringLiteral("name")).toString() == QLatin1String("faustpack.zip")) {
                pack.archiveAssetId = qint64(positiveId(asset.value(QStringLiteral("id"))));
                pack.archiveUrl = api(QStringLiteral("/repos/%1/releases/assets/%2").arg(m_repository).arg(pack.archiveAssetId));
            }
        }
        m_ownedDraftId = 0;
        m_publishing = false;
        if (!pack.archiveAssetId) {
            fail(tr("The revision was published, but GitHub did not return its archive. Resolve its code to refresh the metadata."));
            return;
        }
        finish();
        emit published(pack);
    });
}

void GitHubPackService::download(const RemotePack& pack, const QString& destinationPath)
{
    if (!begin()) {
        return;
    }
    const auto manifest = Manifest::fromJson(pack.manifest);
    quint64 repositoryId = 0;
    QString packId;
    if (!manifest || !parseCode(pack.code, &repositoryId, &packId) || manifest->repositoryId != repositoryId ||
        manifest->packId != packId || !repositoryNameValid(pack.repository) || pack.archiveAssetId <= 0 ||
        manifest->archiveSize != pack.archiveBytes || manifest->archiveSha256 != pack.archiveSha256) {
        fail(tr("The pack download metadata is invalid. Resolve the invitation again."));
        return;
    }
    if (destinationPath.isEmpty() || QFileInfo::exists(destinationPath) || QFileInfo(destinationPath).isSymLink()) {
        fail(tr("Choose a fresh temporary path for the pack archive download."));
        return;
    }
    if (!QDir().mkpath(QFileInfo(destinationPath).absolutePath())) {
        fail(tr("Could not create the temporary archive download directory."));
        return;
    }
    m_archiveSize = manifest->archiveSize;
    m_archiveHash = manifest->archiveSha256;
    m_downloadPath = QFileInfo(destinationPath).absoluteFilePath();
    m_downloadFile = std::make_unique<QSaveFile>(m_downloadPath);
    m_downloadFile->setDirectWriteFallback(false);
    if (!m_downloadFile->open(QIODevice::WriteOnly)) {
        fail(tr("Could not create the temporary pack archive: %1").arg(m_downloadFile->errorString()));
        return;
    }
    m_downloadHash = std::make_unique<QCryptographicHash>(QCryptographicHash::Sha256);
    m_downloadReceived = 0;
    emit status(tr("Downloading the pack archive…"));
    downloadChunked(api(QStringLiteral("/repos/%1/releases/assets/%2").arg(pack.repository).arg(pack.archiveAssetId)));
}

void GitHubPackService::downloadChunked(const QUrl& url, int redirectCount)
{
    if (!downloadHostAllowed(url) || redirectCount > MaximumRedirects) {
        fail(tr("The pack archive uses an unsupported download host or too many redirects."));
        return;
    }
    auto* reply = m_network.get(requestFor(url, {}, "application/octet-stream"));
    reply->setReadBufferSize(256 * 1024);
    m_reply = reply;
    const auto generation = m_generation;
    const auto consume = [this, reply, generation] {
        if (generation != m_generation || !m_downloadFile || !m_downloadHash) {
            return;
        }
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (code >= 300 && code < 400) {
            reply->readAll();
            return;
        }
        while (reply->bytesAvailable() > 0) {
            const auto bytes = reply->read(256 * 1024);
            if (bytes.isEmpty()) {
                break;
            }
            if (m_downloadReceived > m_archiveSize - bytes.size()) {
                fail(tr("The archive download exceeds its declared size."));
                return;
            }
            if (m_downloadFile->write(bytes) != bytes.size()) {
                fail(tr("Could not write the temporary pack archive."));
                return;
            }
            m_downloadHash->addData(bytes);
            m_downloadReceived += bytes.size();
            emit progress(m_downloadReceived, m_archiveSize);
        }
    };
    connect(reply, &QNetworkReply::readyRead, this, consume);
    connect(reply, &QNetworkReply::metaDataChanged, this, [this, reply, generation] {
        if (generation == m_generation) {
            const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            const auto length = reply->header(QNetworkRequest::ContentLengthHeader);
            if (code >= 200 && code < 300 && length.isValid() && length.toLongLong() > m_archiveSize) {
                fail(tr("GitHub reported an archive larger than the pack manifest allows."));
            }
        }
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, generation, redirectCount, consume] {
        reply->deleteLater();
        if (generation != m_generation) {
            return;
        }
        m_reply.clear();
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (code >= 300 && code < 400) {
            if (m_downloadReceived != 0) {
                fail(tr("The archive download changed location after data had already arrived."));
                return;
            }
            downloadChunked(reply->url().resolved(reply->attribute(QNetworkRequest::RedirectionTargetAttribute).toUrl()), redirectCount + 1);
            return;
        }
        if (reply->error() != QNetworkReply::NoError || code < 200 || code >= 300) {
            fail(replyError(reply, {}));
            return;
        }
        consume();
        if (generation != m_generation) {
            return;
        }
        if (m_downloadReceived != m_archiveSize || QString::fromLatin1(m_downloadHash->result().toHex()) != m_archiveHash) {
            fail(tr("The downloaded archive failed its size or SHA-256 check. No instance files were changed."));
            return;
        }
        if (!m_downloadFile->commit()) {
            fail(tr("Could not commit the verified archive download."));
            return;
        }
        const auto path = m_downloadPath;
        finish();
        emit downloaded(path);
    });
}
}
