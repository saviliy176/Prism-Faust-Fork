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
#include <QString>

#include "ui/themes/DesignTokens.h"

namespace BuiltinThemes {

/// Returns all 13 vibrant v2 flagship themes in curated display order.
QList<DesignTokens> all();

/// Returns the default dark theme ("emerald_forge").
DesignTokens emeraldForge();

/// Returns the default light theme ("daylight_studio").
DesignTokens daylightStudio();

/// Returns the festive seasonal theme ("winter_new_year").
DesignTokens newYearMagic();

/// Legacy v1 compatibility aliases mapped onto v2 vibrant themes.
DesignTokens graphiteDark();
DesignTokens graphiteLight();
DesignTokens warmPaper();

/// Looks up a built-in theme by ID (maps legacy v1 IDs cleanly).
/// Sets *found = true only for exact canonical v2 theme IDs.
DesignTokens findById(const QString& id, bool* found = nullptr);

}  // namespace BuiltinThemes
