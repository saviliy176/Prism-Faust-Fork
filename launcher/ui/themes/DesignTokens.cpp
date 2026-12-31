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
#include "DesignTokens.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "Application.h"
#include "settings/SettingsObject.h"
#include "ui/themes/BuiltinThemes.h"

namespace {

double linearizeChannel(double c)
{
    if (c <= 0.04045) {
        return c / 12.92;
    }
    return std::pow((c + 0.055) / 1.055, 2.4);
}

double relativeLuminance(const QColor& color)
{
    const double r = linearizeChannel(color.redF());
    const double g = linearizeChannel(color.greenF());
    const double b = linearizeChannel(color.blueF());
    return 0.2126 * r + 0.7152 * g + 0.0722 * b;
}

QColor blendColors(const QColor& base, const QColor& overlay, double alpha)
{
    const double clamped = std::clamp(alpha, 0.0, 1.0);
    const double inv = 1.0 - clamped;
    return QColor::fromRgbF(static_cast<float>(base.redF() * inv + overlay.redF() * clamped),
                            static_cast<float>(base.greenF() * inv + overlay.greenF() * clamped),
                            static_cast<float>(base.blueF() * inv + overlay.blueF() * clamped), 1.0f);
}

QColor compositeOver(const QColor& base, const QColor& overlay)
{
    return blendColors(base, overlay, overlay.alphaF());
}

QColor withAlphaFrom(const QColor& rgbSource, const QColor& alphaSource)
{
    QColor out = rgbSource;
    out.setAlpha(alphaSource.alpha());
    return out;
}

QColor readColorKey(const QJsonObject& obj, const QString& key, const QColor& fallback, bool* anyInvalid)
{
    if (!obj.contains(key)) {
        return fallback;
    }
    const QJsonValue val = obj.value(key);
    if (!val.isString()) {
        if (anyInvalid) {
            *anyInvalid = true;
        }
        return fallback;
    }
    const QColor parsed(val.toString().trimmed());
    if (!parsed.isValid()) {
        if (anyInvalid) {
            *anyInvalid = true;
        }
        return fallback;
    }
    return parsed;
}

QString toHex(const QColor& c)
{
    return (c.alpha() < 255 ? c.name(QColor::HexArgb) : c.name(QColor::HexRgb)).toUpper();
}

DesignTokens& currentStorage()
{
    static DesignTokens s_current = BuiltinThemes::emeraldForge();
    return s_current;
}

}  // namespace

double DesignTokens::contrastRatio(const QColor& fg, const QColor& bg)
{
    const double l1 = relativeLuminance(fg);
    const double l2 = relativeLuminance(bg);
    const double lighter = std::max(l1, l2);
    const double darker = std::min(l1, l2);
    return (lighter + 0.05) / (darker + 0.05);
}

QColor DesignTokens::bestForegroundFor(const QColor& bg, const QColor& darkCandidate, const QColor& lightCandidate)
{
    const double darkRatio = contrastRatio(darkCandidate, bg);
    const double lightRatio = contrastRatio(lightCandidate, bg);
    return darkRatio >= lightRatio ? darkCandidate : lightCandidate;
}

AmbientEffect DesignTokens::effectFromString(const QString& s, AmbientEffect fallback)
{
    const QString key = s.trimmed().toLower();
    if (key == QLatin1String("none")) {
        return AmbientEffect::None;
    }
    if (key == QLatin1String("aurora")) {
        return AmbientEffect::Aurora;
    }
    if (key == QLatin1String("voxels")) {
        return AmbientEffect::Voxels;
    }
    if (key == QLatin1String("embers")) {
        return AmbientEffect::Embers;
    }
    if (key == QLatin1String("starfield")) {
        return AmbientEffect::Starfield;
    }
    if (key == QLatin1String("frost")) {
        return AmbientEffect::Frost;
    }
    if (key == QLatin1String("cyber_grid") || key == QLatin1String("cybergrid")) {
        return AmbientEffect::CyberGrid;
    }
    if (key == QLatin1String("new_year") || key == QLatin1String("newyear") || key == QLatin1String("winter")
        || key == QLatin1String("holiday")) {
        return AmbientEffect::NewYear;
    }
    return fallback;
}

