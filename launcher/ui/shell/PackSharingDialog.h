// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QDialog>
#include <QList>
#include <QStringList>
#include <QVariantMap>

#include "ui/themes/DesignTokens.h"

class MinecraftInstance;
class PackSharingController;
class SmoothPageHost;
class QButtonGroup;
class QCheckBox;
class QCloseEvent;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;

class PackSharingDialog : public QDialog {
    Q_OBJECT
   public:
    explicit PackSharingDialog(MinecraftInstance* selectedInstance = nullptr, QWidget* parent = nullptr);
    ~PackSharingDialog() override;
    void setInvitationCode(const QString& code);
    void applyDesignTokens(const DesignTokens& tokens);

   public slots:
    void reject() override;

   protected:
    void closeEvent(QCloseEvent* event) override;
    void changeEvent(QEvent* event) override;

   private:
    QWidget* createInstallPage();
    QWidget* createPublishPage();
    QWidget* createManagePage();
    void refreshLocalInfo();
    void updateControls();
    void updateSelectionSummary();
    void showPreview(const QVariantMap& preview);
    void setBusy(bool busy);
    void showStatus(const QString& message, bool error = false);
    void setFileChecks(bool checked);
    QStringList selectedFiles() const;
    void confirmRollback();

    PackSharingController* m_controller = nullptr;
    DesignTokens m_tokens;
    QVariantMap m_localInfo;
    bool m_busy = false;
    bool m_canInstall = false;
    bool m_canUpdate = false;
    bool m_styling = false;
    bool m_closeWhenIdle = false;
    bool m_detailsPrefilled = false;
    QString m_lastCode;
    SmoothPageHost* m_pages = nullptr;
    QButtonGroup* m_navigation = nullptr;
    QList<QWidget*> m_inputs;
    QList<QWidget*> m_publishInputs;

    QLineEdit* m_code = nullptr;
    QPushButton* m_inspect = nullptr;
    QLineEdit* m_instanceName = nullptr;
    QPushButton* m_install = nullptr;
    QLabel* m_previewTitle = nullptr;
    QLabel* m_previewCover = nullptr;
    QLabel* m_previewDescription = nullptr;
    QLabel* m_previewMeta = nullptr;
    QLabel* m_previewComponents = nullptr;
    QListWidget* m_installChanges = nullptr;

    QLabel* m_sourceInstance = nullptr;
    QLabel* m_sourceHint = nullptr;
    QLineEdit* m_publishTitle = nullptr;
    QPlainTextEdit* m_description = nullptr;
    QLineEdit* m_serverAddress = nullptr;
    QLineEdit* m_coverFile = nullptr;
    QPushButton* m_chooseCover = nullptr;
    QPushButton* m_clearCover = nullptr;
    QLineEdit* m_repository = nullptr;
    QLineEdit* m_token = nullptr;
    QPushButton* m_showToken = nullptr;
    QCheckBox* m_remember = nullptr;
    QLabel* m_connectionHint = nullptr;
    QListWidget* m_files = nullptr;
    QLabel* m_fileSummary = nullptr;
    QPushButton* m_selectAll = nullptr;
    QPushButton* m_selectNone = nullptr;
    QPushButton* m_publish = nullptr;

    QLabel* m_managedName = nullptr;
    QLabel* m_managedState = nullptr;
    QLabel* m_managedCode = nullptr;
    QPushButton* m_copyManagedCode = nullptr;
    QListWidget* m_updateChanges = nullptr;
    QPushButton* m_checkUpdates = nullptr;
    QPushButton* m_update = nullptr;
    QPushButton* m_rollback = nullptr;

    QLabel* m_status = nullptr;
    QProgressBar* m_progress = nullptr;
    QWidget* m_resultRow = nullptr;
    QLineEdit* m_resultCode = nullptr;
    QPushButton* m_copyResult = nullptr;
    QPushButton* m_cancel = nullptr;
};
