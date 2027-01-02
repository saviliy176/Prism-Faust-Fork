// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QObject>
#include <QStringList>
#include <QVariantMap>
#include <memory>

class MinecraftInstance;

class PackSharingController : public QObject {
    Q_OBJECT
   public:
    explicit PackSharingController(MinecraftInstance* instance, QObject* parent = nullptr);
    ~PackSharingController() override;
    QVariantMap localInfo() const;
    QStringList candidateFiles() const;
    bool savedCredentialAvailable() const;

   public slots:
    void inspectCode(const QString& code);
    void publishPack(const QString& repository, const QString& token, bool rememberToken,
                     const QString& title, const QString& description, const QStringList& selectedFiles,
                     const QString& serverAddress = QString(), const QString& coverFile = QString());
    void installPack(const QString& instanceName);
    void checkUpdates();
    void applyUpdate();
    void rollback();
    void cancel();

   signals:
    void busyChanged(bool busy);
    void statusChanged(const QString& message);
    void progressChanged(int percent);
    void errorOccurred(const QString& message);
    void previewReady(const QVariantMap& preview);
    void completed(const QString& message, const QString& invitationCode);

   private:
    struct State;
    std::unique_ptr<State> d;
};