QString DesignTokens::effectToString(AmbientEffect e)
{
    switch (e) {
        case AmbientEffect::None:
            return QStringLiteral("none");
        case AmbientEffect::Aurora:
            return QStringLiteral("aurora");
        case AmbientEffect::Voxels:
            return QStringLiteral("voxels");
        case AmbientEffect::Embers:
            return QStringLiteral("embers");
        case AmbientEffect::Starfield:
            return QStringLiteral("starfield");
        case AmbientEffect::Frost:
            return QStringLiteral("frost");
        case AmbientEffect::CyberGrid:
            return QStringLiteral("cyber_grid");
        case AmbientEffect::NewYear:
            return QStringLiteral("new_year");
    }
    return QStringLiteral("aurora");
}

QString DesignTokens::effectDisplayName(AmbientEffect e)
{
    switch (e) {
        case AmbientEffect::None:
            return QStringLiteral("None");
        case AmbientEffect::Aurora:
            return QStringLiteral("Aurora");
        case AmbientEffect::Voxels:
            return QStringLiteral("Voxels");
        case AmbientEffect::Embers:
            return QStringLiteral("Embers");
        case AmbientEffect::Starfield:
            return QStringLiteral("Starfield");
        case AmbientEffect::Frost:
            return QStringLiteral("Frost");
        case AmbientEffect::CyberGrid:
            return QStringLiteral("Cyber Grid");
        case AmbientEffect::NewYear:
            return QStringLiteral("New Year");
    }
    return QStringLiteral("Aurora");
}

PlayButtonStyle DesignTokens::playButtonStyleFromString(const QString& s, PlayButtonStyle fallback)
{
    const QString key = s.trimmed().toLower();
    if (key == QLatin1String("gradient")) {
        return PlayButtonStyle::Gradient;
    }
    if (key == QLatin1String("solid")) {
        return PlayButtonStyle::Solid;
    }
    if (key == QLatin1String("outline_glow") || key == QLatin1String("outlineglow") || key == QLatin1String("outline")) {
        return PlayButtonStyle::OutlineGlow;
    }
    return fallback;
}

QString DesignTokens::playButtonStyleToString(PlayButtonStyle s)
{
    switch (s) {
        case PlayButtonStyle::Gradient:
            return QStringLiteral("gradient");
        case PlayButtonStyle::Solid:
            return QStringLiteral("solid");
        case PlayButtonStyle::OutlineGlow:
            return QStringLiteral("outline_glow");
    }
    return QStringLiteral("gradient");
}

