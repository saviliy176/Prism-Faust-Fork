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

#include <QStringList>

#include "ui/themes/DesignTokens.h"
#include "ui/themes/FusionTheme.h"

class FaustTheme : public FusionTheme {
   public:
    explicit FaustTheme(DesignTokens baseTokens, QStringList searchPaths = {});
    ~FaustTheme() override = default;

    void apply(bool initial) override;
    QString id() override;
    QString name() override;
    QString tooltip() override;
    bool hasStyleSheet() override;
    QString appStyleSheet() override;
    QPalette colorScheme() override;
    QColor fadeColor() override;
    double fadeAmount() override;
    LogColors logColorScheme() override;
    QStringList searchPaths() override;

    const DesignTokens& baseTokens() const { return m_baseTokens; }
    const DesignTokens& tokens() const { return m_effectiveTokens; }
    void refreshEffectiveTokens();

    static void captureSystemFontIfNeeded();
    static void applyFontOverride(const DesignTokens& tokens);

   private:
    DesignTokens m_baseTokens;
    DesignTokens m_effectiveTokens;
    QStringList m_searchPaths;
};
