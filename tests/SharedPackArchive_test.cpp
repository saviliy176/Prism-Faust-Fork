// SPDX-License-Identifier: GPL-3.0-only
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QTest>
#include <archive.h>
#include <archive_entry.h>
#include <memory>

#include "sharing/PackStore.h"

using namespace SharedPacks;

namespace {
bool writeFixture(const QString& root, const QString& relative, const QByteArray& bytes)
{
    const QString path = QDir(root).filePath(relative);
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) return false;
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}

QByteArray readFixture(const QString& root, const QString& relative)
{
    QFile file(QDir(root).filePath(relative));
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

QJsonObject componentFixture()
{
    return { { "formatVersion", 1 }, { "components", QJsonArray{ QJsonObject{ { "uid", "net.minecraft" }, { "version", "1.12.2" }, { "important", true } } } } };
}

BuildOptions packOptions(int revision = 1)
{
    BuildOptions result;
    result.repositoryId = 753951;
    result.packId = QStringLiteral("ABCD7892");
    result.revision = revision;
    result.title = QStringLiteral("Archive validation fixture");
    return result;
}

bool makePackSource(const QString& root)
{
    return writeFixture(root, "mmc-pack.json", QJsonDocument(componentFixture()).toJson()) &&
           writeFixture(root, "minecraft/config/main.properties", "value=original\n") &&
           writeFixture(root, "minecraft/mods/base.jar", "base version one");
}

QString fixtureCode()
{
    return InviteCode{ 753951, QStringLiteral("ABCD7892") }.encode();
}

struct ZipEntry {
    QString path;
    QByteArray data;
    QString symlink;
};

bool writeZip(const QString& path, const QList<ZipEntry>& files)
{
    std::unique_ptr<archive, decltype(&archive_write_free)> writer(archive_write_new(), &archive_write_free);
    if (!writer || archive_write_set_format_zip(writer.get()) != ARCHIVE_OK) return false;
    const auto wide = path.toStdWString();
    if (archive_write_open_filename_w(writer.get(), wide.c_str()) != ARCHIVE_OK) return false;
    for (const auto& file : files) {
        std::unique_ptr<archive_entry, decltype(&archive_entry_free)> entry(archive_entry_new(), &archive_entry_free);
        if (!entry) return false;
        const auto name = file.path.toUtf8();
        archive_entry_set_pathname_utf8(entry.get(), name.constData());
        archive_entry_set_perm(entry.get(), 0644);
        if (file.symlink.isEmpty()) {
            archive_entry_set_filetype(entry.get(), AE_IFREG);
            archive_entry_set_size(entry.get(), file.data.size());
        } else {
            archive_entry_set_filetype(entry.get(), AE_IFLNK);
            const auto target = file.symlink.toUtf8();
            archive_entry_set_symlink_utf8(entry.get(), target.constData());
            archive_entry_set_size(entry.get(), 0);
        }
        if (archive_write_header(writer.get(), entry.get()) != ARCHIVE_OK) return false;
        if (file.symlink.isEmpty() && archive_write_data(writer.get(), file.data.constData(), file.data.size()) != file.data.size()) return false;
        if (archive_write_finish_entry(writer.get()) != ARCHIVE_OK) return false;
    }
    return archive_write_close(writer.get()) == ARCHIVE_OK;
}

bool replaceArchiveMetadata(Manifest& manifest, const QString& path)
{
    const auto hash = sha256File(path, MaximumArchiveSize);
    if (!hash) return false;
    manifest.archiveSha256 = *hash;
    manifest.archiveSize = QFileInfo(path).size();
    return true;
}
}

class SharedPackArchiveTest : public QObject {
    Q_OBJECT
   private slots:
    void unsafeZipPathsRejectedDespiteMatchingArchiveDigest_data()
    {
        QTest::addColumn<QString>("zipPath");
        QTest::newRow("parent escape") << QString("../outside.properties");
        QTest::newRow("absolute unix") << QString("/outside.properties");
        QTest::newRow("absolute windows") << QString("C:/outside.properties");
        QTest::newRow("backslash traversal") << QString("minecraft/config/..\\outside.properties");
        QTest::newRow("undeclared safe file") << QString("minecraft/config/undeclared.properties");
    }

