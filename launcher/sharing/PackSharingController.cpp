// SPDX-License-Identifier: GPL-3.0-only
#include "PackSharingController.h"

#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPointer>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimer>
#include <QtConcurrent/QtConcurrentRun>
#include <algorithm>
#include <functional>

#include "Application.h"
#include "InstanceList.h"
#include "minecraft/MinecraftInstance.h"
#include "minecraft/PackProfile.h"
#include "net/Mode.h"
#include "GitHubCredentialStore.h"
#include "GitHubPackService.h"
#include "PackStore.h"

using namespace SharedPacks;

namespace {
bool metadataPathIsLinked(const QString& path)
{
    QFileInfo info(path);
    for (;;) {
        if (info.isSymLink() || info.isJunction()) return true;
        const QString current = info.absoluteFilePath();
        const QString parent = info.absolutePath();
        if (current == parent) return false;
        info.setFile(parent);
    }
}
QJsonObject publisherState(const QString& root)
{
    QFile file(QDir(root).filePath(".faustpack/publisher.json"));
    if (root.isEmpty() || metadataPathIsLinked(file.fileName()) || !file.open(QIODevice::ReadOnly) || file.size() > 4 * 1024 * 1024) {
        return {};
    }
    return QJsonDocument::fromJson(file.readAll()).object();
}

Result<> savePublisher(const QString& root, const RemotePack& pack)
{
    const QString directory = QDir(root).filePath(".faustpack");
    const QString path = QDir(directory).filePath("publisher.json");
    if (!QFileInfo(root).isDir() || metadataPathIsLinked(path)) {
        return std::unexpected(QStringLiteral("The instance metadata path is not a regular local directory"));
    }
    if (!QDir().mkpath(directory)) {
        return std::unexpected(QStringLiteral("Cannot create the pack metadata directory"));
    }
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        return std::unexpected(file.errorString());
    }
    const QByteArray bytes = QJsonDocument(QJsonObject{{"code", pack.code}, {"repository", pack.repository},
        {"manifest", pack.manifest}}).toJson();
    if (file.write(bytes) != bytes.size() || !file.commit()) {
        return std::unexpected(file.errorString());
    }
    return {};
}

Result<QByteArray> loadCover(const QString& path)
{
    if (path.isEmpty()) {
        return QByteArray();
    }
    const QFileInfo info(path);
    if (!info.isFile() || info.size() > 8 * 1024 * 1024) {
        return std::unexpected(QStringLiteral("Choose a local cover image smaller than 8 MiB"));
    }
    QImageReader reader(path);
    const QSize size = reader.size();
    if (!size.isValid() || size.width() > 4096 || size.height() > 4096) {
        return std::unexpected(QStringLiteral("Cover dimensions must be at most 4096 × 4096"));
    }
    reader.setAutoTransform(true);
    reader.setScaledSize(size.scaled(320, 180, Qt::KeepAspectRatio));
    const QImage image = reader.read();
    if (image.isNull()) {
        return std::unexpected(QStringLiteral("Cannot decode the selected cover image"));
    }
    QByteArray png;
    QBuffer buffer(&png);
    if (!buffer.open(QIODevice::WriteOnly) || !image.save(&buffer, "PNG") || png.size() > 256 * 1024) {
        return std::unexpected(QStringLiteral("Cannot prepare the cover thumbnail"));
    }
    return png;
}

QString minecraftVersion(const Manifest& manifest)
{
    for (const auto entry : manifest.components.value("components").toArray()) {
        const auto component = entry.toObject();
        if (component.value("uid").toString() == "net.minecraft") {
            return component.value("version").toString();
        }
    }
    return {};
}
}

struct PackSharingController::State {
    enum class Operation { Idle, Inspect, Check, Credentials, Repository, ResolvePublishing, Build, Publish, DownloadInstall, DownloadUpdate, Apply, Rollback };
    PackSharingController* owner;
    QPointer<MinecraftInstance> instance;
    QPointer<MinecraftInstance> reservedInstance;
    bool profileQuiesced = false;
    GitHubPackService* service;
    Operation operation = Operation::Idle;
    bool busy = false;
    bool diskBusy = false;
    bool cancelRequested = false;
    bool previewValid = false;
    bool remember = false;
    QString repository, title, description, serverAddress, login;
    QStringList files;
    QByteArray cover;
    BuildOptions buildOptions;
    RemotePack remote;
    Manifest manifest;
    std::unique_ptr<QTemporaryDir> temporary;
    std::function<void()> waitForDisk;

