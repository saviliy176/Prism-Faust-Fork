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
#include <QPointer>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QWidget>

#include "ui/themes/DesignTokens.h"

class QLabel;
class QLineEdit;
class QComboBox;
class QScrollArea;
class QHBoxLayout;
class QGridLayout;
class MinecraftInstance;
class HoverGlowCard;

class LibraryPage : public QWidget {
    Q_OBJECT
   public:
    explicit LibraryPage(QWidget* parent = nullptr);
    ~LibraryPage() override = default;

    void applyDesignTokens(const DesignTokens& tokens);
    void setInstances(const QList<MinecraftInstance*>& instances, MinecraftInstance* selected);
    void setSearchQuery(const QString& query);
    void focusSearch();

    void setSelectMode(bool enabled);
    bool isSelectMode() const { return m_selectMode; }
    void selectAllVisible();
    void clearSelection();
    void selectFirstVisible(int count);

   signals:
    void instanceSelected(const QString& id);
    void instanceActivated(const QString& id);
    void instanceQuickPlay(const QString& id);
    void instanceContextMenuRequested(const QString& id, const QPoint& globalPos);
    void addInstanceClicked();
    void deleteInstancesRequested(const QStringList& ids, bool deleteAllRequested);

   protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

   private:
    struct CardEntry {
        QString id;
        QPointer<HoverGlowCard> card;
        QPointer<QWidget> overlay;
        QColor loaderColor;
    };

    void rebuildGroupPills();
    void rebuildGrid();
    void updateSelectionBar();
    void updateCardsSelectionState();
    void toggleSelectedId(const QString& id);
    QList<MinecraftInstance*> filteredInstances() const;
    QStringList allInstanceIds() const;
    int calculateColumns() const;

    DesignTokens m_tokens;
    QList<QPointer<MinecraftInstance>> m_instances;
    QPointer<MinecraftInstance> m_selected;
    QString m_activeGroup;  // empty sentinel when m_filterAll == true
    bool m_filterAll = true;
    QString m_searchQuery;
    int m_sortMode = 0;  // 0=Name, 1=LastPlayed, 2=Playtime, 3=Version
    int m_lastColumns = 0;

    bool m_selectMode = false;
    QSet<QString> m_selectedIds;
    QList<CardEntry> m_cardEntries;

    QLabel* m_title = nullptr;
    QLabel* m_countPill = nullptr;
    QWidget* m_searchFrame = nullptr;
    QLineEdit* m_searchEdit = nullptr;
    QComboBox* m_sortCombo = nullptr;
    QWidget* m_selectBtn = nullptr;
    QWidget* m_deleteTopBtn = nullptr;
    QWidget* m_newBtn = nullptr;

    QScrollArea* m_groupScroll = nullptr;
    QWidget* m_groupContainer = nullptr;
    QHBoxLayout* m_groupLayout = nullptr;

    QWidget* m_selectionBar = nullptr;
    QLabel* m_selCountLabel = nullptr;
    QWidget* m_selAllBtn = nullptr;
    QWidget* m_selClearBtn = nullptr;
    QWidget* m_selDeleteBtn = nullptr;
    QWidget* m_selDeleteAllBtn = nullptr;
    QWidget* m_selDoneBtn = nullptr;

    QScrollArea* m_gridScroll = nullptr;
    QWidget* m_gridContainer = nullptr;
    QGridLayout* m_gridLayout = nullptr;
};
