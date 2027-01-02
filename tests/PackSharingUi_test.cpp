// SPDX-License-Identifier: GPL-3.0-only
#include <QAbstractAnimation>
#include <QApplication>
#include <QBuffer>
#include <QCheckBox>
#include <QDir>
#include <QFontDatabase>
#include <QFontInfo>
#include <QFontMetrics>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QProgressBar>
#include <QPushButton>
#include <QSignalSpy>
#include <QTest>

#include "sharing/GitHubPackService.h"
#include "sharing/PackSharingController.h"
#include "ui/motion/SmoothPageHost.h"
#include "ui/shell/PackSharingDialog.h"
#include "ui/themes/DesignTokens.h"

namespace {
QVariantMap previewData()
{
    return {{"title", QStringLiteral("Faust Survival")}, {"description", QStringLiteral("A small shared pack for friends.")},
        {"code", QStringLiteral("FAUST-1-ABCDEFGH")}, {"revision", 3}, {"minecraftVersion", QStringLiteral("1.20.1")},
        {"componentSummary", QStringLiteral("Minecraft 1.20.1 · Fabric")}, {"fileCount", 3}, {"totalBytes", qint64(2 * 1024 * 1024)},
        {"changes", QStringList{QStringLiteral("Added: minecraft/mods/example.jar"), QStringLiteral("Updated: minecraft/config/example.json")}},
        {"canInstall", true}, {"canUpdate", false}};
}

QByteArray smallCover()
{
    QImage image(64, 32, QImage::Format_ARGB32_Premultiplied);
    image.fill(QColor(QStringLiteral("#10B981")));
    QByteArray bytes;
    QBuffer buffer(&bytes);
    if (!buffer.open(QIODevice::WriteOnly) || !image.save(&buffer, "PNG")) {
        return {};
    }
    return bytes;
}
}

class PackSharingUiTest : public QObject {
    Q_OBJECT
   private:
    DesignTokens m_tokens;
    QString m_uiFontFamily;
    QString m_monoFontFamily;

   private slots:
    void initTestCase()
    {
#ifdef Q_OS_WIN
        // Qt's offscreen platform may have no system font enumeration. Register
        // real font files so snapshots exercise glyph rendering instead of tofu.
        const QDir fonts(QDir(qEnvironmentVariable("SystemRoot", QStringLiteral("C:/Windows"))).filePath(QStringLiteral("Fonts")));
        const int uiFontId = QFontDatabase::addApplicationFont(fonts.filePath(QStringLiteral("segoeui.ttf")));
        QVERIFY2(uiFontId >= 0, "Could not load Windows Segoe UI for offscreen UI rendering");
        const auto uiFamilies = QFontDatabase::applicationFontFamilies(uiFontId);
        QVERIFY2(!uiFamilies.isEmpty(), "Segoe UI registration returned no font family");
        m_uiFontFamily = uiFamilies.first();
        const int boldFontId = QFontDatabase::addApplicationFont(fonts.filePath(QStringLiteral("segoeuib.ttf")));
        QVERIFY2(boldFontId >= 0, "Could not load Windows Segoe UI Bold for offscreen UI rendering");

        const int monoFontId = QFontDatabase::addApplicationFont(fonts.filePath(QStringLiteral("consola.ttf")));
        QVERIFY2(monoFontId >= 0, "Could not load Windows Consolas for offscreen invitation rendering");
        const auto monoFamilies = QFontDatabase::applicationFontFamilies(monoFontId);
        QVERIFY2(!monoFamilies.isEmpty(), "Consolas registration returned no font family");
        m_monoFontFamily = monoFamilies.first();
#else
        m_uiFontFamily = QFontDatabase::systemFont(QFontDatabase::GeneralFont).family();
        m_monoFontFamily = QFontDatabase::systemFont(QFontDatabase::FixedFont).family();
#endif
        QFont uiFont(m_uiFontFamily);
        uiFont.setPixelSize(12);
        QApplication::setFont(uiFont);
        QCOMPARE(QFontInfo(QApplication::font()).family(), m_uiFontFamily);
        const QFontMetrics uiMetrics(QApplication::font());
        const QString uiCharacters = QStringLiteral("Pack invitations 0123456789 Сборки Обновления · — … →");
        for (QChar character : uiCharacters) {
            const QByteArray message = QStringLiteral("UI font %1 is missing U+%2")
                .arg(m_uiFontFamily, QString::number(character.unicode(), 16)).toUtf8();
            QVERIFY2(uiMetrics.inFont(character), message.constData());
        }
        const QFontMetrics monoMetrics(QFont(m_monoFontFamily, 10));
        for (QChar character : QStringLiteral("FAUST-1234567890-ABCDEFGH owner/repository")) {
            QVERIFY2(monoMetrics.inFont(character), "Invitation font is missing a required ASCII glyph");
        }
    }