    void unsafeZipPathsRejectedDespiteMatchingArchiveDigest()
    {
        QFETCH(QString, zipPath);
        QTemporaryDir source, output, parent;
        QVERIFY(source.isValid() && output.isValid() && parent.isValid());
        QVERIFY(makePackSource(source.path()));
        auto pack = PackStore::build(source.path(), { "minecraft/config/main.properties" }, packOptions(), output.path());
        QVERIFY2(pack.has_value(), qPrintable(pack ? QString() : pack.error()));
        QVERIFY(writeZip(pack->archivePath, { { zipPath, "value=original\n", {} } }));
        QVERIFY(replaceArchiveMetadata(pack->manifest, pack->archivePath));
        QVERIFY(pack->manifest.validate());
        QVERIFY(!PackStore::verifyArchive(pack->archivePath, pack->manifest));
        const QString destination = parent.filePath("Rejected");
        QVERIFY(!PackStore::install(destination, "Rejected", pack->manifest, pack->archivePath, fixtureCode()));
        QVERIFY(!QDir(destination).exists());
        QVERIFY(!QFileInfo::exists(parent.filePath("outside.properties")));
    }

    void zipSymlinkIsRejected()
    {
        QTemporaryDir source, output;
        QVERIFY(makePackSource(source.path()));
        auto pack = PackStore::build(source.path(), { "minecraft/config/main.properties" }, packOptions(), output.path());
        QVERIFY(pack.has_value());
        QVERIFY(writeZip(pack->archivePath, { { "minecraft/config/main.properties", {}, "../../../outside.properties" } }));
        QVERIFY(replaceArchiveMetadata(pack->manifest, pack->archivePath));
        QVERIFY(!PackStore::verifyArchive(pack->archivePath, pack->manifest));
    }

    void duplicateZipEntriesAndUndeclaredEntriesAreRejected()
    {
        QTemporaryDir source, output;
        QVERIFY(makePackSource(source.path()));
        auto pack = PackStore::build(source.path(), { "minecraft/config/main.properties", "minecraft/mods/base.jar" }, packOptions(), output.path());
        QVERIFY(pack.has_value());
        QVERIFY(writeZip(pack->archivePath, { { "minecraft/config/main.properties", "value=original\n", {} },
            { "minecraft/config/main.properties", "value=original\n", {} } }));
        QVERIFY(replaceArchiveMetadata(pack->manifest, pack->archivePath));
        QVERIFY(!PackStore::verifyArchive(pack->archivePath, pack->manifest));
        QVERIFY(writeZip(pack->archivePath, { { "minecraft/config/main.properties", "value=original\n", {} },
            { "minecraft/mods/base.jar", "base version one", {} }, { "minecraft/config/extra.properties", "extra=1", {} } }));
        QVERIFY(replaceArchiveMetadata(pack->manifest, pack->archivePath));
        QVERIFY(!PackStore::verifyArchive(pack->archivePath, pack->manifest));
    }

    void manifestRejectsCaseAliasesAndBounds()
    {
        QTemporaryDir source, output;
        QVERIFY(makePackSource(source.path()));
        const auto pack = PackStore::build(source.path(), { "minecraft/config/main.properties" }, packOptions(), output.path());
        QVERIFY(pack.has_value());
        auto manifest = pack->manifest;
        auto duplicate = manifest.files.first();
        duplicate.path = QStringLiteral("minecraft/config/MAIN.properties");
        manifest.files.append(duplicate);
        QVERIFY(!manifest.validate());
        manifest = pack->manifest;
        manifest.files.first().path = "minecraft/config/Folder/a.properties";
        duplicate.path = "minecraft/config/folder/b.properties";
        manifest.files.append(duplicate);
        QVERIFY(!manifest.validate());
        manifest = pack->manifest;
        manifest.files.first().size = MaximumFileSize + 1;
        QVERIFY(!manifest.validate());
        manifest = pack->manifest;
        manifest.archiveSize = MaximumArchiveSize + 1;
        QVERIFY(!manifest.validate());
        manifest = pack->manifest;
        manifest.files.clear();
        for (int i = 0; i <= MaximumFiles; ++i) {
            auto file = duplicate;
            file.path = QString("minecraft/mods/file%1.jar").arg(i);
            manifest.files.append(file);
        }
        QVERIFY(!manifest.validate());
        QVERIFY(!Manifest::fromBytes(QByteArray(4 * 1024 * 1024 + 1, ' ')));
        QVERIFY(!validateManagedPath(QString::fromUtf8("minecraft/config/e\xCC\x81.properties")));
    }

