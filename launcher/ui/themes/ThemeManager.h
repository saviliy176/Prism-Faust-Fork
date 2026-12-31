// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Prism Launcher - Minecraft Launcher
 *  Copyright (C) 2024 Tayou <git@tayou.org>
 *  Copyright (C) 2024 TheKodeToad <TheKodeToad@proton.me>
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

#include <QDir>
#include <QList>
#include <QLoggingCategory>
#include <QMap>
#include <QObject>
#include <QString>
#include <QStringList>
#include <map>
#include <memory>

#include "IconTheme.h"
#include "ui/themes/CatPack.h"
#include "ui/themes/DesignTokens.h"
#include "ui/themes/ITheme.h"

inline auto themeDebugLog()
{
    return qDebug() << "[Theme]";
}
inline auto themeWarningLog()
{
    return qWarning() << "[Theme]";
}

class ThemeManager : public QObject {
    Q_OBJECT
   public:
    explicit ThemeManager(QObject* parent = nullptr);
    ~ThemeManager() override;

    QList<IconTheme*> getValidIconThemes();
    QList<ITheme*> getValidApplicationThemes();
    bool isValidIconTheme(const QString& id);
    bool isValidApplicationTheme(const QString& id);
    QDir getIconThemesFolder();
    QDir getApplicationThemesFolder();
    QDir getCatPacksFolder();
    void applyCurrentlySelectedTheme(bool initial = false);
    void setIconTheme(const QString& name);
    void setApplicationTheme(const QString& name, bool initial = false);

    /// @brief Returns the background based on selected and with events (Birthday, XMas, etc.)
    /// @param catName Optional, if you need a specific background.
    /// @return
    QString getCatPack(const QString& catName = "");
    QList<CatPack*> getValidCatPacks();

    const LogColors& getLogColors() { return m_logColors; }

    void refresh();

    // PrismForkByFaust live token & customization API
    const DesignTokens& tokens() const { return m_tokens; }
    DesignTokens baseTokensForTheme(const QString& themeId) const;
    void applyCustomizationOverrides();
    bool importThemeJson(const QString& filePath, QString* outThemeId = nullptr, QString* outError = nullptr);
    bool exportThemeJson(const QString& themeId, const QString& filePath, QString* outError = nullptr) const;
    bool isFaustTheme(const QString& themeId) const;
    bool isCustomFaustTheme(const QString& themeId) const;
    QList<DesignTokens> customFaustThemes() const;
    bool saveCustomTheme(const DesignTokens& tokens, QString* outThemeId = nullptr, QString* outError = nullptr);
    bool deleteCustomTheme(const QString& themeId, QString* outError = nullptr);

   signals:
    void themeAboutToChange(const QString& newThemeId);
    void themeApplied(const QString& themeId);
    void tokensChanged(const DesignTokens& tokens);

   private:
    std::map<QString, std::unique_ptr<ITheme>> m_themes;
    QStringList m_themeOrder;
    QMap<QString, QString> m_customThemeFiles;
    std::map<QString, IconTheme> m_icons;
    QDir m_iconThemeFolder{"iconthemes"};
    QDir m_applicationThemeFolder{"themes"};
    QDir m_catPacksFolder{"catpacks"};
    std::map<QString, std::unique_ptr<CatPack>> m_catPacks;
    QPalette m_defaultPalette;
    QString m_defaultStyle;
    QString m_currentThemeId;
    LogColors m_logColors;
    DesignTokens m_tokens;

    void initializeThemes();
    void initializeCatPacks();
    QString addTheme(std::unique_ptr<ITheme> theme);
    ITheme* getTheme(const QString& themeId) const;
    QString addIconTheme(IconTheme theme);
    QString addCatPack(std::unique_ptr<CatPack> catPack);
    void initializeIcons();
    void initializeWidgets();
    DesignTokens deriveFallbackTokens(ITheme* theme, const QPalette& palette) const;
    bool tryLoadFaustJsonTheme(const QFileInfo& jsonInfo, const QStringList& searchPaths, QString* outId = nullptr, QString* outError = nullptr);

    // On non-Mac systems, this is a no-op.
    void setTitlebarColorOnMac(WId windowId, const QColor& color);
    // This also will set the titlebar color of newly opened windows after this method is called.
    // On non-Mac systems, this is a no-op.
    void setTitlebarColorOfAllWindowsOnMac(const QColor& color);
    // On non-Mac systems, this is a no-op.
    void stopSettingNewWindowColorsOnMac();
#ifdef Q_OS_MACOS
    NSObject* m_windowTitlebarObserver = nullptr;
#endif

    static inline const QStringList s_builtinIcons{"pe_colored",  "pe_light", "pe_dark",    "pe_blue", "breeze_light",
                                                   "breeze_dark", "flat",     "flat_white", "multimc"};
};
