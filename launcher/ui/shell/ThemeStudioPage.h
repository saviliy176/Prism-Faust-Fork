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
#include <QWidget>

#include "ui/themes/DesignTokens.h"

class QLabel;
class QScrollArea;
class QGridLayout;
class QSlider;
class QCheckBox;
class QComboBox;
class QFontComboBox;
class QSpinBox;

class ThemeStudioPage : public QWidget {
    Q_OBJECT
   public:
    explicit ThemeStudioPage(QWidget* parent = nullptr);
    ~ThemeStudioPage() override = default;

    void applyDesignTokens(const DesignTokens& tokens);

   signals:
    void openSettingsClicked();
    void toggleLegacyModeClicked();

   protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

   private:
    void rebuildThemeGrid();
    void rebuildCustomThemeGrid();
    void rebuildDynamicControls();
    void openCreateThemeDialog(const DesignTokens* editTokens = nullptr);
    void confirmDeleteCustomTheme(const QString& themeId, const QString& themeName);
    void importJsonTheme();
    void exportJsonTheme();
    void resetCustomizations();
    void pickCustomAccent(bool secondary);
    void pickWallpaper();
    void clearWallpaper();
    void commitOverrides();
    int themeColumns() const;

    DesignTokens m_tokens;
    bool m_updating = false;
    int m_lastThemeCols = 0;

    QLabel* m_title = nullptr;
    QLabel* m_activePill = nullptr;
    QScrollArea* m_scroll = nullptr;
    QWidget* m_content = nullptr;
    QGridLayout* m_themeGrid = nullptr;
    QWidget* m_customGridWidget = nullptr;
    QGridLayout* m_customGrid = nullptr;
    QWidget* m_customEmptyWidget = nullptr;

    QWidget* m_accent1Row = nullptr;
    QWidget* m_accent2Row = nullptr;
    QWidget* m_effectRow = nullptr;
    QWidget* m_playStyleRow = nullptr;
    QWidget* m_speedRow = nullptr;
    QWidget* m_densityRow = nullptr;

    QSlider* m_intensitySlider = nullptr;
    QLabel* m_intensityVal = nullptr;
    QSlider* m_dimSlider = nullptr;
    QLabel* m_dimVal = nullptr;
    QLabel* m_wallpaperLbl = nullptr;
    QSlider* m_radiusSlider = nullptr;
    QLabel* m_radiusVal = nullptr;

    QCheckBox* m_reducedMotionChk = nullptr;
    QCheckBox* m_crossfadeChk = nullptr;
    QCheckBox* m_navExpandedChk = nullptr;
    QCheckBox* m_showKeycapsChk = nullptr;

    QFontComboBox* m_fontCombo = nullptr;
    QSpinBox* m_fontSizeSpin = nullptr;

    QList<QWidget*> m_sectionPanels;
};
