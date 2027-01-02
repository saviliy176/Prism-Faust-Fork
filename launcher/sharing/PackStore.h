// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "SharedPack.h"
#include <QStringList>

namespace SharedPacks {
struct BuildOptions {
    quint64 repositoryId = 0;
    QString packId;
    int revision = 1;
    QString title;
    QString description;
    QString serverAddress;
    QByteArray coverPng;
};

struct ExportedPack {
    Manifest manifest;
    QString manifestPath;
    QString archivePath;
};

struct Diff {
    QStringList added;
    QStringList changed;
    QStringList removed;
    QStringList modifiedLocally;
    QStringList conflicts;
    bool componentsChanged = false;
    QJsonObject toJson() const;
};

struct LocalState {
    Manifest manifest;
    QString code;
    QString installedAt;
    QString sourceRepository;
    QJsonObject toJson() const;
};

struct Snapshot {
    QString id;
    QString createdAt;
    QString title;
    int revision = 0;
    QJsonObject toJson() const;
};

class PackStore {
   public:
    static Result<QStringList> candidateFiles(const QString& instanceRoot);
    static Result<ExportedPack> build(const QString& instanceRoot, const QStringList& selectedPaths,
                                      const BuildOptions& options, const QString& outputDirectory);
    static Result<LocalState> state(const QString& instanceRoot);
    static Result<Diff> diff(const QString& instanceRoot, const Manifest& next);
    static Result<> verifyArchive(const QString& archivePath, const Manifest& manifest);
    static Result<> install(const QString& instanceRoot, const QString& instanceName, const Manifest& manifest,
                            const QString& archivePath, const QString& code, const QString& sourceRepository = {});
    static Result<QString> update(const QString& instanceRoot, const Manifest& manifest, const QString& archivePath,
                                   const QString& code, const QString& sourceRepository = {});
    static Result<QList<Snapshot>> snapshots(const QString& instanceRoot);
    static Result<> rollback(const QString& instanceRoot, const QString& snapshotId = {});
    static Result<> recover(const QString& instanceRoot);
};
}