    void init()
    {
        m_tokens = DesignTokens();
        m_tokens.bgDeep = QColor(QStringLiteral("#091815"));
        m_tokens.surfaceSolid = QColor(QStringLiteral("#102A23"));
        m_tokens.raisedBg = QColor(QStringLiteral("#0B211B"));
        m_tokens.textPrimary = QColor(QStringLiteral("#EAFBF3"));
        m_tokens.textSecondary = QColor(QStringLiteral("#AACBBE"));
        m_tokens.textMuted = QColor(QStringLiteral("#819F91"));
        m_tokens.accent = QColor(QStringLiteral("#10B981"));
        m_tokens.accent2 = QColor(QStringLiteral("#06B6D4"));
        m_tokens.accentText = QColor(QStringLiteral("#04251C"));
        m_tokens.surfaceGlass = QColor(QStringLiteral("#112D25"));
        m_tokens.surfaceHover = QColor(QStringLiteral("#1C4033"));
        m_tokens.borderSubtle = QColor(QStringLiteral("#294D3E"));
        m_tokens.borderGlow = QColor(QStringLiteral("#38D5A4"));
        m_tokens.danger = QColor(QStringLiteral("#FF8D9D"));
        m_tokens.fontFamily = m_uiFontFamily;
        m_tokens.monoFontFamily = m_monoFontFamily;
        m_tokens.reducedMotion = true;
        DesignTokens::setCurrent(m_tokens);
    }

    void allTabsAccessibleAndRender()
    {
        PackSharingDialog dialog;
        dialog.resize(1000, 790);
        dialog.show();
        auto* pages = dialog.findChild<SmoothPageHost*>(QStringLiteral("PackSharingPages"));
        auto* controller = dialog.findChild<PackSharingController*>(QStringLiteral("PackSharingController"));
        QVERIFY(pages && controller);
        QCOMPARE(pages->count(), 3);
        controller->previewReady(previewData());
        const QString directory = qEnvironmentVariable("FAUST_PACK_UI_SNAPSHOTS");
        if (!directory.isEmpty()) {
            QVERIFY(QDir().mkpath(directory));
        }
        const char* names[] = {"PackInstallTab", "PackPublishTab", "PackManageTab"};
        const char* filenames[] = {"install", "publish", "manage"};
        for (int i = 0; i < 3; ++i) {
            auto* tab = dialog.findChild<QPushButton*>(QString::fromLatin1(names[i]));
            QVERIFY(tab);
            QVERIFY(tab->isEnabled() && tab->isVisible() && tab->isCheckable());
            QVERIFY(tab->focusPolicy() != Qt::NoFocus);
            tab->click();
            QTRY_COMPARE(pages->currentIndex(), i);
            QVERIFY(tab->isChecked());
            QTest::qWait(40);
            const QPixmap snapshot = dialog.grab();
            QVERIFY(!snapshot.isNull());
            if (!directory.isEmpty()) {
                QVERIFY(snapshot.save(QDir(directory).filePath(QString::fromLatin1(filenames[i]) + QStringLiteral(".png"))));
            }
        }
    }

    void noSelectedInstanceCannotPublish()
    {
        PackSharingDialog dialog;
        auto* publish = dialog.findChild<QPushButton*>(QStringLiteral("PackPublishButton"));
        auto* title = dialog.findChild<QLineEdit*>(QStringLiteral("PackPublishTitle"));
        auto* source = dialog.findChild<QLabel*>(QStringLiteral("PackPublishSourceName"));
        auto* rollback = dialog.findChild<QPushButton*>(QStringLiteral("PackRollbackButton"));
        QVERIFY(publish && title && source && rollback);
        QVERIFY(!publish->isEnabled());
        QVERIFY(!title->isEnabled());
        QVERIFY(!rollback->isEnabled());
        QVERIFY(!source->text().isEmpty());
    }