    State(PackSharingController* controller, MinecraftInstance* selected)
        : owner(controller), instance(selected), service(new GitHubPackService(controller)) {}
    ~State() { if (waitForDisk) waitForDisk(); releaseReservation(); }
    void releaseReservation()
    {
        if (reservedInstance) {
            if (profileQuiesced) {
                const auto result = reservedInstance->getPackProfile()->reloadFromDisk(Net::Mode::Offline);
                if (!result) emit owner->statusChanged(PackSharingController::tr("The instance profile could not be refreshed: %1").arg(result.error()));
            }
            reservedInstance->releaseOperation(owner);
        }
        profileQuiesced = false;
        reservedInstance.clear();
    }
    bool reserve(bool recovery = false)
    {
        if (!editable()) return false;
        if (!reservedInstance) {
            if (!instance->reserveForOperation(owner)) {
                fail(PackSharingController::tr("The selected instance is busy. Wait for its current operation to finish."));
                return false;
            }
            reservedInstance = instance;
            const auto result = instance->getPackProfile()->quiesceForExternalChange(recovery
                ? PackProfile::ExternalChangeMode::DiscardPending : PackProfile::ExternalChangeMode::FlushPending);
            if (!result) { fail(result.error()); return false; }
            profileQuiesced = true;
            if (!recovery) instance->saveNow();
        }
        return true;
    }
    QString root() const { return instance ? instance->instanceRoot() : QString(); }
    void setBusy(bool value)
    {
        if (busy != value) { busy = value; emit owner->busyChanged(value); }
    }
    bool begin(Operation next)
    {
        if (busy) {
            emit owner->errorOccurred(PackSharingController::tr("A pack operation is already in progress."));
            return false;
        }
        operation = next;
        cancelRequested = false;
        setBusy(true);
        emit owner->progressChanged(0);
        return true;
    }
    void fail(const QString& message)
    {
        releaseReservation();
        operation = Operation::Idle;
        setBusy(false);
        emit owner->errorOccurred(message);
    }
    bool editable()
    {
        if (!instance) { fail(PackSharingController::tr("Select an instance first.")); return false; }
        if (instance->isRunning()) { fail(PackSharingController::tr("Stop the selected instance before changing or publishing its files.")); return false; }
        return true;
    }
    bool scratch()
    {
        temporary = std::make_unique<QTemporaryDir>(QDir::tempPath() + "/faust-sharing-XXXXXX");
        if (!temporary->isValid()) { fail(PackSharingController::tr("Cannot create a temporary pack workspace.")); return false; }
        return true;
    }
    void complete(const QString& message, const QString& code = {})
    {
        releaseReservation();
        operation = Operation::Idle;
        setBusy(false);
        emit owner->progressChanged(100);
        emit owner->completed(message, code);
    }
    template<class T, class Work, class Done>
    void disk(Work work, Done done)
    {
        diskBusy = true;
        auto* watcher = new QFutureWatcher<Result<T>>(owner);
        auto future = QtConcurrent::run(std::move(work));
        waitForDisk = [future]() mutable { future.waitForFinished(); };
        QObject::connect(watcher, &QFutureWatcher<Result<T>>::finished, owner, [this, watcher, done = std::move(done)]() mutable {
            diskBusy = false;
            waitForDisk = {};
            try {
                auto result = watcher->result();
                watcher->deleteLater();
                done(std::move(result));
            } catch (...) {
                watcher->deleteLater();
                fail(PackSharingController::tr("The pack disk operation failed unexpectedly."));
            }
        });
        watcher->setFuture(future);
    }
    void refreshInstance()
    {
        if (instance) {
            instance->reloadSettings();
            const auto result = instance->getPackProfile()->reloadFromDisk(Net::Mode::Offline);
            if (reservedInstance == instance) profileQuiesced = false;
            if (!result) {
                emit owner->statusChanged(PackSharingController::tr("Files are ready; component metadata will refresh at the next launch."));
            }
        }
        if (auto* app = APPLICATION_DYN; app && app->instances()) {
            app->instances()->loadList();
        }
    }
    void buildAndPublish()
    {
        if (cancelRequested) { fail(PackSharingController::tr("Publication cancelled.")); return; }
        if (!reserve() || !scratch()) return;
        operation = Operation::Build;
        emit owner->statusChanged(PackSharingController::tr("Preparing selected files and their checksums…"));
        buildOptions.title = title;
        buildOptions.description = description;
        buildOptions.serverAddress = serverAddress;
        buildOptions.coverPng = cover;
        const QString source = root(), output = temporary->path();
        const auto selected = files;
        const auto options = buildOptions;
        disk<ExportedPack>([source, selected, options, output] { return PackStore::build(source, selected, options, output); },
            [this](Result<ExportedPack> result) {
                if (!result) { fail(result.error()); return; }
                if (cancelRequested) { fail(PackSharingController::tr("Publication cancelled before upload.")); return; }
                operation = Operation::Publish;
                service->publish(repository, result->manifest.toJson(), result->archivePath);
            });
    }
    void showRemote(const RemotePack& value)
    {
        const auto parsed = Manifest::fromJson(value.manifest);
        if (!parsed) { fail(parsed.error()); return; }
        if (parsed->repositoryId != value.repositoryId || InviteCode{parsed->repositoryId, parsed->packId}.encode() != value.code) {
            fail(PackSharingController::tr("The invitation and pack identity do not match.")); return;
        }
        remote = value;
        manifest = *parsed;
        const QString target = root();
        const auto next = manifest;
        disk<Diff>([target, next]() -> Result<Diff> {
            const auto installed = target.isEmpty() ? Result<LocalState>(std::unexpected(QString())) : PackStore::state(target);
            if (!installed || installed->manifest.repositoryId != next.repositoryId || installed->manifest.packId != next.packId) {
                Diff result;
                for (const auto& file : next.files) result.added.append(file.path);
                return result;
            }
            return PackStore::diff(target, next);
        }, [this](Result<Diff> result) {
            if (!result) { fail(result.error()); return; }
            if (cancelRequested) { fail(PackSharingController::tr("Pack lookup cancelled.")); return; }
            QStringList changes;
            for (const auto& path : result->added) changes << PackSharingController::tr("Add: %1").arg(path);
            for (const auto& path : result->changed) changes << PackSharingController::tr("Update: %1").arg(path);
            for (const auto& path : result->removed) changes << PackSharingController::tr("Remove: %1").arg(path);
            for (const auto& path : result->modifiedLocally) changes << PackSharingController::tr("Back up local edit: %1").arg(path);
            for (const auto& path : result->conflicts) changes << PackSharingController::tr("Local file conflict: %1").arg(path);
            if (result->componentsChanged) changes << PackSharingController::tr("Minecraft or loader components will change.");
            const auto local = PackStore::state(root());
            const bool same = local && local->manifest.repositoryId == manifest.repositoryId && local->manifest.packId == manifest.packId;
            qint64 total = 0;
            for (const auto& file : manifest.files) total += file.size;
            previewValid = true;
            operation = Operation::Idle;
            setBusy(false);
            QStringList componentSummary;
            for (const auto value : manifest.components.value("components").toArray()) {
                const auto component = value.toObject();
                componentSummary << component.value("uid").toString() + " " + component.value("version").toString();
            }
            emit owner->previewReady({{"title", manifest.title}, {"description", manifest.description},
                {"code", remote.code}, {"revision", manifest.revision}, {"minecraftVersion", minecraftVersion(manifest)},
                {"fileCount", manifest.files.size()}, {"totalBytes", total}, {"changes", changes}, {"coverBytes", manifest.coverPng},
                {"serverAddress", manifest.serverAddress}, {"componentSummary", componentSummary.join(" · ")}, {"canInstall", true},
                {"canUpdate", same && manifest.revision > local->manifest.revision && result->conflicts.isEmpty() && instance && !instance->isRunning()}});
            emit owner->statusChanged(same && manifest.revision <= local->manifest.revision
                ? PackSharingController::tr("This instance is already on the latest published revision.")
                : PackSharingController::tr("Review the pack before installing or updating it."));
        });
    }
};

