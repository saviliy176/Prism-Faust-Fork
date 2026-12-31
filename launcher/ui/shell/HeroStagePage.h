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

#include <QList>
#include <QPixmap>
#include <QPointer>
#include <QSet>
#include <QWidget>

#include "ui/themes/DesignTokens.h"
#include "ui/themes/FaustIcons.h"

class QLabel;
class QLineEdit;
class QScrollArea;
class QHBoxLayout;
class QStackedWidget;
class CrashDiagnosisCard;
class HeroPlayButton;
class HoverGlowCard;
class MinecraftInstance;

class HeroStagePage : public QWidget {
    Q_OBJECT
   public:
    explicit HeroStagePage(QWidget* parent = nullptr);
    ~HeroStagePage() override = default;

    void applyDesignTokens(const DesignTokens& tokens);
    void setInstances(const QList<MinecraftInstance*>& instances, MinecraftInstance* selected);
    void setAccountSummary(const QString& displayName, const QPixmap& face, const QColor& statusColor);
    void refreshSelectedState();
    void focusSearch();

   signals:
    void instanceSelected(const QString& id);
    void instanceContextMenuRequested(const QString& id, const QPoint& globalPos);
    void playClicked();
    void stopClicked();
    void addInstanceClicked();
    void openLibraryWithSearch(const QString& query);
    void changeIconClicked();
    void modsClicked();
    void editClicked();
    void folderClicked();
    void consoleClicked();
    void copyClicked();
    void exportClicked();
    void shortcutClicked();
    void deleteClicked();
    void accountClicked();

   protected:
    void paintEvent(QPaintEvent* event) override;

   private:
    void rebuildCarousel();
    void updateHeroContent();
    void updateCrashCard();
    void updatePresetPills();
    void updatePlayDock();
    void updateActionButtons();

    DesignTokens m_tokens;
    QList<QPointer<MinecraftInstance>> m_instances;
    QPointer<MinecraftInstance> m_selected;
    QString m_searchFilter;
    QSet<QString> m_dismissedCrashIds;
    QString m_activeCrashLogPath;
    QString m_lastAnalyzedCrashId;

    QString m_accountName;
    QPixmap m_accountFace;
    QColor m_accountStatusColor;

    // Top bar
    QLabel* m_countPill = nullptr;
    QWidget* m_searchFrame = nullptr;
    QLineEdit* m_searchEdit = nullptr;
    QWidget* m_newBtn = nullptr;

    // Smart crash diagnosis banner
    CrashDiagnosisCard* m_crashCard = nullptr;

    // Hero area
    QWidget* m_heroSurface = nullptr;
    QStackedWidget* m_heroStack = nullptr;
    QWidget* m_heroContent = nullptr;
    QWidget* m_heroEmpty = nullptr;
    QWidget* m_artworkBtn = nullptr;
    QLabel* m_heroTitle = nullptr;
    QHBoxLayout* m_chipRow = nullptr;
    QHBoxLayout* m_actionRow = nullptr;
    QHBoxLayout* m_presetRow = nullptr;
    QLabel* m_presetLabel = nullptr;
    QList<QWidget*> m_presetBtns;
    QWidget* m_killPill = nullptr;

    // Carousel
    QLabel* m_carouselLabel = nullptr;
    QScrollArea* m_carouselScroll = nullptr;
    QWidget* m_carouselContainer = nullptr;
    QHBoxLayout* m_carouselLayout = nullptr;
    QList<QPointer<HoverGlowCard>> m_carouselCards;

    // Bottom Play Dock
    QWidget* m_playDock = nullptr;
    QWidget* m_dockIconWidget = nullptr;
    QLabel* m_dockTitle = nullptr;
    QLabel* m_dockSubtitle = nullptr;
    QWidget* m_dockAccountPill = nullptr;
    QWidget* m_stopBtn = nullptr;
    HeroPlayButton* m_playBtn = nullptr;

    // Empty state button
    QWidget* m_emptyCreateBtn = nullptr;
};
