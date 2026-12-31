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

#include <QString>

#include "ui/themes/DesignTokens.h"

namespace ThemeStyleSheet {

/// Generates the complete matte, token-driven Qt stylesheet for the application.
/// Strictly adheres to UnSlop rules: zero hue gradients, zero neon glows,
/// zero italic emphasis, zero uppercase tracked labels, strict 4px spacing scale.
QString build(const DesignTokens& tokens);

}  // namespace ThemeStyleSheet