    void multiUpdateRollbackRestoresEarlierManagedSetAndPreservesLocalFiles()
    {
        QTemporaryDir source, output1, output2, output3, parent;
        QVERIFY(makePackSource(source.path()));
        const auto v1 = PackStore::build(source.path(), { "minecraft/config/main.properties", "minecraft/mods/base.jar" }, packOptions(), output1.path());
        QVERIFY(v1.has_value());
        const QString destination = parent.filePath("Installed");
        QVERIFY(PackStore::install(destination, "Test", v1->manifest, v1->archivePath, fixtureCode()));
        QVERIFY(writeFixture(destination, "minecraft/config/main.properties", "local edit to version one\n"));
        QVERIFY(writeFixture(destination, "minecraft/mods/unmanaged.jar", "my local addon"));
        QVERIFY(writeFixture(destination, "minecraft/saves/World/level.dat", "world data"));
        const QByteArray instanceSettings = readFixture(destination, "instance.cfg");
        QVERIFY(writeFixture(source.path(), "minecraft/mods/base.jar", "base version two"));
        QVERIFY(writeFixture(source.path(), "minecraft/mods/added-two.jar", "version two addon"));
        const auto v2 = PackStore::build(source.path(), { "minecraft/config/main.properties", "minecraft/mods/base.jar", "minecraft/mods/added-two.jar" }, packOptions(2), output2.path());
        QVERIFY(v2.has_value());
        const auto firstSnapshot = PackStore::update(destination, v2->manifest, v2->archivePath, fixtureCode());
        QVERIFY(firstSnapshot.has_value());
        QVERIFY(writeFixture(source.path(), "minecraft/mods/base.jar", "base version three"));
        QVERIFY(writeFixture(source.path(), "minecraft/mods/added-three.jar", "version three addon"));
        const auto v3 = PackStore::build(source.path(), { "minecraft/mods/base.jar", "minecraft/mods/added-three.jar" }, packOptions(3), output3.path());
        QVERIFY(v3.has_value());
        QVERIFY(PackStore::update(destination, v3->manifest, v3->archivePath, fixtureCode()));
        const auto rollback = PackStore::rollback(destination, *firstSnapshot);
        QVERIFY2(rollback.has_value(), qPrintable(rollback ? QString() : rollback.error()));
        QCOMPARE(PackStore::state(destination)->manifest.revision, 1);
        QCOMPARE(readFixture(destination, "minecraft/config/main.properties"), QByteArray("local edit to version one\n"));
        QCOMPARE(readFixture(destination, "minecraft/mods/base.jar"), QByteArray("base version one"));
        QVERIFY(!QFileInfo::exists(QDir(destination).filePath("minecraft/mods/added-two.jar")));
        QVERIFY(!QFileInfo::exists(QDir(destination).filePath("minecraft/mods/added-three.jar")));
        QCOMPARE(readFixture(destination, "minecraft/mods/unmanaged.jar"), QByteArray("my local addon"));
        QCOMPARE(readFixture(destination, "minecraft/saves/World/level.dat"), QByteArray("world data"));
        QCOMPARE(readFixture(destination, "instance.cfg"), instanceSettings);
        QVERIFY(PackStore::rollback(destination));
        QCOMPARE(PackStore::state(destination)->manifest.revision, 3);
        QCOMPARE(readFixture(destination, "minecraft/mods/base.jar"), QByteArray("base version three"));
        QCOMPARE(readFixture(destination, "minecraft/mods/added-three.jar"), QByteArray("version three addon"));
        QVERIFY(!QFileInfo::exists(QDir(destination).filePath("minecraft/config/main.properties")));
        QCOMPARE(readFixture(destination, "minecraft/mods/unmanaged.jar"), QByteArray("my local addon"));
    }

