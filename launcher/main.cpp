// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Prism Launcher - Minecraft Launcher
 *  Copyright (C) 2022 Sefa Eyeoglu <contact@scrumplex.net>
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, version 3.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <https://www.gnu.org/licenses/>.
 *
 * This file incorporates work covered by the following copyright and
 * permission notice:
 *
 *      Copyright 2013-2021 MultiMC Contributors
 *
 *      Licensed under the Apache License, Version 2.0 (the "License");
 *      you may not use this file except in compliance with the License.
 *      You may obtain a copy of the License at
 *
 *          http://www.apache.org/licenses/LICENSE-2.0
 *
 *      Unless required by applicable law or agreed to in writing, software
 *      distributed under the License is distributed on an "AS IS" BASIS,
 *      WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 *      See the License for the specific language governing permissions and
 *      limitations under the License.
 */

#include <iostream>
#include <optional>
#include <string>

#include "Application.h"

#if defined Q_OS_WIN32
#include "console/WindowsConsole.h"
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>

namespace {
std::wstring quoteWindowsArg(const std::wstring& arg)
{
    if (!arg.empty() && arg.find_first_of(L" \t\n\v\"") == std::wstring::npos) {
        return arg;
    }

    std::wstring quoted;
    quoted.push_back(L'"');

    size_t backslashes = 0;
    for (wchar_t ch : arg) {
        if (ch == L'\\') {
            ++backslashes;
        } else if (ch == L'"') {
            quoted.append(backslashes * 2 + 1, L'\\');
            quoted.push_back(L'"');
            backslashes = 0;
        } else {
            quoted.append(backslashes, L'\\');
            quoted.push_back(ch);
            backslashes = 0;
        }
    }

    quoted.append(backslashes * 2, L'\\');
    quoted.push_back(L'"');
    return quoted;
}

std::wstring getCurrentExecutablePath()
{
    std::wstring buffer(MAX_PATH, L'\0');
    for (;;) {
        DWORD copied = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
        if (copied == 0) {
            return {};
        }
        if (copied < buffer.size()) {
            buffer.resize(copied);
            return buffer;
        }
        if (buffer.size() >= 32768) {
            return {};
        }
        buffer.resize(buffer.size() * 2);
    }
}

std::wstring getCurrentWorkingDir()
{
    DWORD required = GetCurrentDirectoryW(0, nullptr);
    if (required == 0) {
        return {};
    }
    std::wstring buffer(required, L'\0');
    DWORD copied = GetCurrentDirectoryW(required, buffer.data());
    if (copied == 0 || copied >= required) {
        return {};
    }
    buffer.resize(copied);
    return buffer;
}

std::optional<int> ensureRunningAsAdministrator([[maybe_unused]] int argc, [[maybe_unused]] char* argv[])
{
    HANDLE token = nullptr;
    TOKEN_ELEVATION elevation{};
    DWORD retLen = 0;
    bool isElevated = false;

    if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) {
        if (GetTokenInformation(token, TokenElevation, &elevation, sizeof(elevation), &retLen)) {
            isElevated = elevation.TokenIsElevated != 0;
        }
        CloseHandle(token);
    }

    if (isElevated) {
        SetEnvironmentVariableW(L"FAUST_ELEVATION_ATTEMPTED", nullptr);
        return std::nullopt;
    }

    wchar_t attempted[8] = {};
    if (GetEnvironmentVariableW(L"FAUST_ELEVATION_ATTEMPTED", attempted, 8) > 0) {
        MessageBoxW(nullptr, L"Administrator privileges are required to launch Prism Fork by Faust.", L"Prism Fork by Faust",
                    MB_OK | MB_ICONERROR);
        return 1;
    }

    const std::wstring exePath = getCurrentExecutablePath();
    if (exePath.empty()) {
        MessageBoxW(nullptr, L"Administrator privileges are required to launch Prism Fork by Faust.", L"Prism Fork by Faust",
                    MB_OK | MB_ICONERROR);
        return 1;
    }

    std::wstring params;
    int argcW = 0;
    if (LPWSTR* argvW = CommandLineToArgvW(GetCommandLineW(), &argcW)) {
        for (int i = 1; i < argcW; ++i) {
            if (!params.empty()) {
                params.push_back(L' ');
            }
            params.append(quoteWindowsArg(argvW[i]));
        }
        LocalFree(argvW);
    }

    SetEnvironmentVariableW(L"FAUST_ELEVATION_ATTEMPTED", L"1");
    const std::wstring workDir = getCurrentWorkingDir();
    HINSTANCE result = ShellExecuteW(nullptr, L"runas", exePath.c_str(), params.empty() ? nullptr : params.c_str(),
                                     workDir.empty() ? nullptr : workDir.c_str(), SW_SHOWNORMAL);
    if (reinterpret_cast<INT_PTR>(result) > 32) {
        return 0;
    }

    MessageBoxW(nullptr, L"Administrator privileges are required to launch Prism Fork by Faust.", L"Prism Fork by Faust",
                MB_OK | MB_ICONERROR);
    return 1;
}
}  // namespace
#endif

int main(int argc, char* argv[])
{
#if defined Q_OS_WIN32
    if (auto exitCode = ensureRunningAsAdministrator(argc, argv)) {
        return *exitCode;
    }
    // used on Windows to attach the standard IO streams
    console::WindowsConsoleGuard _consoleGuard;
#endif

    // initialize Qt
    Application app(argc, argv);
    switch (app.status()) {
        case Application::StartingUp:
        case Application::Initialized: {
            Q_INIT_RESOURCE(multimc);
            Q_INIT_RESOURCE(backgrounds);
            Q_INIT_RESOURCE(documents);
            Q_INIT_RESOURCE(prismlauncher);

            Q_INIT_RESOURCE(pe_dark);
            Q_INIT_RESOURCE(pe_light);
            Q_INIT_RESOURCE(pe_blue);
            Q_INIT_RESOURCE(pe_colored);
            Q_INIT_RESOURCE(breeze_dark);
            Q_INIT_RESOURCE(breeze_light);
            Q_INIT_RESOURCE(flat);
            Q_INIT_RESOURCE(flat_white);

            Q_INIT_RESOURCE(shaders);
            return app.exec();
        }
        case Application::Failed:
            return 1;
        case Application::Succeeded:
            return 0;
        default:
            return -1;
    }
}