PackSharingController::PackSharingController(MinecraftInstance* instance, QObject* parent)
    : QObject(parent), d(std::make_unique<State>(this, instance))
{
    connect(d->service, &GitHubPackService::status, this, &PackSharingController::statusChanged);
    connect(d->service, &GitHubPackService::failed, this, [this](const QString& error) { d->fail(error); });
    connect(d->service, &GitHubPackService::progress, this, [this](qint64 done, qint64 total) {
        emit progressChanged(total > 0 ? int(std::clamp(done * 100.0 / total, 0.0, 100.0)) : 0);
    });
    connect(d->service, &GitHubPackService::accountVerified, this, [this](const QString& login) {
        if (d->operation != State::Operation::Credentials) return;
        d->login = login;
        if (d->remember) {
            QString error;
            if (!d->service->rememberCredential(&error)) emit statusChanged(tr("Connected; this sign-in could not be remembered: %1").arg(error));
        }
        d->operation = State::Operation::Repository;
        d->service->inspectRepository(d->repository);
    });
    connect(d->service, &GitHubPackService::repositoryReady, this, [this](const QString& repository, quint64 id) {
        if (d->operation != State::Operation::Repository) return;
        d->repository = repository;
        d->buildOptions.repositoryId = id;
        const auto authored = publisherState(d->root());
        const auto authoredManifest = Manifest::fromJson(authored.value("manifest").toObject());
        const auto installed = PackStore::state(d->root());
        QString existing;
        if (authoredManifest && authoredManifest->repositoryId == id) {
            const auto code = InviteCode::parse(authored.value("code").toString());
            if (!code || code->repositoryId != id || code->packId != authoredManifest->packId) {
                d->fail(tr("The saved publishing invitation does not match its pack identity.")); return;
            }
            existing = code->encode();
        }
        else if (installed && installed->manifest.repositoryId == id) existing = installed->code;
        if (!existing.isEmpty()) {
            d->operation = State::Operation::ResolvePublishing;
            d->service->resolve(existing);
        } else {
            d->buildOptions.packId = newPackId();
            d->buildOptions.revision = 1;
            d->buildAndPublish();
        }
    });
    connect(d->service, &GitHubPackService::resolved, this, [this](const RemotePack& pack) {
        if (d->operation == State::Operation::ResolvePublishing) {
            const auto parsed = Manifest::fromJson(pack.manifest);
            if (!parsed || parsed->repositoryId != d->buildOptions.repositoryId || parsed->revision >= 1000000) {
                d->fail(parsed ? tr("The published pack identity or revision is invalid.") : parsed.error()); return;
            }
            d->buildOptions.packId = parsed->packId;
            d->buildOptions.revision = parsed->revision + 1;
            d->buildAndPublish();
        } else if (d->operation == State::Operation::Inspect || d->operation == State::Operation::Check) {
            d->showRemote(pack);
        }
    });
    connect(d->service, &GitHubPackService::published, this, [this](const RemotePack& pack) {
        const QString root = d->root();
        d->disk<void>([root, pack] { return savePublisher(root, pack); }, [this, pack](Result<> result) {
            const QString message = result ? tr("Pack published. Share the invitation code with your friends.")
                : tr("Pack published; its local publishing link could not be saved: %1").arg(result.error());
            d->complete(message, pack.code);
        });
    });
    connect(d->service, &GitHubPackService::downloaded, this, [this](const QString& archive) {
        const auto operation = d->operation;
        const auto manifest = d->manifest;
        const auto remote = d->remote;
        if (operation == State::Operation::DownloadUpdate) {
            if (!d->reserve()) return;
            const QString root = d->root();
            d->operation = State::Operation::Apply;
            emit statusChanged(tr("Saving a snapshot and applying the update…"));
            d->disk<QString>([root, manifest, remote, archive] { return PackStore::update(root, manifest, archive, remote.code, remote.repository); },
                [this](Result<QString> result) {
                    if (!result) { d->fail(result.error()); return; }
                    d->refreshInstance();
                    d->previewValid = false;
                    d->complete(tr("Update applied. The previous managed files are available for rollback."), d->remote.code);
                });
        } else if (operation == State::Operation::DownloadInstall) {
            auto* app = APPLICATION_DYN;
            if (!app || !app->instances() || app->instances()->primaryDir().isEmpty()) {
                d->fail(tr("No instance directory is configured.")); return;
            }
            const QString directory = app->instances()->primaryDir();
            QString destination;
            for (int suffix = 0; suffix < 10000; ++suffix) {
                const QString id = "Shared-" + manifest.packId + (suffix ? "-" + QString::number(suffix) : QString());
                destination = QDir(directory).filePath(id);
                if (!QFileInfo::exists(destination)) break;
                destination.clear();
            }
            if (destination.isEmpty()) { d->fail(tr("Cannot allocate a unique instance folder.")); return; }
            const QString name = d->title.isEmpty() ? manifest.title : d->title;
            d->operation = State::Operation::Apply;
            emit statusChanged(tr("Installing verified pack files…"));
            d->disk<void>([destination, name, manifest, archive, remote] { return PackStore::install(destination, name, manifest, archive, remote.code, remote.repository); },
                [this, destination](Result<> result) {
                    if (!result) { d->fail(result.error()); return; }
                    if (auto* application = APPLICATION_DYN; application && application->instances()) {
                        application->instances()->loadList();
                        d->instance = application->instances()->getInstanceById(QFileInfo(destination).fileName());
                    }
                    d->previewValid = false;
                    d->complete(tr("Shared pack installed. It is ready in your library."), d->remote.code);
                });
        }
    });
    if (instance && QFileInfo::exists(QDir(instance->instanceRoot()).filePath(".faustpack/pending.json"))) {
        QTimer::singleShot(0, this, [this] {
            if (!d->begin(State::Operation::Apply) || !d->reserve(true)) return;
            const QString root = d->root();
            emit statusChanged(tr("Recovering the interrupted pack operation…"));
            d->disk<void>([root] { return PackStore::recover(root); }, [this](Result<> result) {
                if (!result) { d->fail(result.error()); return; }
                d->refreshInstance();
                d->complete(tr("The interrupted pack operation has been recovered."));
            });
        });
    }
}