    void rollbackRefusesUnmanagedFileCollision()
    {
        QTemporaryDir source, output1, output2, parent;
        QVERIFY(makePackSource(source.path()));
        const auto v1 = PackStore::build(source.path(), { "minecraft/config/main.properties" }, packOptions(), output1.path());
        QVERIFY(v1.has_value());
        const QString destination = parent.filePath("Installed");
        QVERIFY(PackStore::install(destination, "Test", v1->manifest, v1->archivePath, fixtureCode()));
        const auto v2 = PackStore::build(source.path(), {}, packOptions(2), output2.path());
        QVERIFY2(v2.has_value(), qPrintable(v2 ? QString() : v2.error()));
        const auto snapshot = PackStore::update(destination, v2->manifest, v2->archivePath, fixtureCode());
        QVERIFY(snapshot.has_value());
        QVERIFY(writeFixture(destination, "minecraft/config/main.properties", "new unmanaged config\n"));
        QVERIFY(!PackStore::rollback(destination, *snapshot));
        QCOMPARE(readFixture(destination, "minecraft/config/main.properties"), QByteArray("new unmanaged config\n"));
        QCOMPARE(PackStore::state(destination)->manifest.revision, 2);
    }

    void invalidJournalLeavesInstalledFilesUntouched_data()
    {
        QTest::addColumn<QByteArray>("journal");
        QTest::newRow("not json") << QByteArray("not-json");
        QTest::newRow("traversal snapshot") << QByteArray("{\"snapshotId\":\"../../outside\"}");
        QTest::newRow("missing snapshot") << QByteArray("{\"snapshotId\":\"not-a-real-snapshot\"}");
    }

    void invalidJournalLeavesInstalledFilesUntouched()
    {
        QFETCH(QByteArray, journal);
        QTemporaryDir source, output, parent;
        QVERIFY(makePackSource(source.path()));
        const auto pack = PackStore::build(source.path(), { "minecraft/config/main.properties" }, packOptions(), output.path());
        QVERIFY(pack.has_value());
        const QString destination = parent.filePath("Installed");
        QVERIFY(PackStore::install(destination, "Test", pack->manifest, pack->archivePath, fixtureCode()));
        const auto stateBefore = readFixture(destination, ".faustpack/state.json");
        QVERIFY(writeFixture(destination, ".faustpack/pending.json", journal));
        QVERIFY(!PackStore::recover(destination));
        QCOMPARE(readFixture(destination, "minecraft/config/main.properties"), QByteArray("value=original\n"));
        QCOMPARE(readFixture(destination, ".faustpack/state.json"), stateBefore);
        QCOMPARE(readFixture(destination, ".faustpack/pending.json"), journal);
    }

    void invalidIdentityAndInjectedInstanceNameCannotInstall()
    {
        QTemporaryDir source, output, parent;
        QVERIFY(makePackSource(source.path()));
        const auto pack = PackStore::build(source.path(), { "minecraft/config/main.properties" }, packOptions(), output.path());
        QVERIFY(pack.has_value());
        const QString destination = parent.filePath("Rejected");
        QVERIFY(!PackStore::install(destination, "Test", pack->manifest, pack->archivePath, InviteCode{ 999, "ABCD7892" }.encode()));
        QVERIFY(!PackStore::install(destination, "Test\nWrapperCommand=unwanted", pack->manifest, pack->archivePath, fixtureCode()));
        QVERIFY(!QDir(destination).exists());
    }
};

QTEST_GUILESS_MAIN(SharedPackArchiveTest)
#include "SharedPackArchive_test.moc"
