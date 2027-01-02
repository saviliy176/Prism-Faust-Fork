// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QString>

namespace SharedPacks {
class GitHubCredentialStore {
   public:
    static bool persistentStorageAvailable();
    static bool load(QString* token, QString* login = nullptr, QString* error = nullptr);
    static bool save(const QString& token, const QString& login, QString* error = nullptr);
    static bool remove(QString* error = nullptr);
};
}
