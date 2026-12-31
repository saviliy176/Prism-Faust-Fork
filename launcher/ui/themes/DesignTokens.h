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

#include <QColor>
#include <QJsonObject>
#include <QPalette>
#include <QString>
#include <QtGlobal>

enum class UiDensity {
    Compact = 0,
    Cozy = 1,
    Spacious = 2
};

enum class InstanceCardMode {
    Shelf = 0,       // Horizontal/tactile workshop cartridge card
    CompactGrid = 1, // Tighter centered/framed grid tile
    List = 2         // Full-width row with icon, metadata, playtime, status dot
};

enum class AmbientEffect {
    None = 0,
    Aurora = 1,
    Voxels = 2,
    Embers = 3,
    Starfield = 4,
    Frost = 5,
    CyberGrid = 6,
    NewYear = 7
};

enum class PlayButtonStyle {
    Gradient = 0,
    Solid = 1,
    OutlineGlow = 2
};

struct DesignTokens {
    // Metadata
    QString id;              // e.g. "emerald_forge"
    QString name;            // e.g. "Emerald Forge"
    QString description;     // short tooltip
    bool isDark = true;      // true = dark vibrant ramp, false = light vibrant ramp
    QString author;          // optional for JSON themes

    // v1-compatible surfaces (kept synced for legacy widgets & QSS)
    QColor sidebarBg;        // Left/right rails, page list sidebar
    QColor canvasBg;         // Main workspace background
    QColor cardBg;           // Opaque card / panel fallback
    QColor raisedBg;         // Inputs, buttons, raised chips, keycaps
    QColor hoverBg;          // Hover tint surface
    QColor selectedBg;       // Selected card / active row surface
    QColor hairline;         // 1px subtle structural divider/border
    QColor hairlineStrong;   // 1px focus/active/hover border

    // Text roles (high-contrast legible hierarchy)
    QColor textPrimary;      // Main labels, instance titles, active controls
    QColor textSecondary;    // Subtitles, metadata, secondary labels
    QColor textMuted;        // Hints, keycaps, empty states, disabled-adjacent captions

    // Primary accent & semantic colors
    QColor accent;
    QColor accentText;       // High-contrast text/icon color drawn on solid accent fill
    QColor accentSoft;       // Subtle tinted surface

    QColor positive;         // Running / Ready / Success
    QColor warning;          // Update available / Warning
    QColor danger;           // Crashed / Broken / Destructive
    QColor info;             // Informational / synced with accent2

    // v2 Vibrant Atmosphere & Glass Surface Tokens
    QColor bgDeep;           // deepest backdrop stop (top-left / base)
    QColor bgMid;            // mid backdrop stop (bottom-right)
    QColor bgGlow1;          // primary ambient radial bloom color
    QColor bgGlow2;          // secondary ambient radial bloom color
    QColor surfaceGlass;     // translucent glass panel fill (WITH alpha)
    QColor surfaceSolid;     // opaque fallback for child dialogs / menus / inputs
    QColor surfaceHover;     // hover state fill (WITH alpha allowed)
    QColor borderGlow;       // vibrant hover/active border tint (WITH alpha allowed)
    QColor borderSubtle;     // crisp subtle glass hairline border (WITH alpha allowed)
    QColor accent2;          // secondary vibrant accent (gradient end on HeroPlayButton, ribbons, chips)

    // v2 Effects & Shell Customization
    AmbientEffect defaultEffect = AmbientEffect::Aurora;
    AmbientEffect effectMode = AmbientEffect::Aurora; // resolved from UiEffectMode ("auto" -> defaultEffect)
    int effectIntensity = 75;                         // 0..100
    PlayButtonStyle playButtonStyle = PlayButtonStyle::Gradient;
    QString backgroundImagePath;                      // empty = no custom wallpaper
    int backgroundDim = 45;                           // 0..90
    bool navExpanded = false;
    bool legacyMode = false;

    // Geometry & typography (runtime customizable via SettingsObject)
    int baseRadius = 12;                     // 0..20 (v2 default 12)
    UiDensity density = UiDensity::Cozy;
    QString fontFamily;                      // empty = system default UI font
    int fontSize = 0;                        // 0 = system default pt size (else 9..16)
    QString monoFontFamily;                  // empty = resolved default monospace

    // Motion (runtime customizable via SettingsObject)
    double animationSpeed = 1.0;             // 0.0..2.0
    bool reducedMotion = false;
    bool themeCrossfade = true;

    // Layout & signature chrome (runtime customizable via SettingsObject)
    int cardWidth = 148;                     // shelf/grid width scale (112..220)
    InstanceCardMode cardMode = InstanceCardMode::Shelf;
    bool showKeycaps = true;
    bool compactToolbar = false;
    bool accentBar = true;

    // Computed helpers (allow baseRadius up to 20 for sleek v2 curves)
    int controlRadius() const { return qBound(0, baseRadius, 18); }
    int cardRadius() const { return baseRadius == 0 ? 0 : qBound(0, baseRadius + 4, 24); }
    int panelRadius() const { return baseRadius == 0 ? 0 : qBound(0, baseRadius + 8, 28); }
    int spacingUnit() const { return density == UiDensity::Compact ? 4 : (density == UiDensity::Spacious ? 8 : 4); }
    int padSm() const { return density == UiDensity::Compact ? 4 : (density == UiDensity::Spacious ? 8 : 8); }
    int padMd() const { return density == UiDensity::Compact ? 8 : (density == UiDensity::Spacious ? 16 : 12); }
    int padLg() const { return density == UiDensity::Compact ? 12 : (density == UiDensity::Spacious ? 24 : 16); }

    QPalette toPalette() const;
    QJsonObject toJson() const;
    static DesignTokens fromJson(const QJsonObject& obj, const DesignTokens& fallback, QString* outError = nullptr);
    static DesignTokens withOverridesApplied(DesignTokens base);
    static double contrastRatio(const QColor& fg, const QColor& bg);
    static QColor bestForegroundFor(const QColor& bg,
                                    const QColor& darkCandidate = QColor(QStringLiteral("#111316")),
                                    const QColor& lightCandidate = QColor(QStringLiteral("#F5F6F8")));

    // v2 String <-> Enum Helpers
    static AmbientEffect effectFromString(const QString& s, AmbientEffect fallback = AmbientEffect::Aurora);
    static QString effectToString(AmbientEffect e);
    static QString effectDisplayName(AmbientEffect e);
    static PlayButtonStyle playButtonStyleFromString(const QString& s, PlayButtonStyle fallback = PlayButtonStyle::Gradient);
    static QString playButtonStyleToString(PlayButtonStyle s);

    // Global snapshot updated by ThemeManager on every apply (safe even before MainWindow exists).
    static const DesignTokens& current();
    static void setCurrent(const DesignTokens& tokens);
};
