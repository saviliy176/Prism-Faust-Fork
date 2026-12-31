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

#include "ui/motion/MotionSystem.h"

#include <algorithm>
#include <cmath>

#include "ui/themes/DesignTokens.h"

namespace MotionSystem {

qreal speedFactor()
{
    const DesignTokens& tokens = DesignTokens::current();
    if (tokens.reducedMotion || !std::isfinite(tokens.animationSpeed) || tokens.animationSpeed <= 0.0) {
        return 0.0;
    }
    return std::clamp(tokens.animationSpeed, 0.0, 2.0);
}

bool shouldAnimate()
{
    return speedFactor() > 0.0;
}

int ambientFps()
{
    return speedFactor() > 0.0 ? 60 : 0;
}

int baseDurationMs(MotionKind kind)
{
    switch (kind) {
        case MotionKind::HoverPress:
            return 140;
        case MotionKind::Popover:
            return 180;
        case MotionKind::Toast:
            return 220;
        case MotionKind::Transition:
            return 260;
        case MotionKind::ThemeTransition:
            return 260;
    }
    return 180;
}

int durationMs(MotionKind kind)
{
    const qreal factor = speedFactor();
    if (factor <= 0.0) {
        return 0;
    }
    const double scaled = static_cast<double>(baseDurationMs(kind)) * factor;
    return std::max(1, qRound(scaled));
}

QEasingCurve easing()
{
    return QEasingCurve(QEasingCurve::OutCubic);
}

QEasingCurve transitionEasing()
{
    return QEasingCurve(QEasingCurve::OutQuart);
}

}  // namespace MotionSystem