QPalette DesignTokens::toPalette() const
{
    QPalette pal;

    const QColor solidBg = bgDeep.isValid() ? bgDeep : canvasBg;
    const QColor solidCard = surfaceSolid.isValid() ? surfaceSolid : cardBg;
    const QColor solidRaised = raisedBg.isValid() ? raisedBg : blendColors(solidCard, textPrimary, isDark ? 0.08 : 0.05);
    const QColor solidHairline = compositeOver(solidCard, hairline);
    const QColor solidHairlineStrong = compositeOver(solidCard, hairlineStrong);
    const QColor safeAccentText = accentText.isValid() && contrastRatio(accentText, accent) >= 4.5
                                      ? accentText
                                      : bestForegroundFor(accent, QColor(QStringLiteral("#060A14")), QColor(QStringLiteral("#FFFFFF")));

    pal.setColor(QPalette::Window, solidBg);
    pal.setColor(QPalette::WindowText, textPrimary);
    pal.setColor(QPalette::Base, solidCard);
    pal.setColor(QPalette::AlternateBase, solidRaised);
    pal.setColor(QPalette::ToolTipBase, solidRaised);
    pal.setColor(QPalette::ToolTipText, textPrimary);
    pal.setColor(QPalette::Text, textPrimary);
    pal.setColor(QPalette::PlaceholderText, textMuted);
    pal.setColor(QPalette::Button, solidRaised);
    pal.setColor(QPalette::ButtonText, textPrimary);
    pal.setColor(QPalette::BrightText, danger);
    pal.setColor(QPalette::Link, accent);
    pal.setColor(QPalette::LinkVisited, accent2.isValid() ? accent2 : blendColors(accent, textSecondary, 0.25));
    pal.setColor(QPalette::Highlight, accent);
    pal.setColor(QPalette::HighlightedText, safeAccentText);

    pal.setColor(QPalette::Light, solidHairlineStrong);
    pal.setColor(QPalette::Midlight, hoverBg);
    pal.setColor(QPalette::Mid, solidHairline);
    pal.setColor(QPalette::Dark, sidebarBg);
    pal.setColor(QPalette::Shadow, isDark ? QColor(0, 0, 0) : blendColors(solidBg, textPrimary, 0.18));

    // Keep Inactive crisp (no muddy Windows dim shift)
    for (QPalette::ColorRole role : { QPalette::Window, QPalette::WindowText, QPalette::Base, QPalette::AlternateBase,
                                      QPalette::ToolTipBase, QPalette::ToolTipText, QPalette::Text, QPalette::PlaceholderText,
                                      QPalette::Button, QPalette::ButtonText, QPalette::Link, QPalette::LinkVisited, QPalette::Light,
                                      QPalette::Midlight, QPalette::Mid, QPalette::Dark, QPalette::Shadow }) {
        pal.setColor(QPalette::Inactive, role, pal.color(QPalette::Active, role));
    }
    pal.setColor(QPalette::Inactive, QPalette::Highlight, selectedBg);
    pal.setColor(QPalette::Inactive, QPalette::HighlightedText, textPrimary);

    // Muted disabled group
    const QColor disabledText = blendColors(solidBg, textMuted, 0.72);
    const QColor disabledSurface = blendColors(solidBg, solidRaised, 0.55);
    pal.setColor(QPalette::Disabled, QPalette::Window, solidBg);
    pal.setColor(QPalette::Disabled, QPalette::WindowText, disabledText);
    pal.setColor(QPalette::Disabled, QPalette::Base, blendColors(solidBg, solidCard, 0.6));
    pal.setColor(QPalette::Disabled, QPalette::AlternateBase, disabledSurface);
    pal.setColor(QPalette::Disabled, QPalette::Text, disabledText);
    pal.setColor(QPalette::Disabled, QPalette::PlaceholderText, disabledText);
    pal.setColor(QPalette::Disabled, QPalette::Button, disabledSurface);
    pal.setColor(QPalette::Disabled, QPalette::ButtonText, disabledText);
    pal.setColor(QPalette::Disabled, QPalette::Highlight, selectedBg);
    pal.setColor(QPalette::Disabled, QPalette::HighlightedText, disabledText);
    pal.setColor(QPalette::Disabled, QPalette::Link, disabledText);

    return pal;
}

QJsonObject DesignTokens::toJson() const
{
    QJsonObject colors;
    // v1 keys
    colors.insert(QStringLiteral("sidebarBg"), toHex(sidebarBg));
    colors.insert(QStringLiteral("canvasBg"), toHex(canvasBg));
    colors.insert(QStringLiteral("cardBg"), toHex(cardBg));
    colors.insert(QStringLiteral("raisedBg"), toHex(raisedBg));
    colors.insert(QStringLiteral("hoverBg"), toHex(hoverBg));
    colors.insert(QStringLiteral("selectedBg"), toHex(selectedBg));
    colors.insert(QStringLiteral("hairline"), toHex(hairline));
    colors.insert(QStringLiteral("hairlineStrong"), toHex(hairlineStrong));
    colors.insert(QStringLiteral("textPrimary"), toHex(textPrimary));
    colors.insert(QStringLiteral("textSecondary"), toHex(textSecondary));
    colors.insert(QStringLiteral("textMuted"), toHex(textMuted));
    colors.insert(QStringLiteral("accent"), toHex(accent));
    colors.insert(QStringLiteral("accentText"), toHex(accentText));
    colors.insert(QStringLiteral("accentSoft"), toHex(accentSoft));
    colors.insert(QStringLiteral("positive"), toHex(positive));
    colors.insert(QStringLiteral("warning"), toHex(warning));
    colors.insert(QStringLiteral("danger"), toHex(danger));
    colors.insert(QStringLiteral("info"), toHex(info));

    // v2 atmosphere & glass keys
    colors.insert(QStringLiteral("bgDeep"), toHex(bgDeep));
    colors.insert(QStringLiteral("bgMid"), toHex(bgMid));
    colors.insert(QStringLiteral("bgGlow1"), toHex(bgGlow1));
    colors.insert(QStringLiteral("bgGlow2"), toHex(bgGlow2));
    colors.insert(QStringLiteral("surfaceGlass"), toHex(surfaceGlass));
    colors.insert(QStringLiteral("surfaceSolid"), toHex(surfaceSolid));
    colors.insert(QStringLiteral("surfaceHover"), toHex(surfaceHover));
    colors.insert(QStringLiteral("borderGlow"), toHex(borderGlow));
    colors.insert(QStringLiteral("borderSubtle"), toHex(borderSubtle));
    colors.insert(QStringLiteral("accent2"), toHex(accent2));

    QJsonObject root;
    root.insert(QStringLiteral("schema"), QStringLiteral("faust-v2"));
    root.insert(QStringLiteral("id"), id);
    root.insert(QStringLiteral("name"), name);
    root.insert(QStringLiteral("description"), description);
    root.insert(QStringLiteral("author"), author);
    root.insert(QStringLiteral("isDark"), isDark);
    root.insert(QStringLiteral("defaultEffect"), effectToString(defaultEffect));
    if (!backgroundImagePath.isEmpty()) {
        root.insert(QStringLiteral("backgroundImagePath"), backgroundImagePath);
    }
    root.insert(QStringLiteral("backgroundDim"), qBound(0, backgroundDim, 90));
    root.insert(QStringLiteral("effectIntensity"), qBound(0, effectIntensity, 100));
    root.insert(QStringLiteral("playButtonStyle"), playButtonStyleToString(playButtonStyle));
    root.insert(QStringLiteral("baseRadius"), qBound(0, baseRadius, 20));
    root.insert(QStringLiteral("colors"), colors);
    return root;
}

