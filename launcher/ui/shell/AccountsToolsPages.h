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

#include <QWidget>

#include "ui/themes/DesignTokens.h"

class QLabel;
class QScrollArea;
class QGridLayout;
class QVBoxLayout;
class Skin3DWidget;

class AccountsPage : public QWidget {
    Q_OBJECT
   public:
    explicit AccountsPage(QWidget* parent = nullptr);
    ~AccountsPage() override = default;

    void applyDesignTokens(const DesignTokens& tokens);
    void refreshAccounts();

   signals:
    void manageAccountsClicked();
    void manageSkinsClicked();

   protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

   private:
    int calculateColumns() const;
    void refreshShowcase();

    DesignTokens m_tokens;
    int m_lastCols = 0;
    QLabel* m_title = nullptr;
    QLabel* m_countPill = nullptr;
    QWidget* m_manageBtn = nullptr;
    QWidget* m_skinsBtn = nullptr;
    QWidget* m_showcaseCard = nullptr;
    QLabel* m_showcaseBadge = nullptr;
    QLabel* m_showcaseType = nullptr;
    Skin3DWidget* m_skin3D = nullptr;
    QScrollArea* m_scroll = nullptr;
    QWidget* m_container = nullptr;
    QGridLayout* m_grid = nullptr;
};

class ToolsPage : public QWidget {
    Q_OBJECT
   public:
    explicit ToolsPage(QWidget* parent = nullptr);
    ~ToolsPage() override = default;

    void applyDesignTokens(const DesignTokens& tokens);

   signals:
    void addInstanceClicked();
    void sharedPacksClicked();
    void lanShareClicked();
    void openSettingsClicked();
    void openGlobalLogClicked();
    void openNewsClicked();
    void refreshInstancesClicked();
    void openInstancesFolderClicked();
    void openCentralModsFolderClicked();
    void openLogsFolderClicked();
    void openJavaFolderClicked();
    void checkUpdatesClicked();
    void undoTrashClicked();
    void openWikiClicked();
    void openAboutClicked();
    void toggleLegacyModeClicked();

   protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

   private:
    void rebuildHub();
    int calculateColumns() const;

    DesignTokens m_tokens;
    int m_lastCols = 0;
    QLabel* m_title = nullptr;
    QScrollArea* m_scroll = nullptr;
    QWidget* m_container = nullptr;
    QVBoxLayout* m_body = nullptr;
};
