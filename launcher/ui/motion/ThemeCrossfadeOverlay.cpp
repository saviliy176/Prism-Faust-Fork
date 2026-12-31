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

#include "ui/motion/ThemeCrossfadeOverlay.h"

#include <QEvent>
#include <QPainter>
#include <QTimer>
#include <QVariantAnimation>
#include <utility>

#include "ui/motion/MotionSystem.h"
#include "ui/themes/DesignTokens.h"

namespace {
constexpr int kSafetyTimeoutMs = 1500;
}  // namespace

ThemeCrossfadeOverlay::ThemeCrossfadeOverlay(QWidget* target, QPixmap snapshot)
    : QWidget(target), m_target(target), m_snapshot(std::move(snapshot))
{
    setAttribute(Qt::WA_TransparentForMouseEvents, true);
    setAttribute(Qt::WA_NoSystemBackground, true);
    setAttribute(Qt::WA_DeleteOnClose, false);
    setFocusPolicy(Qt::NoFocus);
    setAutoFillBackground(false);

    if (m_target) {
        setGeometry(m_target->rect());
        m_target->installEventFilter(this);
    }

    auto* safety = new QTimer(this);
    safety->setSingleShot(true);
    safety->setInterval(kSafetyTimeoutMs);
    m_safetyTimer = safety;
    connect(safety, &QTimer::timeout, this, [this]() {
        if (!m_started) {
            start();
        }
    });
    safety->start();

    raise();
    show();
}

void ThemeCrossfadeOverlay::play(QWidget* target, int durationMs)
{
    auto* overlay = capture(target);
    if (!overlay) {
        return;
    }

    const QPointer<ThemeCrossfadeOverlay> guarded(overlay);
    QTimer::singleShot(0, overlay, [guarded, durationMs]() {
        if (guarded) {
            guarded->start(durationMs);
        }
    });
}

ThemeCrossfadeOverlay* ThemeCrossfadeOverlay::capture(QWidget* target)
{
    if (!target || !target->isVisible() || target->width() <= 0 || target->height() <= 0) {
        return nullptr;
    }
    if (!MotionSystem::shouldAnimate() || !DesignTokens::current().themeCrossfade) {
        return nullptr;
    }

    // Dismiss any previous in-flight crossfade overlay on the same host cleanly.
    const auto existing = target->findChildren<ThemeCrossfadeOverlay*>(QString(), Qt::FindDirectChildrenOnly);
    for (auto* oldOverlay : existing) {
        oldOverlay->finishImmediately();
    }

    QPixmap snapshot = target->grab();
    if (snapshot.isNull()) {
        return nullptr;
    }

    return new ThemeCrossfadeOverlay(target, std::move(snapshot));
}

void ThemeCrossfadeOverlay::start(int durationMs)
{
    if (m_started || m_finishing) {
        return;
    }
    m_started = true;

    if (m_safetyTimer) {
        m_safetyTimer->stop();
    }

    const int ms = (durationMs >= 0) ? durationMs : MotionSystem::durationMs(MotionKind::ThemeTransition);
    if (ms <= 0 || !MotionSystem::shouldAnimate() || !m_target || !m_target->isVisible()) {
        finishImmediately();
        return;
    }

    setGeometry(m_target->rect());
    m_opacity = 1.0;
    raise();
    show();

    auto* anim = new QVariantAnimation(this);
    anim->setStartValue(1.0);
    anim->setEndValue(0.0);
    anim->setDuration(ms);
    anim->setEasingCurve(MotionSystem::transitionEasing());
    m_animation = anim;

    connect(anim, &QVariantAnimation::valueChanged, this, [this](const QVariant& value) {
        m_opacity = qBound(0.0, value.toDouble(), 1.0);
        update();
    });

    connect(anim, &QVariantAnimation::finished, this, [this]() { finishImmediately(); });

    anim->start();
}

void ThemeCrossfadeOverlay::paintEvent(QPaintEvent* /*event*/)
{
    if (m_snapshot.isNull() || m_opacity <= 0.0) {
        return;
    }
    QPainter painter(this);
    painter.setOpacity(m_opacity);
    painter.drawPixmap(0, 0, m_snapshot);
}

bool ThemeCrossfadeOverlay::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_target && event) {
        if (event->type() == QEvent::Resize || event->type() == QEvent::Hide || event->type() == QEvent::Close) {
            finishImmediately();
        }
    }
    return QWidget::eventFilter(watched, event);
}

void ThemeCrossfadeOverlay::finishImmediately()
{
    if (m_finishing) {
        return;
    }
    m_finishing = true;

    if (m_safetyTimer) {
        m_safetyTimer->stop();
    }
    if (m_animation) {
        QVariantAnimation* anim = m_animation.data();
        m_animation.clear();
        disconnect(anim, nullptr, this, nullptr);
        anim->stop();
        anim->deleteLater();
    }
    if (m_target) {
        m_target->removeEventFilter(this);
    }
    hide();
    m_snapshot = QPixmap();
    deleteLater();
}
