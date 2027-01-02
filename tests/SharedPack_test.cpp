// SPDX-License-Identifier: GPL-3.0-only
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QTemporaryDir>
#include <QTest>

#include "archive/ArchiveWriter.h"
#include "sharing/PackStore.h"

using namespace SharedPacks;

namespace {
bool writeFile(const QString& root, const QString& relative, const QByteArray& bytes)
{
    const QString path = QDir(root).filePath(relative);
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) {
        return false;
    }
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}
QByteArray readFile(const QString& root, const QString& relative)
{
    QFile file(QDir(root).filePath(relative));
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}
QJsonObject components()
{
    return {{"formatVersion", 1}, {"components", QJsonArray{QJsonObject{{"uid", "net.minecraft"}, {"version", "1.12.2"}, {"important", true}}}}};
}
BuildOptions options(int revision = 1)
{
    BuildOptions value;
    value.repositoryId = 123456;
    value.packId = "ABCD2345";
    value.revision = revision;
    value.title = "Shared Test Pack";
    value.description = "A repeatable managed-pack fixture";
    return value;
}
bool makeSource(const QString& root)
{
    return writeFile(root, "mmc-pack.json", QJsonDocument(components()).toJson()) &&
           writeFile(root, "minecraft/mods/example.jar", "fixture jar bytes") &&
           writeFile(root, "minecraft/config/example.properties", "setting=first\n");
}
}

class SharedPackTest : public QObject {
    Q_OBJECT
   private slots:
    void inviteCodesRoundTripAndRejectMalformedInput()
    {
        const InviteCode original{123456, "ABCD2345"};
        const auto parsed = InviteCode::parse(original.encode());
        QVERIFY(parsed.has_value());
        QCOMPARE(parsed->repositoryId, original.repositoryId);
        QCOMPARE(parsed->packId, original.packId);
        QVERIFY(!InviteCode::parse(""));
        QVERIFY(!InviteCode::parse("FAUST-0-ABCD2345"));
        QVERIFY(!InviteCode::parse("FAUST-../../-ABCD2345"));
        QVERIFY(!InviteCode::parse("FAUST-1-TOOLONGPACKIDENTIFIER"));
    }

    void manifestRoundTripAndPathValidation()
    {
        QTemporaryDir source, output;
        QVERIFY(source.isValid() && output.isValid());
        QVERIFY(makeSource(source.path()));
        const auto built = PackStore::build(source.path(), {"minecraft/mods/example.jar", "minecraft/config/example.properties"}, options(), output.path());
        QVERIFY2(built.has_value(), qPrintable(built ? QString() : built.error()));
        const auto parsed = Manifest::fromBytes(built->manifest.toBytes());
        QVERIFY(parsed.has_value());
        QCOMPARE(parsed->toJson(), built->manifest.toJson());
        for (const QString path : {QString("../outside.txt"), QString("minecraft/saves/world/level.dat"), QString("accounts.json"),
                                   QString("instance.cfg"), QString("C:/outside.jar"), QString("minecraft/mods/../outside.jar"),
                                   QString("minecraft/mods/evil.jar:stream"), QString("minecraft/mods/CON.jar")}) {
            QVERIFY2(!validateManagedPath(path), qPrintable(path));
        }
        auto invalid = built->manifest.toJson();
        invalid["schemaVersion"] = 999;
        QVERIFY(!Manifest::fromJson(invalid));
    }

    void candidatesKeepPersonalFilesOut()
    {
        QTemporaryDir source;
        QVERIFY(makeSource(source.path()));
        QVERIFY(writeFile(source.path(), "accounts.json", "secret"));
        QVERIFY(writeFile(source.path(), "minecraft/saves/World/level.dat", "world"));
        QVERIFY(writeFile(source.path(), "minecraft/logs/latest.log", "private log"));
        QVERIFY(writeFile(source.path(), "instance.cfg", "WrapperCommand=command"));
        const auto candidates = PackStore::candidateFiles(source.path());
        QVERIFY(candidates.has_value());
        QVERIFY(candidates->contains("minecraft/mods/example.jar"));
        QVERIFY(candidates->contains("minecraft/config/example.properties"));
        QVERIFY(!candidates->contains("accounts.json"));
        QVERIFY(!candidates->contains("instance.cfg"));
        QVERIFY(!candidates->contains("minecraft/saves/World/level.dat"));
    }