    void invalidCodeShowsErrorWithoutStartingNetwork()
    {
        PackSharingDialog dialog;
        dialog.show();
        auto* controller = dialog.findChild<PackSharingController*>();
        auto* service = dialog.findChild<SharedPacks::GitHubPackService*>();
        auto* network = dialog.findChild<QNetworkAccessManager*>();
        auto* code = dialog.findChild<QLineEdit*>(QStringLiteral("PackInvitationCode"));
        auto* inspect = dialog.findChild<QPushButton*>(QStringLiteral("PackInspectButton"));
        auto* install = dialog.findChild<QPushButton*>(QStringLiteral("PackInstallButton"));
        auto* status = dialog.findChild<QLabel*>(QStringLiteral("PackOperationStatus"));
        QVERIFY(controller && service && network && code && inspect && install && status);
        QSignalSpy errors(controller, &PackSharingController::errorOccurred);
        QSignalSpy serviceBusy(service, &SharedPacks::GitHubPackService::busyChanged);
        QSignalSpy networkFinished(network, &QNetworkAccessManager::finished);
        code->setText(QStringLiteral("definitely-not-an-invitation"));
        QVERIFY(inspect->isEnabled());
        inspect->click();
        QTRY_COMPARE(errors.count(), 1);
        QCOMPARE(status->text(), errors.at(0).at(0).toString());
        QVERIFY(!status->text().isEmpty());
        QCOMPARE(serviceBusy.count(), 0);
        QVERIFY(!service->busy());
        QTest::qWait(100);
        QCOMPARE(networkFinished.count(), 0);
        QVERIFY(!install->isEnabled());
    }

    void tokenStartsMaskedAndIsNotCopiedIntoTooltips()
    {
        PackSharingDialog dialog;
        auto* token = dialog.findChild<QLineEdit*>(QStringLiteral("PackGitHubToken"));
        auto* remember = dialog.findChild<QCheckBox*>(QStringLiteral("PackRememberGitHubToken"));
        QVERIFY(token && remember);
        QCOMPARE(token->echoMode(), QLineEdit::Password);
        QVERIFY(!remember->isChecked());
        const QString secret = QStringLiteral("test-only-token-not-a-credential");
        token->setText(secret);
        QVERIFY(token->displayText() != secret);
        for (auto* widget : dialog.findChildren<QWidget*>()) {
            QVERIFY(!widget->toolTip().contains(secret));
            QVERIFY(!widget->accessibleName().contains(secret));
            if (auto* text = qobject_cast<QLabel*>(widget)) {
                QVERIFY(!text->text().contains(secret));
            }
        }
    }

    void previewDisplaysRemoteTextLiterallyAndEnablesInstall()
    {
        PackSharingDialog dialog;
        dialog.show();
        dialog.setInvitationCode(QStringLiteral("FAUST-1-ABCDEFGH"));
        auto* controller = dialog.findChild<PackSharingController*>();
        auto* title = dialog.findChild<QLabel*>(QStringLiteral("PackPreviewTitle"));
        auto* description = dialog.findChild<QLabel*>(QStringLiteral("PackPreviewDescription"));
        auto* metadata = dialog.findChild<QLabel*>(QStringLiteral("PackPreviewMetadata"));
        auto* changes = dialog.findChild<QListWidget*>(QStringLiteral("PackInstallChanges"));
        auto* cover = dialog.findChild<QLabel*>(QStringLiteral("PackPreviewCover"));
        auto* name = dialog.findChild<QLineEdit*>(QStringLiteral("PackInstallInstanceName"));
        auto* install = dialog.findChild<QPushButton*>(QStringLiteral("PackInstallButton"));
        QVERIFY(controller && title && description && metadata && changes && cover && name && install);
        QVariantMap data = previewData();
        const QString hostileTitle = QStringLiteral("<b>Literal pack title</b>");
        const QString hostileDescription = QStringLiteral("<img src=\"file:///not-loaded\"> is plain description text");
        const QByteArray image = smallCover();
        QVERIFY(!image.isEmpty());
        data[QStringLiteral("title")] = hostileTitle;
        data[QStringLiteral("description")] = hostileDescription;
        data[QStringLiteral("coverBytes")] = image;
        controller->previewReady(data);
        QCOMPARE(title->text(), hostileTitle);
        QCOMPARE(title->textFormat(), Qt::PlainText);
        QCOMPARE(description->text(), hostileDescription);
        QCOMPARE(description->textFormat(), Qt::PlainText);
        QVERIFY(!description->toolTip().contains(QStringLiteral("<img")));
        QVERIFY(description->toolTip().contains(QStringLiteral("&lt;img")));
        QVERIFY(metadata->text().contains(QStringLiteral("1.20.1")));
        QVERIFY(metadata->text().contains(QStringLiteral("revision 3")));
        QVERIFY(metadata->text().contains(QStringLiteral("3 files")));
        QVERIFY(metadata->text().contains(QStringLiteral("2.0 MiB")));
        QCOMPARE(changes->count(), 2);
        QVERIFY(!cover->isHidden());
        QVERIFY(!cover->pixmap().isNull());
        QCOMPARE(name->text(), hostileTitle);
        QVERIFY(install->isEnabled());
        auto reset = QVariantMap{{QStringLiteral("canInstall"), false}, {QStringLiteral("canUpdate"), false}};
        controller->previewReady(reset);
        QVERIFY(!install->isEnabled());
        QVERIFY(cover->isHidden());
    }

