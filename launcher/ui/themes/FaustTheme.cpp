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
#include "FaustTheme.h"

#include <utility>

#include <QApplication>
#include <QDir>
#include <QFont>
#include <QStyleFactory>

#include "Application.h"
#include "ui/themes/HintOverrideProxyStyle.h"
#include "ui/themes/ThemeStyleSheet.h"

namespace {

bool g_systemFontCaptured = false;
QFont g_systemFont;

QColor blendLogBg(const QColor& base, const QColor& tint, double alpha)
{
    const double inv = 1.0 - alpha;
    return QColor::fromRgbF(static_cast<float>(base.redF() * inv + tint.redF() * alpha),
                            static_cast<float>(base.greenF() * inv + tint.greenF() * alpha),
                            static_cast<float>(base.blueF() * inv + tint.blueF() * alpha), 1.0f);
}

}  // namespace

FaustTheme::FaustTheme(DesignTokens baseTokens, QStringList searchPaths)
    : m_baseTokens(std::move(baseTokens)), m_effectiveTokens(m_baseTokens), m_searchPaths(std::move(searchPaths))
{}

void FaustTheme::captureSystemFontIfNeeded()
{
    if (!g_systemFontCaptured && qApp) {
        g_systemFont = QApplication::font();
        g_systemFontCaptured = true;
    }
}

void FaustTheme::applyFontOverride(const DesignTokens& tokens)
{
    if (!qApp) {
        return;
    }
    captureSystemFontIfNeeded();
    QFont target = g_systemFont;
    if (!tokens.fontFamily.isEmpty()) {
        target.setFamily(tokens.fontFamily);
    }
    if (tokens.fontSize >= 9 && tokens.fontSize <= 16) {
        target.setPointSize(tokens.fontSize);
    }
    target.setItalic(false);
    QApplication::setFont(target);
}

void FaustTheme::refreshEffectiveTokens()
{
    m_effectiveTokens = DesignTokens::withOverridesApplied(m_baseTokens);
}

void FaustTheme::apply(bool initial)
{
    Q_UNUSED(initial);
    captureSystemFontIfNeeded();
    refreshEffectiveTokens();
    DesignTokens::setCurrent(m_effectiveTokens);

    APPLICATION->setStyleSheet(QString());
    applyFontOverride(m_effectiveTokens);
    QApplication::setStyle(new HintOverrideProxyStyle(QStyleFactory::create(qtTheme())));
    QApplication::setPalette(colorScheme());
    APPLICATION->setStyleSheet(appStyleSheet());
    QDir::setSearchPaths(QStringLiteral("theme"), searchPaths());
}

QString FaustTheme::id()
{
    return m_baseTokens.id;
}

QString FaustTheme::name()
{
    return m_baseTokens.name;
}

QString FaustTheme::tooltip()
{
    return m_baseTokens.description;
}

bool FaustTheme::hasStyleSheet()
{
    return true;
}

QString FaustTheme::appStyleSheet()
{
    return ThemeStyleSheet::build(m_effectiveTokens);
}

QPalette FaustTheme::colorScheme()
{
    return m_effectiveTokens.toPalette();
}

QColor FaustTheme::fadeColor()
{
    return m_effectiveTokens.bgDeep.isValid() ? m_effectiveTokens.bgDeep : m_effectiveTokens.canvasBg;
}

double FaustTheme::fadeAmount()
{
    return 0.45;
}

LogColors FaustTheme::logColorScheme()
{
    LogColors colors;
    const DesignTokens& t = m_effectiveTokens;

    colors.foreground[MessageLevel::Launcher] = t.accent;
    colors.foreground[MessageLevel::Trace] = t.textMuted;
    colors.foreground[MessageLevel::Debug] = t.positive;
    colors.foreground[MessageLevel::Info] = t.textPrimary;
    colors.foreground[MessageLevel::Message] = t.info;
    colors.foreground[MessageLevel::Warning] = t.warning;
    colors.foreground[MessageLevel::Error] = t.danger;
    colors.foreground[MessageLevel::Fatal] = t.danger;

    colors.background[MessageLevel::Fatal] = blendLogBg(t.cardBg, t.danger, t.isDark ? 0.22 : 0.14);
    colors.background[MessageLevel::Error] = blendLogBg(t.cardBg, t.danger, t.isDark ? 0.10 : 0.07);
    colors.background[MessageLevel::Warning] = blendLogBg(t.cardBg, t.warning, t.isDark ? 0.08 : 0.06);

    return colors;
}

QStringList FaustTheme::searchPaths()
{
    return m_searchPaths;
}
