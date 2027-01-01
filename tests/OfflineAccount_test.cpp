// SPDX-License-Identifier: GPL-3.0-only
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTest>

#include "minecraft/auth/AccountList.h"
#include "minecraft/auth/MinecraftAccount.h"

class OfflineAccountTest : public QObject {
    Q_OBJECT
   private slots:
    void firstAccountNeedsNoMicrosoftAccount()
    {
        AccountList accounts;
        QVERIFY(!accounts.anyAccountIsValid());
        const auto account = MinecraftAccount::createOffline("LocalPlayer");
        auto task = account->login();
        task->start();
        QVERIFY(task->wasSuccessful());
        accounts.addAccount(account);
        accounts.setDefaultAccount(account);
        QCOMPARE(accounts.count(), 1);
        QVERIFY(accounts.anyAccountIsValid());
        QVERIFY(!account->ownsMinecraft());
        QCOMPARE(accounts.defaultAccount(), account);
    }

    void sessionUsesOfflineCredentials()
    {
        const auto account = MinecraftAccount::createOffline("LocalPlayer");
        auto session = std::make_shared<AuthSession>();
        session->launchMode = LaunchMode::Normal;
        account->fillSession(session);
        QCOMPARE(session->player_name, QString("LocalPlayer"));
        QCOMPARE(session->access_token, QString("0"));
        QCOMPARE(session->session, QString("-"));
        QCOMPARE(session->user_type, QString("offline"));
        QCOMPARE(session->uuid, MinecraftAccount::uuidFromUsername("LocalPlayer").toString(QUuid::Id128));
        QCOMPARE(session->launchMode, LaunchMode::Normal);
        session->launchMode = LaunchMode::Offline;
        account->fillSession(session);
        QCOMPARE(session->launchMode, LaunchMode::Offline);
    }

    void defaultAccountSurvivesRestart()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.filePath("accounts.json");
        const auto account = MinecraftAccount::createOffline("LocalPlayer");
        {
            AccountList accounts;
            accounts.setListFilePath(path);
            accounts.addAccount(account);
            accounts.setDefaultAccount(account);
            QVERIFY(accounts.saveList());
        }
        AccountList reloaded;
        reloaded.setListFilePath(path);
        QVERIFY(reloaded.loadList());
        QCOMPARE(reloaded.count(), 1);
        QVERIFY(reloaded.anyAccountIsValid());
        QVERIFY(reloaded.defaultAccount());
        QCOMPARE(reloaded.defaultAccount()->profileName(), QString("LocalPlayer"));
        QCOMPARE(reloaded.defaultAccount()->profileId(), account->profileId());
        QVERIFY(!reloaded.defaultAccount()->ownsMinecraft());
    }

    void emptyAndUnownedMicrosoftAccountsStayInvalid()
    {
        AccountList accounts;
        accounts.addAccount(MinecraftAccount::createBlankMSA());
        QVERIFY(!accounts.anyAccountIsValid());
        const auto offline = MinecraftAccount::createOffline("LocalPlayer");
        accounts.addAccount(offline);
        QVERIFY(accounts.anyAccountIsValid());
        accounts.removeAccount(accounts.index(1));
        QVERIFY(!accounts.anyAccountIsValid());
    }
};

QTEST_GUILESS_MAIN(OfflineAccountTest)
#include "OfflineAccount_test.moc"