    void busyStateDisablesAndRestoresControls()
    {
        PackSharingDialog dialog;
        dialog.show();
        auto* controller = dialog.findChild<PackSharingController*>();
        auto* code = dialog.findChild<QLineEdit*>(QStringLiteral("PackInvitationCode"));
        auto* name = dialog.findChild<QLineEdit*>(QStringLiteral("PackInstallInstanceName"));
        auto* inspect = dialog.findChild<QPushButton*>(QStringLiteral("PackInspectButton"));
        auto* cancel = dialog.findChild<QPushButton*>(QStringLiteral("PackCancelOperationButton"));
        auto* progress = dialog.findChild<QProgressBar*>(QStringLiteral("PackOperationProgress"));
        QVERIFY(controller && code && name && inspect && cancel && progress);
        code->setText(QStringLiteral("FAUST-1-ABCDEFGH"));
        QVERIFY(code->isEnabled() && name->isEnabled() && inspect->isEnabled());
        controller->busyChanged(true);
        QVERIFY(!code->isEnabled() && !name->isEnabled() && !inspect->isEnabled());
        QVERIFY(cancel->isVisible() && progress->isVisible());
        controller->progressChanged(37);
        QCOMPARE(progress->minimum(), 0);
        QCOMPARE(progress->maximum(), 100);
        QCOMPARE(progress->value(), 37);
        controller->busyChanged(false);
        QVERIFY(code->isEnabled() && name->isEnabled() && inspect->isEnabled());
        QVERIFY(cancel->isHidden() && progress->isHidden());
    }

    void completionRevealsInvitationAndClearsToken()
    {
        PackSharingDialog dialog;
        dialog.show();
        auto* controller = dialog.findChild<PackSharingController*>();
        auto* token = dialog.findChild<QLineEdit*>(QStringLiteral("PackGitHubToken"));
        auto* result = dialog.findChild<QLineEdit*>(QStringLiteral("PackResultCode"));
        auto* copy = dialog.findChild<QPushButton*>(QStringLiteral("PackCopyResultButton"));
        QVERIFY(controller && token && result && copy);
        token->setText(QStringLiteral("test-only-token-not-a-credential"));
        controller->completed(QStringLiteral("Published"), QStringLiteral("FAUST-1-ABCDEFGH"));
        QVERIFY(token->text().isEmpty());
        QCOMPARE(token->echoMode(), QLineEdit::Password);
        QCOMPARE(result->text(), QStringLiteral("FAUST-1-ABCDEFGH"));
        QVERIFY(result->isVisible() && result->isReadOnly() && copy->isEnabled());
    }

    void closeAndEscapeWaitForBusyToFinish_data()
    {
        QTest::addColumn<bool>("escape");
        QTest::newRow("close-button") << false;
        QTest::newRow("escape") << true;
    }

    void closeAndEscapeWaitForBusyToFinish()
    {
        QFETCH(bool, escape);
        PackSharingDialog dialog;
        dialog.show();
        auto* controller = dialog.findChild<PackSharingController*>();
        auto* close = dialog.findChild<QPushButton*>(QStringLiteral("PackCloseButton"));
        QVERIFY(controller && close);
        QSignalSpy finished(&dialog, &QDialog::finished);
        controller->busyChanged(true);
        if (escape) {
            QTest::keyClick(&dialog, Qt::Key_Escape);
        } else {
            close->click();
        }
        QTest::qWait(40);
        QVERIFY(dialog.isVisible());
        QCOMPARE(finished.count(), 0);
        controller->busyChanged(false);
        QTRY_VERIFY(!dialog.isVisible());
        QCOMPARE(finished.count(), 1);
        QCOMPARE(finished.at(0).at(0).toInt(), int(QDialog::Rejected));
    }

    void navigationAnimationSettles()
    {
        m_tokens.reducedMotion = false;
        DesignTokens::setCurrent(m_tokens);
        PackSharingDialog dialog;
        dialog.show();
        QTest::qWait(30);
        auto* publish = dialog.findChild<QPushButton*>(QStringLiteral("PackPublishTab"));
        auto* pages = dialog.findChild<SmoothPageHost*>(QStringLiteral("PackSharingPages"));
        QVERIFY(publish && pages);
        publish->click();
        QTRY_COMPARE(pages->currentIndex(), 1);
        QTest::qWait(50);
        for (auto* animation : dialog.findChildren<QAbstractAnimation*>()) {
            QVERIFY(animation->state() != QAbstractAnimation::Running);
        }
    }
};

QTEST_MAIN(PackSharingUiTest)
#include "PackSharingUi_test.moc"
