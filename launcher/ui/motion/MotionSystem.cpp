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
#include <QApplication>
#include <QEvent>
#include <QPointer>
#include <QTimer>
#include <QWidget>
#include <utility>

#include "ui/themes/DesignTokens.h"

namespace {
class AnimationWindowObserver final : public QObject {
   public:
    AnimationWindowObserver(QWidget* widget, std::function<void()> changed)
        : QObject(widget), m_widget(widget), m_changed(std::move(changed))
    {
        widget->installEventFilter(this);
        bindWindow();
        if (qGuiApp) {
            connect(qGuiApp, &QGuiApplication::applicationStateChanged, this, [this] { schedule(); });
        }
    }

   protected:
    bool eventFilter(QObject* watched, QEvent* event) override
    {
        const auto type = event->type();
        if (watched == m_widget && (type == QEvent::ParentChange || type == QEvent::Show || type == QEvent::ShowToParent)) {
            bindWindow();
        }
        if (watched == m_widget || watched == m_window) {
            switch (type) {
                case QEvent::WindowStateChange:
                case QEvent::WindowActivate:
                case QEvent::WindowDeactivate:
                case QEvent::Show:
                case QEvent::Hide:
                case QEvent::ShowToParent:
                case QEvent::HideToParent:
                case QEvent::ParentChange:
                    schedule();
                    break;
                default:
                    break;
            }
        }
        return false;
    }

   private:
    void bindWindow()
    {
        QWidget* window = m_widget ? m_widget->window() : nullptr;
        if (window == m_window) {
            return;
        }
        if (m_window && m_window != m_widget) {
            m_window->removeEventFilter(this);
        }
        m_window = window;
        if (m_window && m_window != m_widget) {
            m_window->installEventFilter(this);
        }
    }

    void schedule()
    {
        if (m_pending) {
            return;
        }
        m_pending = true;
        QTimer::singleShot(0, this, [this] {
            m_pending = false;
            if (m_widget && m_changed) {
                m_changed();
            }
        });
    }

    QPointer<QWidget> m_widget;
    QPointer<QWidget> m_window;
    std::function<void()> m_changed;
    bool m_pending = false;
};
}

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
    return speedFactor() > 0.0 ? 30 : 0;
}

int frameIntervalMs(const QWidget* widget, int activeFps, int inactiveFps)
{
    if (!widget || !widget->isVisible()) {
        return 0;
    }
    const QWidget* window = widget->window();
    if (!window || !window->isVisible() || window->isMinimized()) {
        return 0;
    }
    const bool active = window->isActiveWindow() && QGuiApplication::applicationState() == Qt::ApplicationActive;
    const int foreground = std::clamp(activeFps, 1, 240);
    const int fps = active ? foreground : std::clamp(inactiveFps, 1, foreground);
    return (1000 + fps - 1) / fps;
}

void watchWindowState(QWidget* widget, std::function<void()> changed)
{
    if (widget) {
        new AnimationWindowObserver(widget, std::move(changed));
    }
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
