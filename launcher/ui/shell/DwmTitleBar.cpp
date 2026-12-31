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

#include "DwmTitleBar.h"

#include <QWidget>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dwmapi.h>

#ifndef DWMWA_USE_IMMERSIVE_DARK_MODE
#define DWMWA_USE_IMMERSIVE_DARK_MODE 20
#endif

#ifndef DWMWA_CAPTION_COLOR
#define DWMWA_CAPTION_COLOR 35
#endif

#ifndef DWMWA_TEXT_COLOR
#define DWMWA_TEXT_COLOR 36
#endif
#endif

namespace DwmTitleBar {

void apply(QWidget* window, const QColor& captionBg, const QColor& textColor, bool isDark)
{
#ifdef Q_OS_WIN
    if (!window || !window->testAttribute(Qt::WA_WState_Created)) {
        return;
    }

    auto hwnd = reinterpret_cast<HWND>(window->winId());
    if (!hwnd) {
        return;
    }

    const BOOL darkMode = isDark ? TRUE : FALSE;
    DwmSetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &darkMode, sizeof(darkMode));

    if (captionBg.isValid()) {
        const COLORREF bgRef = RGB(captionBg.red(), captionBg.green(), captionBg.blue());
        DwmSetWindowAttribute(hwnd, DWMWA_CAPTION_COLOR, &bgRef, sizeof(bgRef));
    }
    if (textColor.isValid()) {
        const COLORREF fgRef = RGB(textColor.red(), textColor.green(), textColor.blue());
        DwmSetWindowAttribute(hwnd, DWMWA_TEXT_COLOR, &fgRef, sizeof(fgRef));
    }
#else
    Q_UNUSED(window);
    Q_UNUSED(captionBg);
    Q_UNUSED(textColor);
    Q_UNUSED(isDark);
#endif
}

}  // namespace DwmTitleBar
