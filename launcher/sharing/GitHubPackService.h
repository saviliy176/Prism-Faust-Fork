// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QJsonObject>
#include <QJsonValue>
#include <QMetaType>
#include <QNetworkAccessManager>
#include <QPointer>
#include <QUrl>
#include <functional>
#include <memory>

class QNetworkReply;
class QSaveFile;
class QCryptographicHash;
class QProcess;

namespace SharedPacks {
struct RemotePack {
    QJsonObject manifest;
    QString repository;
    quint64 repositoryId = 0;
    qint64 releaseId = 0;
    qint64 archiveAssetId = 0;
    QUrl archiveUrl;
    QString archiveSha256;
    qint64 archiveBytes = 0;
    QString code;
};

class GitHubPackService : public QObject {
    Q_OBJECT
   public:
    explicit GitHubPackService(QObject* parent = nullptr);
    ~GitHubPackService() override;
    void setToken(const QString& token);
    bool rememberCredential(QString* error = nullptr) const;
    bool busy() const { return m_busy; }
    static QString makeCode(quint64 repositoryId, const QString& packId);
    static bool parseCode(const QString& code, quint64* repositoryId, QString* packId, QString* error = nullptr);

   public slots:
    void verifyAccount();
    void importGitCredentialManager(const QString& userName = QString());
    void inspectRepository(const QString& repository);
    void resolve(const QString& code);
    void publish(const QString& repository, const QJsonObject& manifest, const QString& archivePath);
    void download(const SharedPacks::RemotePack& pack, const QString& destinationPath);
    void cancel();

   signals:
    void busyChanged(bool busy);
    void status(const QString& text);
    void progress(qint64 received, qint64 total);
    void failed(const QString& message);
    void accountVerified(const QString& login);
    void repositoryReady(const QString& repository, quint64 repositoryId);
    void resolved(const SharedPacks::RemotePack& pack);
    void published(const SharedPacks::RemotePack& pack);
    void downloaded(const QString& archivePath);

   private:
    using JsonCallback = std::function<void(const QJsonValue&)>;
    using BytesCallback = std::function<void(const QByteArray&)>;
    bool begin();
    void finish();
    void fail(const QString& message);
    void requestJson(const QUrl& url, const QByteArray& method, const QJsonValue& data, bool authenticated, JsonCallback callback);
    void requestBytes(const QUrl& url, qint64 maximumBytes, BytesCallback callback, int redirectCount = 0);
    void listPackReleases(int page);
    void resolveRelease();
    void createDraft();
    void uploadAsset(const QString& name, const QByteArray& payload, const QByteArray& mime, JsonCallback callback);
    void uploadArchive();
    void publishDraft();
    void downloadChunked(const QUrl& url, int redirectCount = 0);
    QString replyError(QNetworkReply* reply, const QByteArray& body) const;
    bool validApiUrl(const QUrl& url, bool authenticated) const;

    QNetworkAccessManager m_network;
    QByteArray m_token;
    QString m_login;
    QString m_targetBranch;
    QPointer<QNetworkReply> m_reply;
    QPointer<QProcess> m_process;
    quint64 m_generation = 0;
    bool m_busy = false;
    quint64 m_repositoryId = 0;
    QString m_repository;
    QString m_packId;
    int m_highestRevision = 0;
    QJsonObject m_release;
    QJsonObject m_manifest;
    QString m_archivePath;
    QString m_archiveHash;
    qint64 m_archiveSize = 0;
    QString m_downloadPath;
    qint64 m_ownedDraftId = 0;
    bool m_publishing = false;
    bool m_cleaning = false;
    std::unique_ptr<QSaveFile> m_downloadFile;
    std::unique_ptr<QCryptographicHash> m_downloadHash;
    qint64 m_downloadReceived = 0;
};
}

Q_DECLARE_METATYPE(SharedPacks::RemotePack)