PackSharingController::~PackSharingController()
{
    if (d) {
        disconnect(d->service, nullptr, this, nullptr);
        d->service->cancel();
        if (d->waitForDisk) d->waitForDisk();
    }
}

QVariantMap PackSharingController::localInfo() const
{
    QVariantMap result{{"hasInstance", bool(d->instance)}, {"linked", false}, {"running", d->instance && d->instance->isRunning()},
                       {"rollbackAvailable", false}, {"revision", 0}};
    if (!d->instance) return result;
    result["name"] = d->instance->name();
    const auto state = PackStore::state(d->root());
    if (state) {
        result["linked"] = true;
        result["code"] = state->code;
        result["revision"] = state->manifest.revision;
        result["repository"] = state->sourceRepository;
        result["description"] = state->manifest.description;
        result["serverAddress"] = state->manifest.serverAddress;
    } else {
        const auto publisher = publisherState(d->root());
        const auto manifest = Manifest::fromJson(publisher.value("manifest").toObject());
        if (manifest) {
            result["published"] = true;
            result["code"] = publisher.value("code").toString();
            result["revision"] = manifest->revision;
            result["repository"] = publisher.value("repository").toString();
            result["description"] = manifest->description;
            result["serverAddress"] = manifest->serverAddress;
        }
    }
    const auto snapshots = PackStore::snapshots(d->root());
    result["rollbackAvailable"] = snapshots && !snapshots->isEmpty();
    return result;
}

