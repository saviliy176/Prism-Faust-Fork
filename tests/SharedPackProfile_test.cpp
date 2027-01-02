// SPDX-License-Identifier: GPL-3.0-only
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include "LaunchController.h"
#include "minecraft/MinecraftInstance.h"
#include "minecraft/PackProfile.h"
#include "settings/INISettingsObject.h"

namespace {
class TestInstance final : public MinecraftInstance {
   public:
    TestInstance(SettingsObject* global, std::unique_ptr<SettingsObject> settings, const QString& root)
        : MinecraftInstance(global, std::move(settings), root)
    {
        m_settings->registerSetting("UseLatestMinecraftVersion", false);
    }
    void loadSpecificSettings() override {}
};

struct Fixture {
    QTemporaryDir directory;
    INISettingsObject global{directory.filePath("global.cfg")};
    std::unique_ptr<TestInstance> instance;

    Fixture()
    {
        const QStringList inheritedSettings{
            "ShowGameTime", "RecordGameTime", "PreLoadCommand", "PreLaunchCommand", "WrapperCommand", "PostExitCommand",
            "ShowConsole", "AutoCloseConsole", "ShowConsoleOnError", "LogPrePostOutput", "ConsoleMaxLines", "ConsoleOverflowStop"};
        for (const auto& id : inheritedSettings) global.registerSetting(id, false);
        instance = std::make_unique<TestInstance>(&global,
            std::make_unique<INISettingsObject>(directory.filePath("instance.cfg")), directory.path());
    }

    QString profilePath() const { return directory.filePath("mmc-pack.json"); }
    QByteArray readProfile() const
    {
        QFile file(profilePath());
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }
    bool writeProfile(const QByteArray& bytes)
    {
        QFile file(profilePath());
        return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(bytes) == bytes.size();
    }
    static QByteArray emptyProfile()
    {
        return QJsonDocument(QJsonObject{{"formatVersion", 1}, {"components", QJsonArray{}}}).toJson();
    }
    PackProfile* profile() const { return instance->getPackProfile(); }
};
}

class SharedPackProfileTest : public QObject {
    Q_OBJECT
   private slots:
    void reservationIsExclusiveAndDoesNotChangeRunningState()
    {
        Fixture fixture;
        QVERIFY(fixture.directory.isValid());
        auto& instance = *fixture.instance;
        QObject first;
        QObject second;
        QSignalSpy changed(&instance, &BaseInstance::propertiesChanged);
        QVERIFY(instance.canLaunch());
        QVERIFY(!instance.reserveForOperation(nullptr));
        QVERIFY(instance.reserveForOperation(&first));
        QVERIFY(instance.isOperationReserved());
        QVERIFY(!instance.canLaunch());
        QVERIFY(!instance.isRunning());
        QVERIFY(!instance.reserveForOperation(&first));
        QVERIFY(!instance.reserveForOperation(&second));
        instance.releaseOperation(&second);
        QVERIFY(instance.isOperationReserved());
        instance.releaseOperation(&first);
        QVERIFY(!instance.isOperationReserved());
        QVERIFY(instance.canLaunch());
        QCOMPARE(changed.count(), 2);

        instance.setRunning(true);
        QVERIFY(!instance.reserveForOperation(&first));
        instance.setRunning(false);
        instance.setLaunchController(std::make_unique<LaunchController>());
        QVERIFY(!instance.reserveForOperation(&first));
        instance.setLaunchController(nullptr);
        QVERIFY(instance.reserveForOperation(&first));
        instance.releaseOperation(&first);
    }

    void ownerDestructionReleasesReservation()
    {
        Fixture fixture;
        auto owner = std::make_unique<QObject>();
        QVERIFY(fixture.instance->reserveForOperation(owner.get()));
        owner.reset();
        QVERIFY(!fixture.instance->isOperationReserved());
        QVERIFY(fixture.instance->canLaunch());
    }

    void flushThenReloadReadsExternalComponentsWithoutStaleSave()
    {
        Fixture fixture;
        QVERIFY(fixture.writeProfile(Fixture::emptyProfile()));
        auto* profile = fixture.profile();
        profile->buildingFromScratch();
        QVERIFY(profile->setComponentVersion("example.local", "old-version"));
        QVERIFY(profile->quiesceForExternalChange().has_value());
        QVERIFY(fixture.readProfile().contains("old-version"));
        QVERIFY(!profile->quiesceForExternalChange().has_value());
        const auto replacement = Fixture::emptyProfile();
        QVERIFY(fixture.writeProfile(replacement));
        profile->saveNow();
        QVERIFY(!profile->reload(Net::Mode::Offline).has_value());
        profile->resolve(Net::Mode::Offline);
        QCOMPARE(fixture.readProfile(), replacement);
        QVERIFY(profile->reloadFromDisk(Net::Mode::Offline).has_value());
        QCOMPARE(profile->rowCount(), 0);
        profile->saveNow();
        QCOMPARE(fixture.readProfile(), replacement);
        QVERIFY(profile->quiesceForExternalChange().has_value());
        QVERIFY(profile->reloadFromDisk(Net::Mode::Offline).has_value());
    }

    void recoveryDiscardsPendingSaveBeforeReadingAuthoritativeDisk()
    {
        Fixture fixture;
        const auto authoritative = Fixture::emptyProfile();
        QVERIFY(fixture.writeProfile(authoritative));
        auto* profile = fixture.profile();
        profile->buildingFromScratch();
        QVERIFY(profile->setComponentVersion("example.stale", "must-not-save"));
        QVERIFY(profile->quiesceForExternalChange(PackProfile::ExternalChangeMode::DiscardPending).has_value());
        QCOMPARE(fixture.readProfile(), authoritative);
        profile->saveNow();
        QCOMPARE(fixture.readProfile(), authoritative);
        QVERIFY(profile->reloadFromDisk(Net::Mode::Offline).has_value());
        QCOMPARE(profile->rowCount(), 0);
        profile->saveNow();
        QCOMPARE(fixture.readProfile(), authoritative);
    }

    void failedFlushDoesNotAuthorizeExternalMutation()
    {
        Fixture fixture;
        QVERIFY(QDir().mkpath(fixture.profilePath()));
        auto* profile = fixture.profile();
        profile->buildingFromScratch();
        QVERIFY(profile->setComponentVersion("example.unsaved", "keep-in-memory"));
        QVERIFY(!profile->quiesceForExternalChange().has_value());
        QCOMPARE(profile->rowCount(), 1);
        QVERIFY(QFileInfo(fixture.profilePath()).isDir());
    }
};

QTEST_GUILESS_MAIN(SharedPackProfileTest)
#include "SharedPackProfile_test.moc"
