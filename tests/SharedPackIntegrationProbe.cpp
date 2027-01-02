// SPDX-License-Identifier: GPL-3.0-only
#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QTimer>
#include <cstdio>
#include <functional>
#include <stdexcept>

#include "sharing/GitHubPackService.h"
#include "sharing/PackStore.h"

using namespace SharedPacks;

namespace {
void check(bool value, const QString& message)
{
    if (!value) throw std::runtime_error(message.toUtf8().constData());
}

template<class T>
T checked(Result<T> result)
{
    if (!result) throw std::runtime_error(result.error().toUtf8().constData());
    return std::move(*result);
}

void checked(Result<> result)
{
    if (!result) throw std::runtime_error(result.error().toUtf8().constData());
}

void write(const QString& path, const QByteArray& bytes)
{
    check(QDir().mkpath(QFileInfo(path).absolutePath()), QStringLiteral("Could not create fixture directory"));
    QSaveFile file(path);
    check(file.open(QIODevice::WriteOnly), QStringLiteral("Could not open fixture file"));
    check(file.write(bytes) == bytes.size() && file.commit(), QStringLiteral("Could not write fixture file"));
}

QByteArray read(const QString& path)
{
    QFile file(path);
    check(file.open(QIODevice::ReadOnly), QStringLiteral("Could not read fixture file"));
    return file.readAll();
}

class Waiter {
   public:
    QEventLoop loop;
    explicit Waiter(GitHubPackService& service) : m_service(service)
    {
        QObject::connect(&service, &GitHubPackService::failed, &loop, [this](const QString& error) {
            if (!m_finished) {
                m_error = error;
                complete();
            }
        });
        m_timer.setSingleShot(true);
        QObject::connect(&m_timer, &QTimer::timeout, &loop, [this] {
            if (!m_finished) {
                m_error = QStringLiteral("The live pack operation timed out");
                complete();
                m_service.cancel();
            }
        });
    }

    void complete()
    {
        m_finished = true;
        loop.quit();
    }

    void run(const std::function<void()>& start)
    {
        m_timer.start(180000);
        start();
        if (!m_finished) loop.exec();
        m_timer.stop();
        check(m_error.isEmpty(), m_error);
        check(!m_service.busy(), QStringLiteral("The service remained busy after its terminal signal"));
    }

