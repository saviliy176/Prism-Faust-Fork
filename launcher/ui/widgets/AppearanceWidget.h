// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Prism Launcher - Minecraft Launcher
 *  Copyright (C) 2025 TheKodeToad <TheKodeToad@proton.me>
 *  Copyright (C) 2022 Tayou <git@tayou.org>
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
#include <QTextCharFormat>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QFontComboBox;
class QLabel;
class QPushButton;
class QSlider;
class QSpinBox;
class SettingsObject;
class ThemeSwatchCard;
class WorkshopPreviewWidget;

namespace Ui {
class AppearanceWidget;
}

class AppearanceWidget : public QWidget {
    Q_OBJECT

   public:
    explicit AppearanceWidget(bool simple, QWidget* parent = nullptr);
    ~AppearanceWidget() override;

   public:
    void applySettings();
    void loadSettings();
    void retranslateUi();

   private:
    void buildCustomizationStudio();
    void rebuildThemeSwatchGrid(const QString& currentThemeId);
    void updateSwatchSelection(const QString& currentThemeId);
    void updateAccentControls(const QString& accentHex);
    void loadCustomizationControls();
    void applyLiveCustomization();

    void applyIconTheme(int index);
    void applyWidgetTheme(int index);
    void applyWidgetThemeById(const QString& themeId);
    void applyCatTheme(int index);
    void loadThemeSettings();
    void importThemeFromDisk();
    void exportCurrentThemeToDisk();

    void updateConsolePreview();
    void updateCatPreview();

    Ui::AppearanceWidget* m_ui;
    QTextCharFormat m_defaultFormat;
    bool m_themesOnly = false;
    bool m_loadingControls = false;

    WorkshopPreviewWidget* m_livePreview = nullptr;
    QList<ThemeSwatchCard*> m_swatchCards;

    // Accent override controls
    QList<QPushButton*> m_accentPresetButtons;
    QPushButton* m_accentCustomButton = nullptr;
    QPushButton* m_accentResetButton = nullptr;
    QLabel* m_accentReadoutLabel = nullptr;

    // Density / Radius / Font controls
    QComboBox* m_densityCombo = nullptr;
    QSlider* m_radiusSlider = nullptr;
    QLabel* m_radiusValueLabel = nullptr;
    QFontComboBox* m_uiFontCombo = nullptr;
    QSpinBox* m_uiFontSizeSpin = nullptr;
    QPushButton* m_uiFontResetButton = nullptr;

    // Layout & motion controls
    QComboBox* m_cardModeCombo = nullptr;
    QSlider* m_cardWidthSlider = nullptr;
    QLabel* m_cardWidthValueLabel = nullptr;
    QCheckBox* m_showKeycapsCheck = nullptr;
    QCheckBox* m_compactToolbarCheck = nullptr;
    QCheckBox* m_accentBarCheck = nullptr;
    QComboBox* m_animationSpeedCombo = nullptr;
    QCheckBox* m_reducedMotionCheck = nullptr;
    QCheckBox* m_themeCrossfadeCheck = nullptr;
};
