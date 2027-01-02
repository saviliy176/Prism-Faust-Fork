// SPDX-License-Identifier: GPL-3.0-only
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include "sharing/GitHubPackService.h"
#include "sharing/SharedPack.h"

using namespace SharedPacks;

class GitHubPackServiceTest : public QObject {
    Q_OBJECT
   private:
    static Manifest validManifest()
    {
        Manifest manifest;
        manifest.repositoryId = 123456;
        manifest.packId = QStringLiteral("ABCD2345");
        manifest.revision = 1;
        manifest.title = QStringLiteral("Service validation fixture");
        manifest.components = QJsonObject{{QStringLiteral("formatVersion"), 1},
            {QStringLiteral("components"), QJsonArray{QJsonObject{{QStringLiteral("uid"), QStringLiteral("net.minecraft")},
                {QStringLiteral("version"), QStringLiteral("1.12.2")}, {QStringLiteral("important"), true}}}}};
        manifest.archiveSize = 64;
        manifest.archiveSha256 = QString(64, QLatin1Char('0'));
        return manifest;
    }

    static RemotePack validRemote()
    {
        const auto manifest = validManifest();
        RemotePack pack;
        pack.manifest = manifest.toJson();
        pack.repository = QStringLiteral("owner/repository");
        pack.repositoryId = manifest.repositoryId;
        pack.releaseId = 100;
        pack.archiveAssetId = 200;
        pack.archiveSha256 = manifest.archiveSha256;
        pack.archiveBytes = manifest.archiveSize;
        pack.code = GitHubPackService::makeCode(manifest.repositoryId, manifest.packId);
        return pack;
    }

    void noNetworkRequests(GitHubPackService& service)
    {
        auto* network = service.findChild<QNetworkAccessManager*>();
        QVERIFY(network);
        QCOMPARE(network->findChildren<QNetworkReply*>().size(), 0);
    }

    void terminalFailure(GitHubPackService& service, const QSignalSpy& failed, const QSignalSpy& states)
    {
        QVERIFY(!service.busy());
        QCOMPARE(failed.count(), 1);
        QVERIFY(!failed.at(0).at(0).toString().isEmpty());
        QCOMPARE(states.count(), 2);
        QCOMPARE(states.at(0).at(0).toBool(), true);
        QCOMPARE(states.at(1).at(0).toBool(), false);
        noNetworkRequests(service);
    }

   private slots:
    void codeRoundTrip()
    {
        const QString code = GitHubPackService::makeCode(123456, QStringLiteral("ABCD2345"));
        QVERIFY(code.startsWith(QStringLiteral("FAUST-")));
        quint64 repositoryId = 0;
        QString packId;
        QString error = QStringLiteral("old error");
        QVERIFY(GitHubPackService::parseCode(QStringLiteral("  ") + code.toLower() + QStringLiteral("  "),
            &repositoryId, &packId, &error));
        QCOMPARE(repositoryId, quint64(123456));
        QCOMPARE(packId, QStringLiteral("ABCD2345"));
        QVERIFY(error.isEmpty());
        QCOMPARE(GitHubPackService::makeCode(0, packId), QString());
        QCOMPARE(GitHubPackService::makeCode(repositoryId, QStringLiteral("SHORT")), QString());
    }

    void malformedCodes_data()
    {
        QTest::addColumn<QString>("code");
        QTest::newRow("empty") << QString();
        QTest::newRow("wrong-prefix") << QStringLiteral("OTHER-1-ABCD2345");
        QTest::newRow("zero-repository") << QStringLiteral("FAUST-0-ABCD2345");
        QTest::newRow("repository-overflow") << QStringLiteral("FAUST-ZZZZZZZZZZZZZ-ABCD2345");
        QTest::newRow("path-injection") << QStringLiteral("FAUST-../1-ABCD2345");
        QTest::newRow("short-pack") << QStringLiteral("FAUST-1-ABC");
        QTest::newRow("extra-segment") << QStringLiteral("FAUST-1-ABCD2345-extra");
        QTest::newRow("embedded-newline") << QStringLiteral("FAUST-1-ABCD\n2345");
    }

