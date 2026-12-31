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
#include "BuiltinThemes.h"

#include <algorithm>

namespace {

QColor blendRgb(const QColor& base, const QColor& overlay, double alpha)
{
    const double t = std::clamp(alpha, 0.0, 1.0);
    const double inv = 1.0 - t;
    return QColor::fromRgbF(static_cast<float>(base.redF() * inv + overlay.redF() * t),
                            static_cast<float>(base.greenF() * inv + overlay.greenF() * t),
                            static_cast<float>(base.blueF() * inv + overlay.blueF() * t), 1.0f);
}

QColor compositeOpaque(const QColor& base, const QColor& overlay)
{
    return blendRgb(base, overlay, overlay.alphaF());
}

DesignTokens makeVibrantTheme(const char* id,
                              const char* name,
                              const char* description,
                              bool isDark,
                              AmbientEffect defaultEffect,
                              const char* bgDeep,
                              const char* bgMid,
                              const char* bgGlow1,
                              const char* bgGlow2,
                              const char* surfaceGlass,
                              const char* surfaceSolid,
                              const char* surfaceHover,
                              const char* borderGlow,
                              const char* borderSubtle,
                              const char* textPrimary,
                              const char* textSecondary,
                              const char* textMuted,
                              const char* accent,
                              const char* accent2,
                              const char* accentText,
                              const char* positive,
                              const char* warning,
                              const char* danger)
{
    DesignTokens t;
    t.id = QString::fromLatin1(id);
    t.name = QString::fromUtf8(name);
    t.description = QString::fromUtf8(description);
    t.author = QStringLiteral("Faust");
    t.isDark = isDark;

    // v2 atmosphere & glass tokens
    t.bgDeep = QColor(QLatin1String(bgDeep));
    t.bgMid = QColor(QLatin1String(bgMid));
    t.bgGlow1 = QColor(QLatin1String(bgGlow1));
    t.bgGlow2 = QColor(QLatin1String(bgGlow2));
    t.surfaceGlass = QColor(QLatin1String(surfaceGlass));
    t.surfaceSolid = QColor(QLatin1String(surfaceSolid));
    t.surfaceHover = QColor(QLatin1String(surfaceHover));
    t.borderGlow = QColor(QLatin1String(borderGlow));
    t.borderSubtle = QColor(QLatin1String(borderSubtle));
    t.accent = QColor(QLatin1String(accent));
    t.accent2 = QColor(QLatin1String(accent2));
    t.accentText = QColor(QLatin1String(accentText));

    // High-contrast text hierarchy
    t.textPrimary = QColor(QLatin1String(textPrimary));
    t.textSecondary = QColor(QLatin1String(textSecondary));
    t.textMuted = QColor(QLatin1String(textMuted));

    // Semantic colors
    t.positive = QColor(QLatin1String(positive));
    t.warning = QColor(QLatin1String(warning));
    t.danger = QColor(QLatin1String(danger));
    t.info = t.accent2;

    // v2 defaults
    t.defaultEffect = defaultEffect;
    t.effectMode = defaultEffect;
    t.effectIntensity = 75;
    t.playButtonStyle = PlayButtonStyle::Gradient;
    t.baseRadius = 12;

    // v1 backward-compatibility invariants
    t.canvasBg = t.bgDeep;
    t.sidebarBg = blendRgb(t.bgDeep, t.surfaceSolid, 0.65);
    t.cardBg = t.surfaceSolid;
    t.raisedBg = blendRgb(t.surfaceSolid, t.textPrimary, isDark ? 0.08 : 0.05);
    t.hoverBg = compositeOpaque(t.surfaceSolid, t.surfaceHover);
    t.selectedBg = blendRgb(t.surfaceSolid, t.accent, isDark ? 0.20 : 0.14);
    t.hairline = compositeOpaque(t.surfaceSolid, t.borderSubtle);
    t.hairlineStrong = compositeOpaque(t.surfaceSolid, t.borderGlow);
    t.accentSoft = blendRgb(t.surfaceSolid, t.accent, isDark ? 0.18 : 0.12);

    return t;
}

}  // namespace

