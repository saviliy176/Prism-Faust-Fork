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

#include <QEasingCurve>
#include <QtGlobal>
#include <functional>

class QWidget;

enum class MotionKind {
    HoverPress,       // 140ms
    Popover,          // 180ms
    Toast,            // 220ms
    Transition,       // 260ms
    ThemeTransition   // 260ms
};

namespace MotionSystem {
bool shouldAnimate();
int baseDurationMs(MotionKind kind);
int durationMs(MotionKind kind);
QEasingCurve easing();           // QEasingCurve::OutCubic
QEasingCurve transitionEasing(); // QEasingCurve::OutQuart
qreal speedFactor();             // 0.0 when reducedMotion, else clamped [0.0, 2.0]
int ambientFps();                // 30 when animating & speedFactor > 0, else 0
int frameIntervalMs(const QWidget* widget, int activeFps = 30, int inactiveFps = 5);
void watchWindowState(QWidget* widget, std::function<void()> changed);
}  // namespace MotionSystem
