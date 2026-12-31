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

#include "ui/motion/GroupAnimator.h"

#include <QVariantAnimation>
#include <algorithm>
#include <cmath>

#include "ui/motion/MotionSystem.h"

GroupAnimator::GroupAnimator(QObject* parent) : QObject(parent) {}

GroupAnimator::~GroupAnimator()
{
    for (auto it = m_animations.begin(); it != m_animations.end(); ++it) {
        if (it.value()) {
            disconnect(it.value().data(), nullptr, this, nullptr);
            it.value()->stop();
        }
    }
    m_animations.clear();
    m_progress.clear();
}

void GroupAnimator::animateGroup(const QString& groupKey, bool collapsed)
{
    const qreal target = collapsed ? 0.0 : 1.0;
    qreal start = collapsed ? 1.0 : 0.0;

    if (m_progress.contains(groupKey)) {
        start = m_progress.value(groupKey);
    }

    if (auto existing = m_animations.take(groupKey)) {
        disconnect(existing.data(), nullptr, this, nullptr);
        existing->stop();
        existing->deleteLater();
    }

    const int baseMs = MotionSystem::durationMs(MotionKind::Transition);
    const qreal distance = std::abs(target - start);
    if (baseMs <= 0 || distance <= 0.001) {
        m_progress.remove(groupKey);
        emit frameUpdated(groupKey, target);
        emit finished(groupKey);
        return;
    }

    const int duration = std::max(1, qRound(static_cast<double>(baseMs) * distance));
    auto* anim = new QVariantAnimation(this);
    anim->setStartValue(start);
    anim->setEndValue(target);
    anim->setDuration(duration);
    anim->setEasingCurve(MotionSystem::easing());

    m_progress.insert(groupKey, start);
    m_animations.insert(groupKey, anim);

    connect(anim, &QVariantAnimation::valueChanged, this, [this, groupKey](const QVariant& value) {
        const qreal progress = qBound(0.0, value.toDouble(), 1.0);
        m_progress.insert(groupKey, progress);
        emit frameUpdated(groupKey, progress);
    });

    connect(anim, &QVariantAnimation::finished, this, [this, groupKey, anim, target]() {
        if (m_animations.value(groupKey) == anim) {
            m_animations.remove(groupKey);
            m_progress.remove(groupKey);
            emit frameUpdated(groupKey, target);
            emit finished(groupKey);
        }
        anim->deleteLater();
    });

    anim->start();
}

qreal GroupAnimator::expandProgress(const QString& groupKey, bool fallbackCollapsed) const
{
    const auto it = m_progress.constFind(groupKey);
    if (it != m_progress.constEnd()) {
        return it.value();
    }
    return fallbackCollapsed ? 0.0 : 1.0;
}

bool GroupAnimator::isAnimating(const QString& groupKey) const
{
    const auto it = m_animations.constFind(groupKey);
    return it != m_animations.constEnd() && !it.value().isNull();
}
