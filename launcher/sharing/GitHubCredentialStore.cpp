// SPDX-License-Identifier: GPL-3.0-only
#include "GitHubCredentialStore.h"
#include <QByteArray>

#ifdef Q_OS_WIN
#include <windows.h>
#include <wincred.h>
#endif

namespace SharedPacks {
namespace {
void setError(QString* error, const QString& value)
{
    if (error) {
        *error = value;
    }
}
}

bool GitHubCredentialStore::persistentStorageAvailable()
{
#ifdef Q_OS_WIN
    return true;
#else
    return false;
#endif
}

bool GitHubCredentialStore::load(QString* token, QString* login, QString* error)
{
    if (token) {
        token->clear();
    }
    if (login) {
        login->clear();
    }
    setError(error, {});
    if (!token) {
        setError(error, QStringLiteral("No destination was provided for the GitHub credential."));
        return false;
    }
#ifdef Q_OS_WIN
    PCREDENTIALW credential = nullptr;
    if (!CredReadW(L"PrismFaust/GitHub", CRED_TYPE_GENERIC, 0, &credential)) {
        const DWORD code = GetLastError();
        if (code != ERROR_NOT_FOUND) {
            setError(error, QStringLiteral("Windows could not read the saved GitHub credential (error %1).").arg(code));
        }
        return false;
    }
    const bool valid = credential->CredentialBlob && credential->CredentialBlobSize > 0 &&
                       credential->CredentialBlobSize <= CRED_MAX_CREDENTIAL_BLOB_SIZE;
    if (valid) {
        *token = QString::fromUtf8(reinterpret_cast<const char*>(credential->CredentialBlob), int(credential->CredentialBlobSize));
        if (login && credential->UserName) {
            *login = QString::fromWCharArray(credential->UserName);
        }
    }
    if (credential->CredentialBlob && credential->CredentialBlobSize <= CRED_MAX_CREDENTIAL_BLOB_SIZE) {
        SecureZeroMemory(credential->CredentialBlob, credential->CredentialBlobSize);
    }
    CredFree(credential);
    if (!valid) {
        setError(error, QStringLiteral("The saved GitHub credential is empty or invalid."));
    }
    return valid;
#else
    setError(error, QStringLiteral("Persistent GitHub credentials are available on Windows; use a session token on this platform."));
    return false;
#endif
}

bool GitHubCredentialStore::save(const QString& token, const QString& login, QString* error)
{
    setError(error, {});
    if (token.isEmpty() || token.contains('\r') || token.contains('\n')) {
        setError(error, QStringLiteral("Enter a valid GitHub token before saving it."));
        return false;
    }
#ifdef Q_OS_WIN
    QByteArray bytes = token.toUtf8();
    if (bytes.size() > CRED_MAX_CREDENTIAL_BLOB_SIZE) {
        bytes.fill('\0');
        setError(error, QStringLiteral("The GitHub token exceeds the Windows credential size limit."));
        return false;
    }
    QString userName = login.isEmpty() ? QStringLiteral("GitHub") : login;
    CREDENTIALW credential{};
    credential.Type = CRED_TYPE_GENERIC;
    credential.TargetName = const_cast<wchar_t*>(L"PrismFaust/GitHub");
    credential.CredentialBlobSize = DWORD(bytes.size());
    credential.CredentialBlob = reinterpret_cast<LPBYTE>(bytes.data());
    credential.Persist = CRED_PERSIST_LOCAL_MACHINE;
    credential.UserName = reinterpret_cast<LPWSTR>(userName.data());
    const bool saved = CredWriteW(&credential, 0) != FALSE;
    const DWORD code = saved ? ERROR_SUCCESS : GetLastError();
    bytes.fill('\0');
    if (!saved) {
        setError(error, QStringLiteral("Windows could not save the GitHub credential (error %1).").arg(code));
    }
    return saved;
#else
    Q_UNUSED(login);
    setError(error, QStringLiteral("This platform uses session-only GitHub tokens."));
    return false;
#endif
}

bool GitHubCredentialStore::remove(QString* error)
{
    setError(error, {});
#ifdef Q_OS_WIN
    if (CredDeleteW(L"PrismFaust/GitHub", CRED_TYPE_GENERIC, 0)) {
        return true;
    }
    const DWORD code = GetLastError();
    if (code == ERROR_NOT_FOUND) {
        return true;
    }
    setError(error, QStringLiteral("Windows could not remove the saved GitHub credential (error %1).").arg(code));
    return false;
#else
    return true;
#endif
}
}
