// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Prism Fork by Faust - Minecraft Launcher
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
 */

#pragma once

#include <QPointer>
#include <QString>
#include <QWidget>
#include <functional>

#include "ui/shell/FaustNavRail.h"
#include "ui/themes/DesignTokens.h"

class QMenu;
class QTimer;
class AmbientCanvas;
class SmoothPageHost;
class HeroStagePage;
class LibraryPage;
class ThemeStudioPage;
class AccountsPage;
class ToolsPage;
class MinecraftInstance;

struct ShellActions {
    std::function<void()> launchSelected;
    std::function<void()> killSelected;
    std::function<void(const QString& id)> launchById;
    std::function<void(const QString& id)> activateById;
    std::function<void(const QString& id)> selectInstance;
    std::function<void(const QString& id, const QPoint& globalPos)> contextMenuForInstance;
    std::function<void()> addInstance;
    std::function<void()> editSelected;
    std::function<void()> openModsSelected;
    std::function<void()> openConsoleSelected;
    std::function<void()> openFolderSelected;
    std::function<void()> copySelected;
    std::function<void()> exportSelected;
    std::function<void()> sharedPacks;
    std::function<void()> lanShare;
    std::function<void()> createShortcutSelected;
    std::function<void()> changeIconSelected;
    std::function<void()> renameSelected;
    std::function<void()> changeGroupSelected;
    std::function<void()> deleteSelected;
    std::function<void(const QStringList& ids, bool deleteAll)> deleteInstances;
    std::function<void()> refreshInstances;
    std::function<void()> manageAccounts;
    std::function<void()> manageSkins;
    std::function<void()> openSettings;
    std::function<void()> openGlobalLog;
    std::function<void()> openNews;
    std::function<void()> openAbout;
    std::function<void()> checkUpdates;
    std::function<void()> openWiki;
    std::function<void()> openInstancesFolder;
    std::function<void()> openCentralModsFolder;
    std::function<void()> openLogsFolder;
    std::function<void()> openJavaFolder;
    std::function<void()> undoTrash;
    std::function<void()> toggleLegacyMode;
    std::function<QMenu*(QWidget* parent)> createMoreMenu;
};

class FaustShell : public QWidget {
    Q_OBJECT
   public:
    explicit FaustShell(ShellActions actions, QWidget* parent = nullptr);
    ~FaustShell() override = default;

    void applyDesignTokens(const DesignTokens& tokens);
    void setSelectedInstance(MinecraftInstance* inst);
    void setActivePage(FaustNavRail::Page page, bool animate = true);
    FaustNavRail::Page activePage() const;
    void refreshAll();
    void refreshAccounts();
    void refreshInstanceState();
    void focusSearch();
    void setLibrarySelectMode(bool enabled);
    void selectAllInLibrary();
    void selectFirstInLibrary(int count);

   protected:
    void resizeEvent(QResizeEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

   private:
    void scheduleRefresh();
    QList<MinecraftInstance*> collectInstances() const;

    ShellActions m_actions;
    DesignTokens m_tokens;
    QPointer<MinecraftInstance> m_selected;

    AmbientCanvas* m_ambientCanvas = nullptr;
    FaustNavRail* m_navRail = nullptr;
    SmoothPageHost* m_pageHost = nullptr;

    HeroStagePage* m_homePage = nullptr;
    LibraryPage* m_libraryPage = nullptr;
    ThemeStudioPage* m_themeStudioPage = nullptr;
    AccountsPage* m_accountsPage = nullptr;
    ToolsPage* m_toolsPage = nullptr;

    QTimer* m_refreshTimer = nullptr;
};