    void malformedCodes()
    {
        QFETCH(QString, code);
        quint64 repositoryId = 42;
        QString packId = QStringLiteral("unchanged");
        QString error;
        QVERIFY(!GitHubPackService::parseCode(code, &repositoryId, &packId, &error));
        QCOMPARE(repositoryId, quint64(42));
        QCOMPARE(packId, QStringLiteral("unchanged"));
        QVERIFY(!error.isEmpty());
        GitHubPackService service;
        QSignalSpy failed(&service, &GitHubPackService::failed);
        QSignalSpy states(&service, &GitHubPackService::busyChanged);
        service.resolve(code);
        terminalFailure(service, failed, states);
    }

    void malformedRepositories_data()
    {
        QTest::addColumn<QString>("repository");
        QTest::newRow("empty") << QString();
        QTest::newRow("owner-only") << QStringLiteral("owner");
        QTest::newRow("three-parts") << QStringLiteral("owner/repo/extra");
        QTest::newRow("url") << QStringLiteral("https://github.com/owner/repo");
        QTest::newRow("parent-directory") << QStringLiteral("owner/..");
        QTest::newRow("current-directory") << QStringLiteral("owner/.");
        QTest::newRow("control-character") << QStringLiteral("owner/repo\nother");
    }

    void malformedRepositories()
    {
        QFETCH(QString, repository);
        GitHubPackService service;
        QSignalSpy failed(&service, &GitHubPackService::failed);
        QSignalSpy states(&service, &GitHubPackService::busyChanged);
        service.inspectRepository(repository);
        terminalFailure(service, failed, states);
    }

    void invalidTokenIsNotEchoedAndDoesNotStartNetwork()
    {
        GitHubPackService service;
        QSignalSpy failed(&service, &GitHubPackService::failed);
        QSignalSpy states(&service, &GitHubPackService::busyChanged);
        service.setToken(QStringLiteral("test-sensitive-value\ninvalid"));
        QCOMPARE(failed.count(), 1);
        QVERIFY(!failed.at(0).at(0).toString().contains(QStringLiteral("test-sensitive-value")));
        QVERIFY(states.isEmpty());
        noNetworkRequests(service);
        failed.clear();
        service.verifyAccount();
        terminalFailure(service, failed, states);
    }

    void publishInvalidManifestDoesNotStartNetwork()
    {
        GitHubPackService service;
        service.setToken(QStringLiteral("syntactically-valid-test-token"));
        QSignalSpy failed(&service, &GitHubPackService::failed);
        QSignalSpy states(&service, &GitHubPackService::busyChanged);
        service.publish(QStringLiteral("owner/repository"), QJsonObject{{QStringLiteral("schemaVersion"), 1}}, QStringLiteral("missing.zip"));
        terminalFailure(service, failed, states);
    }

    void publishInvalidRepositoryDoesNotStartNetwork()
    {
        const auto manifest = validManifest();
        QVERIFY(manifest.validate().has_value());
        GitHubPackService service;
        service.setToken(QStringLiteral("syntactically-valid-test-token"));
        QSignalSpy failed(&service, &GitHubPackService::failed);
        QSignalSpy states(&service, &GitHubPackService::busyChanged);
        service.publish(QStringLiteral("owner/../repository"), manifest.toJson(), QStringLiteral("missing.zip"));
        terminalFailure(service, failed, states);
    }