QStringList PackSharingController::candidateFiles() const
{
    if (!d->instance) return {};
    const auto result = PackStore::candidateFiles(d->root());
    return result ? *result : QStringList();
}

bool PackSharingController::savedCredentialAvailable() const
{
    QString token;
    return GitHubCredentialStore::load(&token) || !QStandardPaths::findExecutable("git").isEmpty() ||
           QFileInfo::exists("C:/Program Files/Git/cmd/git.exe");
}

void PackSharingController::inspectCode(const QString& code)
{
    if (!d->begin(State::Operation::Inspect)) return;
    d->previewValid = false;
    emit previewReady({{"canInstall", false}, {"canUpdate", false}});
    const auto parsed = InviteCode::parse(code);
    if (!parsed) { d->fail(parsed.error()); return; }
    d->service->resolve(parsed->encode());
}

void PackSharingController::publishPack(const QString& repository, const QString& token, bool rememberToken,
    const QString& title, const QString& description, const QStringList& selectedFiles,
    const QString& serverAddress, const QString& coverFile)
{
    if (!d->begin(State::Operation::Credentials) || !d->editable()) return;
    const auto cover = loadCover(coverFile);
    if (!cover) { d->fail(cover.error()); return; }
    d->repository = repository.trimmed();
    d->title = title.trimmed();
    d->description = description;
    d->serverAddress = serverAddress.trimmed();
    d->cover = *cover;
    d->files = selectedFiles;
    d->remember = rememberToken;
    QString credential = token.trimmed();
    if (credential.isEmpty()) GitHubCredentialStore::load(&credential);
    if (!credential.isEmpty()) {
        d->service->setToken(credential);
        if (d->operation != State::Operation::Credentials) return;
        d->service->verifyAccount();
    } else {
        d->service->importGitCredentialManager();
    }
}