   private:
    GitHubPackService& m_service;
    QTimer m_timer;
    bool m_finished = false;
    QString m_error;
};

QString verify(GitHubPackService& author)
{
    Waiter wait(author);
    QString login;
    QObject::connect(&author, &GitHubPackService::accountVerified, &wait.loop, [&](const QString& value) {
        login = value;
        wait.complete();
    });
    wait.run([&] { author.verifyAccount(); });
    check(!login.isEmpty(), QStringLiteral("GitHub verification returned no account name"));
    return login;
}

quint64 inspect(GitHubPackService& author, QString& repository)
{
    Waiter wait(author);
    quint64 id = 0;
    QObject::connect(&author, &GitHubPackService::repositoryReady, &wait.loop, [&](const QString& name, quint64 value) {
        repository = name;
        id = value;
        wait.complete();
    });
    wait.run([&] { author.inspectRepository(repository); });
    check(id != 0, QStringLiteral("GitHub returned no repository ID"));
    return id;
}

RemotePack publish(GitHubPackService& author, const QString& repository, const ExportedPack& exported)
{
    Waiter wait(author);
    RemotePack remote;
    QObject::connect(&author, &GitHubPackService::published, &wait.loop, [&](const RemotePack& value) {
        remote = value;
        wait.complete();
    });
    wait.run([&] { author.publish(repository, exported.manifest.toJson(), exported.archivePath); });
    check(!remote.code.isEmpty() && remote.releaseId > 0, QStringLiteral("Publication returned no invitation or release"));
    return remote;
}

RemotePack resolve(GitHubPackService& recipient, const QString& code)
{
    Waiter wait(recipient);
    RemotePack remote;
    QObject::connect(&recipient, &GitHubPackService::resolved, &wait.loop, [&](const RemotePack& value) {
        remote = value;
        wait.complete();
    });
    wait.run([&] { recipient.resolve(code); });
    check(remote.code == code, QStringLiteral("Resolved invitation did not match the published invitation"));
    return remote;
}

void download(GitHubPackService& recipient, const RemotePack& remote, const QString& destination)
{
    Waiter wait(recipient);
    QString returned;
    QObject::connect(&recipient, &GitHubPackService::downloaded, &wait.loop, [&](const QString& path) {
        returned = path;
        wait.complete();
    });
    wait.run([&] { recipient.download(remote, destination); });
    check(QFileInfo(returned).absoluteFilePath() == QFileInfo(destination).absoluteFilePath(),
        QStringLiteral("Download destination did not match"));
}
}

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    QString output;
    bool ownsOutput = false;
    QJsonObject report{{QStringLiteral("passed"), false}, {QStringLiteral("gameLaunched"), false},
        {QStringLiteral("anonymousRecipient"), true}};
    try {
        check(argc == 2, QStringLiteral("Usage: SharedPackIntegrationProbe <fresh-absolute-output-directory>"));
        output = QString::fromLocal8Bit(argv[1]);
        check(QDir::isAbsolutePath(output) && !QFileInfo::exists(output), QStringLiteral("The probe requires a fresh absolute output directory"));
        check(QDir().mkpath(output), QStringLiteral("Could not create the integration output directory"));
        ownsOutput = true;
        QFile input;
        check(input.open(stdin, QIODevice::ReadOnly), QStringLiteral("Could not open JSON input"));
        QByteArray bytes = input.read(16385);
        check(!bytes.isEmpty() && bytes.size() <= 16384, QStringLiteral("JSON input is empty or exceeds its limit"));
        QJsonDocument document = QJsonDocument::fromJson(bytes);
        bytes.fill('\0');
        check(document.isObject(), QStringLiteral("Expected JSON object input"));
        QJsonObject credentials = document.object();
        document = {};
        QString token = credentials.take(QStringLiteral("token")).toString();
        QString repository = credentials.take(QStringLiteral("repository")).toString().trimmed();
        const QString resumeCode = credentials.take(QStringLiteral("resumeCode")).toString().trimmed();
        const QString resumeManifest = credentials.take(QStringLiteral("resumeManifest")).toString();
        const QString resumeArchive = credentials.take(QStringLiteral("resumeArchive")).toString();
        const bool existingRevisionTwo = credentials.take(QStringLiteral("existingRevisionTwo")).toBool(false);
        credentials = {};
        check(!token.isEmpty() && !repository.isEmpty(), QStringLiteral("The input requires a token and repository"));
        check(!existingRevisionTwo || !resumeCode.isEmpty(), QStringLiteral("An existing revision two requires a resume invitation"));
        check((resumeManifest.isEmpty() && resumeArchive.isEmpty()) ||
            (!resumeCode.isEmpty() && QDir::isAbsolutePath(resumeManifest) && QDir::isAbsolutePath(resumeArchive)),
            QStringLiteral("Reused revision one requires absolute manifest and archive paths and a resume invitation"));
        GitHubPackService author;
        author.setToken(token);
        token.fill(QChar::Null);
        const QString login = verify(author);
        const quint64 repositoryId = inspect(author, repository);
        quint64 resumeRepositoryId = 0;
        QString resumePackId;
        QString resumeError;
        if (!resumeCode.isEmpty()) {
            check(GitHubPackService::parseCode(resumeCode, &resumeRepositoryId, &resumePackId, &resumeError), resumeError);
            check(resumeRepositoryId == repositoryId, QStringLiteral("The resume invitation belongs to a different repository"));
        }
        report.insert(QStringLiteral("repository"), repository);
        report.insert(QStringLiteral("author"), login);
        report.insert(QStringLiteral("repositoryId"), QString::number(repositoryId));

        const QString source = QDir(output).filePath(QStringLiteral("source-instance"));
        check(QDir().mkpath(source), QStringLiteral("Could not create source instance"));
        const QJsonObject components{{QStringLiteral("formatVersion"), 1}, {QStringLiteral("components"), QJsonArray{
            QJsonObject{{QStringLiteral("uid"), QStringLiteral("net.minecraft")}, {QStringLiteral("version"), QStringLiteral("1.12.2")},
                {QStringLiteral("important"), true}}}}};
        write(QDir(source).filePath(QStringLiteral("mmc-pack.json")), QJsonDocument(components).toJson());
        write(QDir(source).filePath(QStringLiteral("instance.cfg")), "[General]\nInstanceType=OneSix\nname=Faust Sharing Example\n");
        const QString managed = QStringLiteral("minecraft/config/faust-example.properties");
        const QString added = QStringLiteral("minecraft/config/faust-extra.properties");
        const QByteArray firstContents("revision=1\nsetting=vanilla\n");
        const QByteArray localContents("revision=local\nsetting=keep-my-edit\n");
        const QByteArray secondContents("revision=2\nsetting=updated\n");
        const QByteArray addedContents("new-option=true\n");
        write(QDir(source).filePath(managed), firstContents);
        BuildOptions options;
        options.repositoryId = repositoryId;
        options.packId = resumeCode.isEmpty() ? newPackId() : resumePackId;
        options.title = QStringLiteral("Faust Sharing Example — Vanilla 1.12.2");
        options.description = QStringLiteral("Public integration example for invitation-code pack sharing. Contains only the vanilla version descriptor and small example configuration files.");
        options.revision = 1;
        // The recipient service deliberately never receives a token.
        GitHubPackService recipient;
        RemotePack published1;
        RemotePack remote1;
        const bool priorDownloadReused = !resumeManifest.isEmpty();
        if (resumeCode.isEmpty()) {
            const auto exported1 = checked(PackStore::build(source, {managed}, options, QDir(output).filePath(QStringLiteral("export-1"))));
            published1 = publish(author, repository, exported1);
            report.insert(QStringLiteral("invitationCode"), published1.code);
            report.insert(QStringLiteral("firstReleaseId"), published1.releaseId);
            remote1 = resolve(recipient, published1.code);
        } else {
            const QString canonicalCode = GitHubPackService::makeCode(repositoryId, resumePackId);
            report.insert(QStringLiteral("invitationCode"), canonicalCode);
            report.insert(QStringLiteral("resumedRevisionOne"), true);
            if (priorDownloadReused) {
                const QFileInfo manifestFile(resumeManifest);
                check(manifestFile.isFile() && !manifestFile.isSymLink() && manifestFile.size() <= 4LL * 1024 * 1024,
                    QStringLiteral("The reused manifest is not a bounded regular file"));
                const auto reused = checked(Manifest::fromBytes(read(resumeManifest)));
                check(reused.repositoryId == repositoryId && reused.packId == resumePackId && reused.revision == 1,
                    QStringLiteral("The reused manifest does not describe revision one of this invitation"));
                checked(PackStore::verifyArchive(resumeArchive, reused));
                remote1.manifest = reused.toJson();
                remote1.repository = repository;
                remote1.repositoryId = repositoryId;
                remote1.code = canonicalCode;
                remote1.archiveBytes = reused.archiveSize;
                remote1.archiveSha256 = reused.archiveSha256;
            } else {
                check(!existingRevisionTwo, QStringLiteral("Existing revision two requires the previously downloaded revision one fixture"));
                remote1 = resolve(recipient, canonicalCode);
            }
            published1 = remote1;
        }
        report.insert(QStringLiteral("invitationCode"), published1.code);
        if (published1.releaseId > 0) report.insert(QStringLiteral("firstReleaseId"), published1.releaseId);
        report.insert(QStringLiteral("resumedRevisionOne"), !resumeCode.isEmpty());
        report.insert(QStringLiteral("priorDownloadReused"), priorDownloadReused);
        const auto manifest1 = checked(Manifest::fromJson(remote1.manifest));
        check(manifest1.revision == 1, QStringLiteral("Anonymous lookup did not resolve revision one"));
        const QString archive1 = priorDownloadReused ? resumeArchive : QDir(output).filePath(QStringLiteral("download-1.zip"));
        if (!priorDownloadReused) download(recipient, remote1, archive1);
        checked(PackStore::verifyArchive(archive1, manifest1));
        const QString installed = QDir(output).filePath(QStringLiteral("installed-instance"));
        checked(PackStore::install(installed, QStringLiteral("Shared Vanilla Example"), manifest1, archive1, remote1.code, repository));
        check(read(QDir(installed).filePath(managed)) == firstContents, QStringLiteral("Installed managed file differs"));
        check(checked(PackStore::state(installed)).manifest.revision == 1, QStringLiteral("Installed state is not revision one"));
        write(QDir(installed).filePath(managed), localContents);
        const QString unmanaged = QStringLiteral("minecraft/config/local-only.properties");
        const QString world = QStringLiteral("minecraft/saves/KeepWorld/level.dat");
        const QByteArray unmanagedContents("local-only=preserve\n");
        const QByteArray worldContents("private-world-sentinel\n");
        write(QDir(installed).filePath(unmanaged), unmanagedContents);
        write(QDir(installed).filePath(world), worldContents);

        options.revision = 2;
        write(QDir(source).filePath(managed), secondContents);
        write(QDir(source).filePath(added), addedContents);
        const auto exported2 = checked(PackStore::build(source, {managed, added}, options, QDir(output).filePath(QStringLiteral("export-2"))));
        if (!existingRevisionTwo) {
            const auto published2 = publish(author, repository, exported2);
            check(published2.code == published1.code, QStringLiteral("Invitation changed between revisions"));
            report.insert(QStringLiteral("secondReleaseId"), published2.releaseId);
        }
        const auto remote2 = resolve(recipient, published1.code);
        const auto manifest2 = checked(Manifest::fromJson(remote2.manifest));
        check(manifest2.revision == 2, QStringLiteral("Stable invitation did not resolve revision two"));
        report.insert(QStringLiteral("secondReleaseId"), remote2.releaseId);
        auto expectedFixture = exported2.manifest.toJson();
        auto actualFixture = manifest2.toJson();
        expectedFixture.remove(QStringLiteral("archive"));
        actualFixture.remove(QStringLiteral("archive"));
        check(actualFixture == expectedFixture, QStringLiteral("Published revision two does not match the expected fixture metadata and file hashes"));
        const auto diff = checked(PackStore::diff(installed, manifest2));
        check(diff.added.contains(added) && diff.changed.contains(managed) && diff.modifiedLocally.contains(managed) && diff.conflicts.isEmpty(),
            QStringLiteral("Revision diff did not identify new, changed and locally edited files"));
        const QString archive2 = QDir(output).filePath(QStringLiteral("download-2.zip"));
        download(recipient, remote2, archive2);
        checked(PackStore::verifyArchive(archive2, manifest2));
        const QString latestInstalled = QDir(output).filePath(QStringLiteral("latest-installed-instance"));
        checked(PackStore::install(latestInstalled, QStringLiteral("Latest Shared Vanilla Example"), manifest2, archive2, remote2.code, repository));
        check(read(QDir(latestInstalled).filePath(managed)) == secondContents &&
            read(QDir(latestInstalled).filePath(added)) == addedContents &&
            checked(PackStore::state(latestInstalled)).manifest.revision == 2,
            QStringLiteral("Fresh installation of the latest revision did not match revision two"));
        const QString snapshot = checked(PackStore::update(installed, manifest2, archive2, remote2.code, repository));
        check(!snapshot.isEmpty(), QStringLiteral("Update did not produce a snapshot"));
        check(read(QDir(installed).filePath(managed)) == secondContents && read(QDir(installed).filePath(added)) == addedContents,
            QStringLiteral("Updated files did not match revision two"));
        check(checked(PackStore::state(installed)).manifest.revision == 2, QStringLiteral("Updated state is not revision two"));
        check(read(QDir(installed).filePath(unmanaged)) == unmanagedContents && read(QDir(installed).filePath(world)) == worldContents,
            QStringLiteral("Update changed unmanaged files or the world sentinel"));
        checked(PackStore::rollback(installed, snapshot));
        check(read(QDir(installed).filePath(managed)) == localContents, QStringLiteral("Rollback did not restore the pre-update local edit"));
        check(!QFileInfo::exists(QDir(installed).filePath(added)), QStringLiteral("Rollback kept a newly added managed file"));
        check(checked(PackStore::state(installed)).manifest.revision == 1, QStringLiteral("Rollback did not restore revision one metadata"));
        check(read(QDir(installed).filePath(unmanaged)) == unmanagedContents && read(QDir(installed).filePath(world)) == worldContents,
            QStringLiteral("Rollback changed unmanaged files or the world sentinel"));
        report.insert(QStringLiteral("publishedRevisions"), existingRevisionTwo ? QJsonArray{} :
            (resumeCode.isEmpty() ? QJsonArray{1, 2} : QJsonArray{2}));
        report.insert(QStringLiteral("resumedRevisions"), existingRevisionTwo ? QJsonArray{1, 2} :
            (resumeCode.isEmpty() ? QJsonArray{} : QJsonArray{1}));
        report.insert(QStringLiteral("installedRevisionOne"), true);
        report.insert(QStringLiteral("freshInstalledRevisionTwo"), true);
        report.insert(QStringLiteral("resolvedLatestRevisionTwo"), true);
        report.insert(QStringLiteral("diffDetectedLocalEdit"), true);
        report.insert(QStringLiteral("updatedRevisionTwo"), true);
        report.insert(QStringLiteral("rollbackRestoredLocalEdit"), true);
        report.insert(QStringLiteral("unmanagedFilesPreserved"), true);
        report.insert(QStringLiteral("worldFilesPreserved"), true);
        report.insert(QStringLiteral("passed"), true);
        write(QDir(output).filePath(QStringLiteral("report.json")), QJsonDocument(report).toJson());
        std::fputs(QJsonDocument(report).toJson().constData(), stdout);
        return 0;
    } catch (const std::exception& exception) {
        report.insert(QStringLiteral("error"), QString::fromUtf8(exception.what()));
        if (ownsOutput && !output.isEmpty() && QFileInfo(output).isDir()) {
            QFile file(QDir(output).filePath(QStringLiteral("failed-report.json")));
            if (file.open(QIODevice::WriteOnly)) file.write(QJsonDocument(report).toJson());
        }
        std::fputs(QJsonDocument(report).toJson().constData(), stderr);
        return 1;
    }
}