    void missingArchiveDoesNotStartNetwork()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto manifest = validManifest();
        QVERIFY(manifest.validate().has_value());
        GitHubPackService service;
        service.setToken(QStringLiteral("syntactically-valid-test-token"));
        QSignalSpy failed(&service, &GitHubPackService::failed);
        QSignalSpy states(&service, &GitHubPackService::busyChanged);
        service.publish(QStringLiteral("owner/repository"), manifest.toJson(), directory.filePath(QStringLiteral("missing.zip")));
        terminalFailure(service, failed, states);
    }

    void changedArchiveSizeDoesNotStartNetwork()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.filePath(QStringLiteral("changed.zip"));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write("short", 5), qint64(5));
        file.close();
        GitHubPackService service;
        service.setToken(QStringLiteral("syntactically-valid-test-token"));
        QSignalSpy failed(&service, &GitHubPackService::failed);
        QSignalSpy states(&service, &GitHubPackService::busyChanged);
        service.publish(QStringLiteral("owner/repository"), validManifest().toJson(), path);
        terminalFailure(service, failed, states);
        QCOMPARE(QFileInfo(path).size(), qint64(5));
    }

    void malformedRemoteCannotClobberExistingFile()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.filePath(QStringLiteral("existing.zip"));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        const QByteArray original("keep this existing file");
        QCOMPARE(file.write(original), qint64(original.size()));
        file.close();
        GitHubPackService service;
        QSignalSpy failed(&service, &GitHubPackService::failed);
        QSignalSpy states(&service, &GitHubPackService::busyChanged);
        service.download(RemotePack{}, path);
        terminalFailure(service, failed, states);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), original);
    }

    void validRemoteCannotOverwriteExistingDestination()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.filePath(QStringLiteral("existing.zip"));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        const QByteArray original("existing destination");
        QCOMPARE(file.write(original), qint64(original.size()));
        file.close();
        const QStringList originalFiles = QDir(directory.path()).entryList(QDir::Files | QDir::Hidden);
        GitHubPackService service;
        QSignalSpy failed(&service, &GitHubPackService::failed);
        QSignalSpy states(&service, &GitHubPackService::busyChanged);
        service.download(validRemote(), path);
        terminalFailure(service, failed, states);
        QCOMPARE(QDir(directory.path()).entryList(QDir::Files | QDir::Hidden), originalFiles);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), original);
    }

    void mismatchedRemoteDoesNotCreateDestinationDirectories()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        auto remote = validRemote();
        remote.archiveSha256 = QString(64, QLatin1Char('f'));
        const QString parent = directory.filePath(QStringLiteral("must-not-exist"));
        GitHubPackService service;
        QSignalSpy failed(&service, &GitHubPackService::failed);
        QSignalSpy states(&service, &GitHubPackService::busyChanged);
        service.download(remote, QDir(parent).filePath(QStringLiteral("pack.zip")));
        terminalFailure(service, failed, states);
        QVERIFY(!QFileInfo::exists(parent));
    }

    void rememberWithoutVerifiedLoginNeverTouchesCredentialStore()
    {
        GitHubPackService service;
        QString error;
        QVERIFY(!service.rememberCredential(&error));
        QVERIFY(!error.isEmpty());
        service.setToken(QStringLiteral("syntactically-valid-test-token"));
        error.clear();
        QVERIFY(!service.rememberCredential(&error));
        QVERIFY(!error.isEmpty());
        noNetworkRequests(service);
        QVERIFY(!service.busy());
    }

    void failureIsTerminalBeforeNextOperationStarts()
    {
        GitHubPackService service;
        QStringList order;
        int failureCount = 0;
        connect(&service, &GitHubPackService::busyChanged, &service, [&order](bool busy) {
            order << (busy ? QStringLiteral("busy") : QStringLiteral("idle"));
        });
        connect(&service, &GitHubPackService::failed, &service, [&](const QString&) {
            order << QStringLiteral("failed");
            QVERIFY(!service.busy());
            if (++failureCount == 1) {
                service.inspectRepository(QStringLiteral("invalid"));
            }
        });
        service.resolve(QStringLiteral("invalid"));
        QCOMPARE(failureCount, 2);
        QCOMPARE(order, QStringList({QStringLiteral("busy"), QStringLiteral("idle"), QStringLiteral("failed"),
            QStringLiteral("busy"), QStringLiteral("idle"), QStringLiteral("failed")}));
        noNetworkRequests(service);
    }

    void idleCancellationIsHarmless()
    {
        GitHubPackService service;
        QSignalSpy failed(&service, &GitHubPackService::failed);
        QSignalSpy states(&service, &GitHubPackService::busyChanged);
        service.cancel();
        service.cancel();
        QVERIFY(!service.busy());
        QVERIFY(failed.isEmpty());
        QVERIFY(states.isEmpty());
        noNetworkRequests(service);
    }
};

QTEST_GUILESS_MAIN(GitHubPackServiceTest)
#include "GitHubPackService_test.moc"