void PackSharingController::installPack(const QString& instanceName)
{
    if (!d->previewValid) { emit errorOccurred(tr("Inspect an invitation code before installing.")); return; }
    if (!d->begin(State::Operation::DownloadInstall) || !d->scratch()) return;
    d->title = instanceName.trimmed();
    d->service->download(d->remote, QDir(d->temporary->path()).filePath("faustpack.zip"));
}

void PackSharingController::checkUpdates()
{
    if (!d->begin(State::Operation::Check)) return;
    const auto current = PackStore::state(d->root());
    if (!current) { d->fail(tr("The selected instance is not linked to a shared pack.")); return; }
    d->previewValid = false;
    emit previewReady({{"canInstall", false}, {"canUpdate", false}});
    d->service->resolve(current->code);
}

void PackSharingController::applyUpdate()
{
    if (!d->previewValid) { emit errorOccurred(tr("Check the published changes before updating.")); return; }
    if (!d->begin(State::Operation::DownloadUpdate) || !d->editable() || !d->scratch()) return;
    const auto current = PackStore::state(d->root());
    if (!current || current->manifest.repositoryId != d->manifest.repositoryId || current->manifest.packId != d->manifest.packId ||
        d->manifest.revision <= current->manifest.revision) {
        d->fail(tr("The preview is not a newer revision of this instance's pack.")); return;
    }
    d->service->download(d->remote, QDir(d->temporary->path()).filePath("faustpack.zip"));
}

void PackSharingController::rollback()
{
    if (!d->begin(State::Operation::Rollback) || !d->reserve()) return;
    const QString root = d->root();
    emit statusChanged(tr("Restoring the last managed-file snapshot…"));
    d->disk<void>([root] { return PackStore::rollback(root); }, [this](Result<> result) {
        if (!result) { d->fail(result.error()); return; }
        d->refreshInstance();
        d->previewValid = false;
        d->complete(tr("The previous pack revision has been restored."));
    });
}

void PackSharingController::cancel()
{
    if (!d->busy) return;
    d->cancelRequested = true;
    if (d->diskBusy) {
        emit statusChanged(tr("Finishing the current disk step safely…"));
    } else if (d->service->busy()) {
        d->service->cancel();
    } else {
        d->fail(tr("Pack operation cancelled."));
    }
}