    void installUpdateAndRollbackPreserveWorldAndLocalMods()
    {
        QTemporaryDir source, output1, output2, parent;
        QVERIFY(makeSource(source.path()));
        const auto v1 = PackStore::build(source.path(), {"minecraft/mods/example.jar", "minecraft/config/example.properties"}, options(), output1.path());
        QVERIFY(v1.has_value());
        const QString destination = parent.filePath("Installed");
        const QString code = InviteCode{123456, "ABCD2345"}.encode();
        const auto installed = PackStore::install(destination, "Installed Pack", v1->manifest, v1->archivePath, code, "owner/repo");
        QVERIFY2(installed.has_value(), qPrintable(installed ? QString() : installed.error()));
        QCOMPARE(readFile(destination, "minecraft/config/example.properties"), QByteArray("setting=first\n"));
        QVERIFY(writeFile(destination, "minecraft/mods/local-only.jar", "local mod"));
        QVERIFY(writeFile(destination, "minecraft/saves/World/level.dat", "keep world"));
        QVERIFY(writeFile(destination, "minecraft/config/example.properties", "local edit\n"));
        QVERIFY(writeFile(source.path(), "minecraft/mods/example.jar", "version two"));
        QVERIFY(writeFile(source.path(), "minecraft/config/new.properties", "new=1\n"));
        const auto v2 = PackStore::build(source.path(), {"minecraft/mods/example.jar", "minecraft/config/new.properties"}, options(2), output2.path());
        QVERIFY(v2.has_value());
        const auto diff = PackStore::diff(destination, v2->manifest);
        QVERIFY(diff.has_value());
        QVERIFY(diff->added.contains("minecraft/config/new.properties"));
        QVERIFY(diff->removed.contains("minecraft/config/example.properties"));
        QVERIFY(diff->changed.contains("minecraft/mods/example.jar"));
        const auto updated = PackStore::update(destination, v2->manifest, v2->archivePath, code, "owner/repo");
        QVERIFY2(updated.has_value(), qPrintable(updated ? QString() : updated.error()));
        QCOMPARE(readFile(destination, "minecraft/mods/example.jar"), QByteArray("version two"));
        QCOMPARE(readFile(destination, "minecraft/mods/local-only.jar"), QByteArray("local mod"));
        QCOMPARE(readFile(destination, "minecraft/saves/World/level.dat"), QByteArray("keep world"));
        QVERIFY(!QFile::exists(QDir(destination).filePath("minecraft/config/example.properties")));
        const auto rolledBack = PackStore::rollback(destination, *updated);
        QVERIFY2(rolledBack.has_value(), qPrintable(rolledBack ? QString() : rolledBack.error()));
        QCOMPARE(readFile(destination, "minecraft/config/example.properties"), QByteArray("local edit\n"));
        QCOMPARE(readFile(destination, "minecraft/mods/example.jar"), QByteArray("fixture jar bytes"));
        QVERIFY(!QFile::exists(QDir(destination).filePath("minecraft/config/new.properties")));
        QCOMPARE(readFile(destination, "minecraft/mods/local-only.jar"), QByteArray("local mod"));
        QCOMPARE(readFile(destination, "minecraft/saves/World/level.dat"), QByteArray("keep world"));
        const auto state = PackStore::state(destination);
        QVERIFY(state.has_value());
        QCOMPARE(state->manifest.revision, 1);
    }

    void corruptedArchiveCannotMutateInstalledPack()
    {
        QTemporaryDir source, output, parent;
        QVERIFY(makeSource(source.path()));
        const auto pack = PackStore::build(source.path(), {"minecraft/config/example.properties"}, options(), output.path());
        QVERIFY(pack.has_value());
        QFile file(pack->archivePath);
        QVERIFY(file.open(QIODevice::Append));
        QCOMPARE(file.write("corrupt"), qint64(7));
        file.close();
        QVERIFY(!PackStore::verifyArchive(pack->archivePath, pack->manifest));
        const QString destination = parent.filePath("DoNotCreate");
        QVERIFY(!PackStore::install(destination, "Invalid", pack->manifest, pack->archivePath, InviteCode{123456, "ABCD2345"}.encode()));
        QVERIFY(!QDir(destination).exists());
    }

    void unmanagedCollisionIsRejectedBeforeUpdate()
    {
        QTemporaryDir source, output1, output2, parent;
        QVERIFY(makeSource(source.path()));
        const auto v1 = PackStore::build(source.path(), {"minecraft/config/example.properties"}, options(), output1.path());
        QVERIFY(v1.has_value());
        const QString destination = parent.filePath("Installed");
        const QString code = InviteCode{123456, "ABCD2345"}.encode();
        QVERIFY(PackStore::install(destination, "Test", v1->manifest, v1->archivePath, code).has_value());
        QVERIFY(writeFile(destination, "minecraft/mods/example.jar", "user-owned mod"));
        const auto v2 = PackStore::build(source.path(), {"minecraft/config/example.properties", "minecraft/mods/example.jar"}, options(2), output2.path());
        QVERIFY(v2.has_value());
        const auto diff = PackStore::diff(destination, v2->manifest);
        QVERIFY(diff.has_value());
        QVERIFY(diff->conflicts.contains("minecraft/mods/example.jar"));
        QVERIFY(!PackStore::update(destination, v2->manifest, v2->archivePath, code));
        QCOMPARE(readFile(destination, "minecraft/mods/example.jar"), QByteArray("user-owned mod"));
        QCOMPARE(PackStore::state(destination)->manifest.revision, 1);
    }

    void recoveryRestoresInterruptedUpdateSnapshot()
    {
        QTemporaryDir source, output1, output2, parent;
        QVERIFY(makeSource(source.path()));
        const auto v1 = PackStore::build(source.path(), {"minecraft/config/example.properties"}, options(), output1.path());
        QVERIFY(v1.has_value());
        const QString destination = parent.filePath("Installed");
        const QString code = InviteCode{123456, "ABCD2345"}.encode();
        QVERIFY(PackStore::install(destination, "Test", v1->manifest, v1->archivePath, code).has_value());
        QVERIFY(writeFile(source.path(), "minecraft/config/example.properties", "version two\n"));
        const auto v2 = PackStore::build(source.path(), {"minecraft/config/example.properties"}, options(2), output2.path());
        QVERIFY(v2.has_value());
        const auto updated = PackStore::update(destination, v2->manifest, v2->archivePath, code);
        QVERIFY(updated.has_value());
        QVERIFY(writeFile(destination, ".faustpack/pending.json", QJsonDocument(QJsonObject{{"snapshotId", *updated}}).toJson()));
        QVERIFY(PackStore::recover(destination).has_value());
        QCOMPARE(readFile(destination, "minecraft/config/example.properties"), QByteArray("setting=first\n"));
        QCOMPARE(PackStore::state(destination)->manifest.revision, 1);
        QVERIFY(!QFile::exists(QDir(destination).filePath(".faustpack/pending.json")));
    }
};

QTEST_GUILESS_MAIN(SharedPackTest)
#include "SharedPack_test.moc"