DesignTokens DesignTokens::fromJson(const QJsonObject& obj, const DesignTokens& fallback, QString* outError)
{
    if (obj.contains(QStringLiteral("schema"))) {
        const QString schema = obj.value(QStringLiteral("schema")).toString();
        if (schema != QLatin1String("faust-v2") && schema != QLatin1String("faust-v1")) {
            if (outError) {
                *outError = QStringLiteral("Unsupported theme schema '%1' (expected 'faust-v2' or 'faust-v1').").arg(schema);
            }
            return fallback;
        }
    }

    DesignTokens t = fallback;
    t.isDark = obj.value(QStringLiteral("isDark")).toBool(fallback.isDark);
    t.id = obj.value(QStringLiteral("id")).toString(fallback.id).trimmed();
    t.name = obj.value(QStringLiteral("name")).toString(fallback.name).trimmed();
    t.description = obj.value(QStringLiteral("description")).toString(fallback.description).trimmed();
    t.author = obj.value(QStringLiteral("author")).toString(fallback.author).trimmed();

    if (t.id.isEmpty()) {
        t.id = fallback.id;
    }
    if (t.name.isEmpty()) {
        t.name = t.id;
    }

    if (obj.contains(QStringLiteral("defaultEffect"))) {
        t.defaultEffect = effectFromString(obj.value(QStringLiteral("defaultEffect")).toString(), fallback.defaultEffect);
        t.effectMode = t.defaultEffect;
    }

    if (obj.contains(QStringLiteral("backgroundImagePath")) && obj.value(QStringLiteral("backgroundImagePath")).isString()) {
        t.backgroundImagePath = obj.value(QStringLiteral("backgroundImagePath")).toString().trimmed();
    }
    if (obj.contains(QStringLiteral("backgroundDim")) && obj.value(QStringLiteral("backgroundDim")).isDouble()) {
        t.backgroundDim = qBound(0, obj.value(QStringLiteral("backgroundDim")).toInt(fallback.backgroundDim), 90);
    }
    if (obj.contains(QStringLiteral("effectIntensity")) && obj.value(QStringLiteral("effectIntensity")).isDouble()) {
        t.effectIntensity = qBound(0, obj.value(QStringLiteral("effectIntensity")).toInt(fallback.effectIntensity), 100);
    }
    if (obj.contains(QStringLiteral("playButtonStyle")) && obj.value(QStringLiteral("playButtonStyle")).isString()) {
        t.playButtonStyle =
            playButtonStyleFromString(obj.value(QStringLiteral("playButtonStyle")).toString(), fallback.playButtonStyle);
    }
    if (obj.contains(QStringLiteral("baseRadius")) && obj.value(QStringLiteral("baseRadius")).isDouble()) {
        t.baseRadius = qBound(0, obj.value(QStringLiteral("baseRadius")).toInt(fallback.baseRadius), 20);
    }

    if (!obj.contains(QStringLiteral("colors")) || !obj.value(QStringLiteral("colors")).isObject()) {
        if (outError) {
            *outError = QStringLiteral("Theme JSON is missing a 'colors' object.");
        }
        return fallback;
    }

    const QJsonObject colors = obj.value(QStringLiteral("colors")).toObject();
    bool anyInvalid = false;

    // v1 base keys
    t.sidebarBg = readColorKey(colors, QStringLiteral("sidebarBg"), fallback.sidebarBg, &anyInvalid);
    t.canvasBg = readColorKey(colors, QStringLiteral("canvasBg"), fallback.canvasBg, &anyInvalid);
    t.cardBg = readColorKey(colors, QStringLiteral("cardBg"), fallback.cardBg, &anyInvalid);
    t.raisedBg = readColorKey(colors, QStringLiteral("raisedBg"), fallback.raisedBg, &anyInvalid);
    t.hoverBg = readColorKey(colors, QStringLiteral("hoverBg"), fallback.hoverBg, &anyInvalid);
    t.selectedBg = readColorKey(colors, QStringLiteral("selectedBg"), fallback.selectedBg, &anyInvalid);
    t.hairline = readColorKey(colors, QStringLiteral("hairline"), fallback.hairline, &anyInvalid);
    t.hairlineStrong = readColorKey(colors, QStringLiteral("hairlineStrong"), fallback.hairlineStrong, &anyInvalid);
    t.textPrimary = readColorKey(colors, QStringLiteral("textPrimary"), fallback.textPrimary, &anyInvalid);
    t.textSecondary = readColorKey(colors, QStringLiteral("textSecondary"), fallback.textSecondary, &anyInvalid);
    t.textMuted = readColorKey(colors, QStringLiteral("textMuted"), fallback.textMuted, &anyInvalid);
    t.accent = readColorKey(colors, QStringLiteral("accent"), fallback.accent, &anyInvalid);
    t.positive = readColorKey(colors, QStringLiteral("positive"), fallback.positive, &anyInvalid);
    t.warning = readColorKey(colors, QStringLiteral("warning"), fallback.warning, &anyInvalid);
    t.danger = readColorKey(colors, QStringLiteral("danger"), fallback.danger, &anyInvalid);
    t.info = readColorKey(colors, QStringLiteral("info"), fallback.info, &anyInvalid);

    // v2 keys — smoothly derive missing ones when loading a faust-v1 file
    t.bgDeep = readColorKey(colors, QStringLiteral("bgDeep"), t.canvasBg, &anyInvalid);
    t.bgMid = readColorKey(colors, QStringLiteral("bgMid"), blendColors(t.bgDeep, t.accent, t.isDark ? 0.14 : 0.10), &anyInvalid);
    t.surfaceSolid = readColorKey(colors, QStringLiteral("surfaceSolid"), t.cardBg, &anyInvalid);

    QColor defaultGlass = t.surfaceSolid;
    defaultGlass.setAlpha(t.isDark ? 192 : 220);
    t.surfaceGlass = readColorKey(colors, QStringLiteral("surfaceGlass"), defaultGlass, &anyInvalid);

    QColor defaultHoverGlass = t.hoverBg;
    defaultHoverGlass.setAlpha(t.isDark ? 212 : 238);
    t.surfaceHover = readColorKey(colors, QStringLiteral("surfaceHover"), defaultHoverGlass, &anyInvalid);

    t.accent2 = readColorKey(colors, QStringLiteral("accent2"),
                             colors.contains(QStringLiteral("info")) ? t.info : fallback.accent2, &anyInvalid);
    t.bgGlow1 = readColorKey(colors, QStringLiteral("bgGlow1"), t.accent, &anyInvalid);
    t.bgGlow2 = readColorKey(colors, QStringLiteral("bgGlow2"), t.accent2, &anyInvalid);

    QColor defaultBorderGlow = t.accent;
    defaultBorderGlow.setAlpha(153);
    t.borderGlow = readColorKey(colors, QStringLiteral("borderGlow"), defaultBorderGlow, &anyInvalid);

    QColor defaultBorderSubtle = t.isDark ? t.textPrimary : t.hairlineStrong;
    defaultBorderSubtle.setAlpha(t.isDark ? 48 : 72);
    t.borderSubtle = readColorKey(colors, QStringLiteral("borderSubtle"), defaultBorderSubtle, &anyInvalid);

    // Sync v1 aliases if a pure faust-v2 file omitted v1 keys
    if (!colors.contains(QStringLiteral("canvasBg"))) {
        t.canvasBg = t.bgDeep;
    }
    if (!colors.contains(QStringLiteral("cardBg"))) {
        t.cardBg = t.surfaceSolid;
    }
    if (!colors.contains(QStringLiteral("sidebarBg"))) {
        t.sidebarBg = blendColors(t.bgDeep, t.surfaceSolid, 0.65);
    }
    if (!colors.contains(QStringLiteral("raisedBg"))) {
        t.raisedBg = blendColors(t.surfaceSolid, t.textPrimary, t.isDark ? 0.08 : 0.05);
    }
    if (!colors.contains(QStringLiteral("hoverBg"))) {
        t.hoverBg = compositeOver(t.surfaceSolid, t.surfaceHover);
    }
    if (!colors.contains(QStringLiteral("selectedBg"))) {
        t.selectedBg = blendColors(t.surfaceSolid, t.accent, t.isDark ? 0.20 : 0.14);
    }
    if (!colors.contains(QStringLiteral("hairline"))) {
        t.hairline = compositeOver(t.surfaceSolid, t.borderSubtle);
    }
    if (!colors.contains(QStringLiteral("hairlineStrong"))) {
        t.hairlineStrong = compositeOver(t.surfaceSolid, t.borderGlow);
    }
    if (!colors.contains(QStringLiteral("info"))) {
        t.info = t.accent2;
    }

    const bool hasAccentText = colors.contains(QStringLiteral("accentText"));
    t.accentText = readColorKey(colors, QStringLiteral("accentText"), fallback.accentText, &anyInvalid);
    if (!hasAccentText || contrastRatio(t.accentText, t.accent) < 4.5) {
        t.accentText = bestForegroundFor(t.accent, QColor(QStringLiteral("#060A14")), QColor(QStringLiteral("#FFFFFF")));
    }

    const bool hasAccentSoft = colors.contains(QStringLiteral("accentSoft"));
    t.accentSoft = readColorKey(colors, QStringLiteral("accentSoft"), fallback.accentSoft, &anyInvalid);
    if (!hasAccentSoft) {
        t.accentSoft = blendColors(t.surfaceSolid, t.accent, t.isDark ? 0.18 : 0.12);
    }

    if (anyInvalid && outError) {
        *outError = QStringLiteral("One or more color entries were invalid and fell back to defaults.");
    }

    return t;
}

