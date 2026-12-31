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
#include <QIcon>
#include <QRectF>

class QPainter;

namespace FaustIcons {

enum class Icon {
    BrandMark,
    Play,
    Stop,
    Home,
    Library,
    Themes,
    Accounts,
    Tools,
    Settings,
    Plus,
    Search,
    Folder,
    Mods,
    Edit,
    Console,
    Copy,
    Export,
    Shortcut,
    Trash,
    Sparkles,
    Sliders,
    Image,
    Check,
    ChevronRight,
    ChevronLeft,
    ChevronDown,
    Clock,
    Calendar,
    Menu,
    Refresh,
    External,
    User,
    Layers,
    Cpu,
    Download,
    Palette,
    Star,
    Grid,
    List,
    Kill,
    News,
    Info,
    Flame,
    Shield,
    Keyboard,
    Reset
};

/// Draws a crisp DPR-aware vector icon centered inside `rect` with exact aspect fit.
void render(QPainter* painter, const QRectF& rect, Icon icon, const QColor& color, qreal strokeWidth = 1.75);

/// Draws the multi-color vibrant Faust brand mark (layered diamond prism-flame) inside `rect`.
void renderBrandMark(QPainter* painter, const QRectF& rect, const QColor& accent, const QColor& accent2);

/// Generates a crisp HiDPI QIcon (1x/2x/3x pixmaps) for menus, QToolButtons, or dialogs.
QIcon makeIcon(Icon icon, const QColor& color, int logicalSize = 20, qreal strokeWidth = 1.75);

}  // namespace FaustIcons
