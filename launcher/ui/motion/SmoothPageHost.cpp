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

#include "ui/motion/SmoothPageHost.h"

#include <QLayout>
#include <QPainter>
#include <QResizeEvent>
#include <QVariantAnimation>
#include <QtMath>
#include <cmath>

#include "ui/motion/MotionSystem.h"

namespace {
constexpr qreal kSlideDistancePx = 42.0;
}  // namespace

SmoothPageHost::SmoothPageHost(QWidget* parent) : QWidget(parent)
{
    setAutoFillBackground(false);
}

int SmoothPageHost::addPage(QWidget* page)
{
    if (!page) {
        return -1;
    }
    page->setParent(this);
    page->setAutoFillBackground(false);
    page->setGeometry(rect());
    const int idx = static_cast<int>(m_pages.size());
    m_pages.append(page);

    if (m_currentIndex < 0) {
        m_currentIndex = idx;
        page->show();
    } else {
        page->hide();
    }
    return idx;
}

QWidget* SmoothPageHost::currentPage() const
{
    if (m_currentIndex < 0 || m_currentIndex >= m_pages.size()) {
        return nullptr;
    }
    return m_pages.at(m_currentIndex).data();
}

QPixmap SmoothPageHost::captureTransparent(QWidget* page) const
{
    if (!page || width() <= 0 || height() <= 0) {
        return QPixmap();
    }
    const qreal dpr = devicePixelRatioF();
    QPixmap pix(qMax(1, qCeil(static_cast<qreal>(width()) * dpr)), qMax(1, qCeil(static_cast<qreal>(height()) * dpr)));
    pix.setDevicePixelRatio(dpr);
    pix.fill(Qt::transparent);

    const bool wasVisible = page->isVisible();
    page->setGeometry(rect());
    if (!wasVisible) {
        page->setAttribute(Qt::WA_DontShowOnScreen, true);
        page->show();
    }
    if (page->layout()) {
        page->layout()->activate();
    }
    page->render(&pix, QPoint(0, 0), rect(), QWidget::DrawChildren);
    if (!wasVisible) {
        page->hide();
        page->setAttribute(Qt::WA_DontShowOnScreen, false);
    }
    return pix;
}

void SmoothPageHost::setCurrentIndex(int index, bool animate)
{
    if (index < 0 || index >= m_pages.size()) {
        return;
    }
    if (index == m_currentIndex && !m_anim) {
        return;
    }

    if (m_anim) {
        finishTransition();
    }

    if (index == m_currentIndex) {
        return;
    }

    const int duration = animate ? MotionSystem::durationMs(MotionKind::Transition) : 0;
    const bool canAnimate = animate && duration > 0 && isVisible() && width() > 0 && height() > 0 && m_currentIndex >= 0 &&
                            m_pages.at(m_currentIndex) && m_pages.at(index);

    if (!canAnimate) {
        if (m_currentIndex >= 0 && m_currentIndex < m_pages.size() && m_pages.at(m_currentIndex)) {
            m_pages.at(m_currentIndex)->hide();
        }
        m_currentIndex = index;
        if (auto next = m_pages.at(m_currentIndex)) {
            next->setGeometry(rect());
            next->show();
            next->raise();
        }
        emit currentChanged(m_currentIndex);
        update();
        return;
    }

    m_direction = (index > m_currentIndex) ? 1 : -1;
    m_pendingIndex = index;
    m_oldSnap = captureTransparent(m_pages.at(m_currentIndex).data());
    m_newSnap = captureTransparent(m_pages.at(index).data());

    if (m_oldSnap.isNull() || m_newSnap.isNull()) {
        finishTransition();
        return;
    }

    // Hide live pages during snapshot cross-slide so AmbientCanvas shines cleanly underneath
    m_pages.at(m_currentIndex)->hide();
    m_pages.at(index)->hide();
    m_progress = 0.0;

    auto* anim = new QVariantAnimation(this);
    anim->setStartValue(0.0);
    anim->setEndValue(1.0);
    anim->setDuration(duration);
    anim->setEasingCurve(MotionSystem::transitionEasing());
    m_anim = anim;

    connect(anim, &QVariantAnimation::valueChanged, this, [this](const QVariant& val) {
        m_progress = qBound(0.0, val.toDouble(), 1.0);
        update();
    });

    connect(anim, &QVariantAnimation::finished, this, [this, anim]() {
        if (m_anim == anim) {
            finishTransition();
        }
        anim->deleteLater();
    });

    anim->start();
    update();
}

void SmoothPageHost::finishTransition()
{
    if (m_anim) {
        QVariantAnimation* anim = m_anim.data();
        m_anim.clear();
        disconnect(anim, nullptr, this, nullptr);
        anim->stop();
        anim->deleteLater();
    }

    if (m_pendingIndex >= 0 && m_pendingIndex < m_pages.size()) {
        if (m_currentIndex >= 0 && m_currentIndex < m_pages.size() && m_pages.at(m_currentIndex)) {
            m_pages.at(m_currentIndex)->hide();
        }
        m_currentIndex = m_pendingIndex;
        m_pendingIndex = -1;
        emit currentChanged(m_currentIndex);
    }

    m_oldSnap = QPixmap();
    m_newSnap = QPixmap();
    m_progress = 1.0;

    if (auto cur = currentPage()) {
        cur->setGeometry(rect());
        cur->show();
        cur->raise();
    }
    update();
}

void SmoothPageHost::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    if (m_anim) {
        finishTransition();
    }
    for (const auto& pg : m_pages) {
        if (pg) {
            pg->setGeometry(rect());
        }
    }
}

void SmoothPageHost::paintEvent(QPaintEvent* /*event*/)
{
    if (!m_anim || (m_oldSnap.isNull() && m_newSnap.isNull())) {
        return;
    }

    QPainter p(this);
    const qreal dir = static_cast<qreal>(m_direction);

    if (!m_oldSnap.isNull()) {
        const int oldX = qRound(-dir * kSlideDistancePx * m_progress);
        p.setOpacity(1.0 - m_progress);
        p.drawPixmap(oldX, 0, m_oldSnap);
    }

    if (!m_newSnap.isNull()) {
        const int newX = qRound(dir * kSlideDistancePx * (1.0 - m_progress));
        p.setOpacity(m_progress);
        p.drawPixmap(newX, 0, m_newSnap);
    }
}