DesignTokens DesignTokens::withOverridesApplied(DesignTokens base)
{
    if (!APPLICATION || !APPLICATION->settings()) {
        return base;
    }

    SettingsObject* settings = APPLICATION->settings();

    // Primary accent override
    const QString accentHex = settings->get(QStringLiteral("UiAccentOverride")).toString().trimmed();
    if (!accentHex.isEmpty()) {
        const QColor overrideAccent(accentHex);
        if (overrideAccent.isValid()) {
            base.accent = overrideAccent;
            base.bgGlow1 = overrideAccent;
            base.borderGlow = withAlphaFrom(overrideAccent, base.borderGlow);
            base.hairlineStrong = compositeOver(base.surfaceSolid, base.borderGlow);
            base.accentText = bestForegroundFor(overrideAccent, QColor(QStringLiteral("#060A14")), QColor(QStringLiteral("#FFFFFF")));
            base.accentSoft = blendColors(base.surfaceSolid, overrideAccent, base.isDark ? 0.18 : 0.13);
            base.selectedBg = blendColors(base.surfaceSolid, overrideAccent, base.isDark ? 0.20 : 0.14);
        }
    }

    // Secondary accent override (v2)
    const QString accent2Hex = settings->get(QStringLiteral("UiAccent2Override")).toString().trimmed();
    if (!accent2Hex.isEmpty()) {
        const QColor overrideAccent2(accent2Hex);
        if (overrideAccent2.isValid()) {
            base.accent2 = overrideAccent2;
            base.bgGlow2 = overrideAccent2;
            base.info = overrideAccent2;
        }
    }

    // Ambient effect overrides (v2)
    const QString effectStr = settings->get(QStringLiteral("UiEffectMode")).toString().trimmed().toLower();
    if (effectStr.isEmpty() || effectStr == QLatin1String("auto")) {
        base.effectMode = base.defaultEffect;
    } else {
        base.effectMode = effectFromString(effectStr, base.defaultEffect);
    }

    bool ok = false;
    const int intensityVal = settings->get(QStringLiteral("UiEffectIntensity")).toInt(&ok);
    base.effectIntensity = ok ? qBound(0, intensityVal, 100) : 75;

    // Play button style (v2)
    const QString playStyleStr = settings->get(QStringLiteral("UiPlayButtonStyle")).toString();
    base.playButtonStyle = playButtonStyleFromString(playStyleStr, PlayButtonStyle::Gradient);

    // Optional custom wallpaper & dim (v2): preserve theme's own wallpaper when global override is empty
    const QString wallpaperOverride = settings->get(QStringLiteral("UiBackgroundImage")).toString().trimmed();
    if (!wallpaperOverride.isEmpty()) {
        base.backgroundImagePath = wallpaperOverride;
    }
    const int dimVal = settings->get(QStringLiteral("UiBackgroundDim")).toInt(&ok);
    base.backgroundDim = ok ? qBound(0, dimVal, 90) : 45;

    // Shell toggles (v2)
    base.navExpanded = settings->get(QStringLiteral("UiNavExpanded")).toBool();
    base.legacyMode = settings->get(QStringLiteral("UiLegacyMode")).toBool();

    // Density
    const QString densityStr = settings->get(QStringLiteral("UiDensity")).toString().trimmed().toLower();
    if (densityStr == QLatin1String("compact")) {
        base.density = UiDensity::Compact;
    } else if (densityStr == QLatin1String("spacious")) {
        base.density = UiDensity::Spacious;
    } else {
        base.density = UiDensity::Cozy;
    }

    // Corner radius (v2 range 0..20, default 12)
    const int radiusVal = settings->get(QStringLiteral("UiCornerRadius")).toInt(&ok);
    base.baseRadius = ok ? qBound(0, radiusVal, 20) : 12;

    // UI Font
    base.fontFamily = settings->get(QStringLiteral("UiFontFamily")).toString().trimmed();
    const int sizeVal = settings->get(QStringLiteral("UiFontSize")).toInt(&ok);
    if (ok && sizeVal > 0) {
        base.fontSize = qBound(9, sizeVal, 16);
    } else {
        base.fontSize = 0;
    }

    // Monospace font (reuse ConsoleFont if configured)
    base.monoFontFamily = settings->get(QStringLiteral("ConsoleFont")).toString().trimmed();

    // Motion
    const double speedVal = settings->get(QStringLiteral("UiAnimationSpeed")).toDouble(&ok);
    base.animationSpeed = ok ? qBound(0.0, speedVal, 2.0) : 1.0;
    base.reducedMotion = settings->get(QStringLiteral("UiReducedMotion")).toBool();
    base.themeCrossfade = settings->get(QStringLiteral("UiThemeCrossfade")).toBool();

    // Layout & chrome
    const QString modeStr = settings->get(QStringLiteral("UiCardMode")).toString().trimmed().toLower();
    if (modeStr == QLatin1String("compact_grid")) {
        base.cardMode = InstanceCardMode::CompactGrid;
    } else if (modeStr == QLatin1String("list")) {
        base.cardMode = InstanceCardMode::List;
    } else {
        base.cardMode = InstanceCardMode::Shelf;
    }

    const int widthVal = settings->get(QStringLiteral("UiCardWidth")).toInt(&ok);
    if (ok) {
        const int clamped = qBound(112, widthVal, 220);
        base.cardWidth = ((clamped + 2) / 4) * 4;
    } else {
        base.cardWidth = 148;
    }

    base.showKeycaps = settings->get(QStringLiteral("UiShowKeycaps")).toBool();
    base.compactToolbar = settings->get(QStringLiteral("UiCompactToolbar")).toBool();
    base.accentBar = settings->get(QStringLiteral("UiAccentBar")).toBool();

    return base;
}

const DesignTokens& DesignTokens::current()
{
    return currentStorage();
}

void DesignTokens::setCurrent(const DesignTokens& tokens)
{
    currentStorage() = tokens;
}