namespace BuiltinThemes {

DesignTokens emeraldForge()
{
    return makeVibrantTheme("emerald_forge", "Emerald Forge", "Deep emerald night with glowing voxels and cyan rim light", true,
                            AmbientEffect::Voxels, "#071110", "#0B1F1B", "#10B981", "#06B6D4", "#B80E201D", "#0E1E1B", "#CC16302B",
                            "#8010B981", "#2E6EE7B7", "#ECFDF5", "#A7F3D0", "#6B9B8E", "#10B981", "#06B6D4", "#041510", "#34D399",
                            "#FBBF24", "#FB7185");
}

DesignTokens daylightStudio()
{
    return makeVibrantTheme("daylight_studio", "Daylight Studio", "Bright sky-washed glass with cobalt blue and tangerine", false,
                            AmbientEffect::Voxels, "#EEF3FB", "#DDE8F8", "#60A5FA", "#FDBA74", "#D9FFFFFF", "#FFFFFF", "#F0F1F5FE",
                            "#992563EB", "#301E3A8A", "#0F172A", "#334155", "#64748B", "#2563EB", "#F97316", "#FFFFFF", "#16A34A",
                            "#D97706", "#DC2626");
}

DesignTokens newYearMagic()
{
    return makeVibrantTheme("winter_new_year", "New Year Magic",
                            "Midnight pine, champagne gold garland, falling snow, and festive sparks", true, AmbientEffect::NewYear,
                            "#061314", "#0D2522", "#FBBF24", "#F43F5E", "#BA0B201F", "#0B1D1C", "#D414322F", "#A6FBBF24",
                            "#38FDE68A", "#FFFBEB", "#FDE68A", "#8FB0A8", "#FBBF24", "#F43F5E", "#1A1002", "#34D399", "#FDE047",
                            "#FB7185");
}

DesignTokens graphiteDark()
{
    return findById(QStringLiteral("obsidian_electric"));
}

DesignTokens graphiteLight()
{
    return daylightStudio();
}

DesignTokens warmPaper()
{
    return daylightStudio();
}

QList<DesignTokens> all()
{
    return {
        // 1. Emerald Forge (Default)
        emeraldForge(),
        // 2. Neon Cyber
        makeVibrantTheme("neon_cyber", "Neon Cyber", "Electric cyan and magenta synthwave with perspective grid", true,
                         AmbientEffect::CyberGrid, "#09061A", "#13092B", "#00E5FF", "#FF2EA6", "#BD130D2E", "#130E2B", "#D420164A",
                         "#9900E5FF", "#38818CF8", "#F4F2FF", "#B9C2F5", "#7E7AA8", "#00E5FF", "#FF2EA6", "#060A18", "#2EFFA8", "#FFD166",
                         "#FF4D79"),
        // 3. Crimson Nether
        makeVibrantTheme("crimson_nether", "Crimson Nether", "Molten ember glow over deep obsidian-crimson backdrop", true,
                         AmbientEffect::Embers, "#140709", "#260B10", "#FF6B2B", "#E61E4D", "#BF210D12", "#1E0C10", "#D631141B",
                         "#99FF6B2B", "#38FB7185", "#FFF1F2", "#FECDD3", "#A8777E", "#FF6B2B", "#E61E4D", "#1A0804", "#4ADE80", "#FACC15",
                         "#FF4D6D"),
        // 4. Amethyst End
        makeVibrantTheme("amethyst_end", "Amethyst End", "Cosmic violet and indigo starfield over deep void", true,
                         AmbientEffect::Starfield, "#0D0618", "#1B0C33", "#A855F7", "#6366F1", "#BF190D2E", "#170C29", "#D4261445",
                         "#99A855F7", "#38C084FC", "#F5F3FF", "#DDD6FE", "#8F7EB3", "#A855F7", "#6366F1", "#FFFFFF", "#34D399", "#FBBF24",
                         "#FB7185"),
        // 5. Solar Gold
        makeVibrantTheme("solar_gold", "Solar Gold", "Warm forge gold and molten orange sparks in dark bronze", true,
                         AmbientEffect::Embers, "#140E08", "#26180B", "#F59E0B", "#F97316", "#C221170E", "#1E150C", "#D9302214",
                         "#99F59E0B", "#38FCD34D", "#FFFBEB", "#FDE68A", "#A69271", "#F59E0B", "#F97316", "#180E02", "#4ADE80", "#FDE047",
                         "#F87171"),
        // 6. Arctic Aurora
        makeVibrantTheme("arctic_aurora", "Arctic Aurora", "Polar teal and sky-blue aurora ribbons over dark ice", true,
                         AmbientEffect::Aurora, "#061019", "#0A2130", "#2DD4BF", "#38BDF8", "#BA0B1E2C", "#0B1B28", "#D1122C40",
                         "#992DD4BF", "#387DD3FC", "#F0F9FF", "#BAE6FD", "#6E95AD", "#2DD4BF", "#38BDF8", "#041418", "#4ADE80", "#FBBF24",
                         "#FB7185"),
        // 7. Sakura Drift
        makeVibrantTheme("sakura_drift", "Sakura Drift", "Blossom pink and coral frost drifting over plum night", true,
                         AmbientEffect::Frost, "#160B14", "#2B1226", "#F472B6", "#FB7185", "#BF241120", "#21101E", "#D4361930",
                         "#99F472B6", "#38F9A8D4", "#FDF2F8", "#FBCFE8", "#A87B94", "#F472B6", "#FB7185", "#1C0714", "#34D399", "#FBBF24",
                         "#F87171"),
        // 8. Ocean Prism
        makeVibrantTheme("ocean_prism", "Ocean Prism", "Abyssal sapphire and luminous aqua prism aurora", true,
                         AmbientEffect::Aurora, "#050C18", "#0A1D3A", "#22D3EE", "#3B82F6", "#BC0A172B", "#0A1628", "#D4112440",
                         "#9922D3EE", "#3860A5FA", "#ECFEFF", "#BAE6FD", "#6B8EAE", "#22D3EE", "#3B82F6", "#04131C", "#34D399", "#FBBF24",
                         "#FB7185"),
        // 9. Retro Phosphor
        makeVibrantTheme("retro_crt", "Retro Phosphor", "Arcade CRT phosphor green and amber scan grid", true,
                         AmbientEffect::CyberGrid, "#040D06", "#081C0C", "#39FF14", "#FFB000", "#C708170B", "#07150A", "#DE0E2914",
                         "#A639FF14", "#4039FF14", "#E8FFE5", "#9BFF8A", "#56994C", "#39FF14", "#FFB000", "#041204", "#39FF14", "#FFB000",
                         "#FF4B4B"),
        // 10. Daylight Studio
        daylightStudio(),
        // 11. Candy Pop
        makeVibrantTheme("candy_pop", "Candy Pop", "Airy pastel lilac and bubblegum pink daylight glass", false,
                         AmbientEffect::Frost, "#FDF2F8", "#F3E8FF", "#F472B6", "#A78BFA", "#DEFFFFFF", "#FFFFFF", "#F2FCE7F3",
                         "#99EC4899", "#309D174D", "#1F1028", "#4A2B5C", "#7E5E8F", "#EC4899", "#8B5CF6", "#FFFFFF", "#10B981", "#F59E0B",
                         "#E11D48"),
        // 12. Obsidian Electric
        makeVibrantTheme("obsidian_electric", "Obsidian Electric", "Pure stealth black with electric sky-blue glow", true,
                         AmbientEffect::Starfield, "#040406", "#0B0D14", "#60A5FA", "#E2E8F0", "#C70C0E14", "#0B0D12", "#DB151924",
                         "#8C60A5FA", "#2E94A3B8", "#F8FAFC", "#CBD5E1", "#64748B", "#60A5FA", "#A5B4FC", "#060E1F", "#34D399", "#FBBF24",
                         "#F87171"),
        // 13. New Year Magic
        newYearMagic(),
    };
}

DesignTokens findById(const QString& id, bool* found)
{
    const auto themes = all();
    for (const auto& t : themes) {
        if (t.id == id) {
            if (found) {
                *found = true;
            }
            return t;
        }
    }

    // Legacy v1 ID alias mapping
    if (found) {
        *found = false;
    }
    const QString key = id.trimmed().toLower();
    if (key == QLatin1String("graphite_dark") || key == QLatin1String("ink_slate") || key == QLatin1String("void_noir")
        || key == QLatin1String("amoled_obsidian") || key == QLatin1String("high_contrast_dark")) {
        return findById(QStringLiteral("obsidian_electric"));
    }
    if (key == QLatin1String("pine_night") || key == QLatin1String("everforest_dark")) {
        return emeraldForge();
    }
    if (key == QLatin1String("graphite_light") || key == QLatin1String("warm_paper") || key == QLatin1String("ink_daylight")
        || key == QLatin1String("gruvbox_light") || key == QLatin1String("catppuccin_latte") || key == QLatin1String("rose_pine_dawn")
        || key == QLatin1String("porcelain")) {
        return daylightStudio();
    }
    if (key == QLatin1String("dusk_indigo") || key == QLatin1String("nordic_blue") || key == QLatin1String("royal_plum")
        || key == QLatin1String("catppuccin_mocha")) {
        return findById(QStringLiteral("amethyst_end"));
    }
    if (key == QLatin1String("terracotta") || key == QLatin1String("ember_slate") || key == QLatin1String("copper_rust")) {
        return findById(QStringLiteral("crimson_nether"));
    }
    if (key == QLatin1String("amber_draft") || key == QLatin1String("honey_workshop") || key == QLatin1String("warm_espresso")
        || key == QLatin1String("gruvbox_dark")) {
        return findById(QStringLiteral("solar_gold"));
    }
    if (key == QLatin1String("sakura_mist") || key == QLatin1String("rose_pine_moon")) {
        return findById(QStringLiteral("sakura_drift"));
    }
    if (key == QLatin1String("cyan_grid") || key == QLatin1String("ocean_teal") || key == QLatin1String("nord_frost")) {
        return findById(QStringLiteral("arctic_aurora"));
    }
    if (key == QLatin1String("new_year") || key == QLatin1String("winter")) {
        return newYearMagic();
    }

    return emeraldForge();
}

}  // namespace BuiltinThemes
