// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QList>
#include <QString>
#include "Result.h"

namespace SharedPacks {
inline constexpr int SchemaVersion = 1;
inline constexpr int MaximumFiles = 10000;
inline constexpr qint64 MaximumFileSize = 512LL * 1024 * 1024;
inline constexpr qint64 MaximumTotalSize = 4LL * 1024 * 1024 * 1024;
inline constexpr qint64 MaximumArchiveSize = 2LL * 1024 * 1024 * 1024;

struct FileEntry {
    QString path;
    qint64 size = 0;
    QString sha256;
    QJsonObject toJson() const;
};

struct InviteCode {
    quint64 repositoryId = 0;
    QString packId;
    QString encode() const;
    static Result<InviteCode> parse(const QString& text);
};

struct Manifest {
    quint64 repositoryId = 0;
    QString packId;
    int revision = 1;
    QString title;
    QString description;
    QJsonObject components;
    QList<FileEntry> files;
    qint64 archiveSize = 0;
    QString archiveSha256;
    QString serverAddress;
    QByteArray coverPng;

    Result<> validate() const;
    QJsonObject toJson() const;
    QByteArray toBytes() const;
    static Result<Manifest> fromJson(const QJsonObject& json);
    static Result<Manifest> fromBytes(const QByteArray& bytes);
};

Result<> validateManagedPath(const QString& path);
QString newPackId();
Result<QString> sha256File(const QString& path, qint64 maximumSize = MaximumFileSize);
}
