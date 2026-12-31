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

#include "ui/motion/AnimatedStackedWidget.h"

#include <QHideEvent>
#include <QPainter>
#include <QPixmap>
#include <QResizeEvent>
#include <QStackedLayout>
#include <QVariantAnimation>

#include "ui/motion/MotionSystem.h"
#include "ui/themes/DesignTokens.h"

namespace {
constexpr qreal kSlideOffsetPx = 8.0;
}  // namespace

class AnimatedStackedWidget::TransitionOverlay : public QWidget {
   public:
    explicit TransitionOverlay(QWidget* parent) : QWidget(parent)
    {
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
        setAttribute(Qt::WA_NoSystemBackground, true);
        setFocusPolicy(Qt::NoFocus);
        setAutoFillBackground(false);
        hide();
    }

    void setFrames(const QPixmap& outgoing, const QPixmap& incoming, const QColor& backdrop)
    {
        m_outgoing = outgoing;
        m_incoming = incoming;
        m_backdrop = backdrop;
        m_progress = 0.0;
        setGeometry(parentWidget() ? parentWidget()->rect() : QRect());
        raise();
        show();
        update();
    }

    void setProgress(qreal progress)
    {
        m_progress = qBound(0.0, progress, 1.0);
        update();
    }

    void clear()
    {
        hide();
        m_outgoing = QPixmap();
        m_incoming = QPixmap();
        m_progress = 1.0;
    }

   protected:
    void paintEvent(QPaintEvent* /*event*/) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::SmoothPixmapTransform, false);

        if (m_backdrop.isValid()) {
            painter.fillRect(rect(), m_backdrop);
        }

        if (!m_outgoing.isNull()) {
            painter.setOpacity(1.0 - m_progress);
            painter.drawPixmap(0, 0, m_outgoing);
        }

        if (!m_incoming.isNull()) {
            const int yOffset = qRound((1.0 - m_progress) * kSlideOffsetPx);
            painter.setOpacity(m_progress);
            painter.drawPixmap(0, yOffset, m_incoming);
        }
    }

   private:
    QPixmap m_outgoing;
    QPixmap m_incoming;
    QColor m_backdrop;
    qreal m_progress = 1.0;
};

AnimatedStackedWidget::AnimatedStackedWidget(QWidget* parent) : QWidget(parent), m_stackLayout(new QStackedLayout(this))
{
    m_stackLayout->setContentsMargins(0, 0, 0, 0);
    m_stackLayout->setSpacing(0);
    setLayout(m_stackLayout);

    connect(m_stackLayout, &QStackedLayout::currentChanged, this, &AnimatedStackedWidget::currentChanged);
}

int AnimatedStackedWidget::addWidget(QWidget* widget)
{
    if (!widget) {
        return -1;
    }
    return m_stackLayout->addWidget(widget);
}

void AnimatedStackedWidget::removeWidget(QWidget* widget)
{
    if (!widget) {
        return;
    }
    cancelTransition();
    m_stackLayout->removeWidget(widget);
}

int AnimatedStackedWidget::count() const
{
    return m_stackLayout->count();
}

int AnimatedStackedWidget::currentIndex() const
{
    return m_stackLayout->currentIndex();
}

QWidget* AnimatedStackedWidget::currentWidget() const
{
    return m_stackLayout->currentWidget();
}

QWidget* AnimatedStackedWidget::widget(int index) const
{
    return m_stackLayout->widget(index);
}

void AnimatedStackedWidget::setStackingMode(int stackingMode)
{
    m_stackLayout->setStackingMode(static_cast<QStackedLayout::StackingMode>(stackingMode));
}

void AnimatedStackedWidget::setTransitionEnabled(bool enabled)
{
    m_transitionEnabled = enabled;
    if (!enabled) {
        cancelTransition();
    }
}

void AnimatedStackedWidget::setCurrentIndex(int index)
{
    if (index < 0 || index >= m_stackLayout->count()) {
        return;
    }
    if (index == m_stackLayout->currentIndex()) {
        return;
    }

    cancelTransition();

    const int duration = MotionSystem::durationMs(MotionKind::Transition);
    if (!m_transitionEnabled || duration <= 0 || !isVisible() || width() <= 0 || height() <= 0 || !m_stackLayout->currentWidget()) {
        m_stackLayout->setCurrentIndex(index);
        return;
    }

    const QPixmap outgoing = grab(rect());
    m_stackLayout->setCurrentIndex(index);
    m_stackLayout->activate();
    const QPixmap incoming = grab(rect());

    if (outgoing.isNull() || incoming.isNull()) {
        return;
    }

    const DesignTokens& tokens = DesignTokens::current();
    const QColor backdrop = tokens.canvasBg.isValid() ? tokens.canvasBg : palette().color(QPalette::Window);

    if (!m_overlay) {
        m_overlay = new TransitionOverlay(this);
    }
    m_overlay->setFrames(outgoing, incoming, backdrop);

    auto* anim = new QVariantAnimation(this);
    anim->setStartValue(0.0);
    anim->setEndValue(1.0);
    anim->setDuration(duration);
    anim->setEasingCurve(MotionSystem::transitionEasing());
    m_animation = anim;

    connect(anim, &QVariantAnimation::valueChanged, this, [this](const QVariant& value) {
        if (m_overlay) {
            m_overlay->setProgress(value.toDouble());
        }
    });

    connect(anim, &QVariantAnimation::finished, this, [this, anim]() {
        if (m_animation == anim) {
            m_animation.clear();
        }
        if (m_overlay) {
            m_overlay->clear();
        }
        anim->deleteLater();
    });

    anim->start();
}

void AnimatedStackedWidget::setCurrentIndexImmediate(int index)
{
    if (index < 0 || index >= m_stackLayout->count()) {
        return;
    }
    cancelTransition();
    m_stackLayout->setCurrentIndex(index);
}

void AnimatedStackedWidget::setCurrentWidget(QWidget* widget)
{
    if (!widget) {
        return;
    }
    const int idx = m_stackLayout->indexOf(widget);
    if (idx >= 0) {
        setCurrentIndex(idx);
    }
}

void AnimatedStackedWidget::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    if (m_animation) {
        cancelTransition();
    } else if (m_overlay && m_overlay->isVisible()) {
        m_overlay->setGeometry(rect());
    }
}

void AnimatedStackedWidget::hideEvent(QHideEvent* event)
{
    cancelTransition();
    QWidget::hideEvent(event);
}

void AnimatedStackedWidget::cancelTransition()
{
    if (m_animation) {
        QVariantAnimation* anim = m_animation.data();
        m_animation.clear();
        disconnect(anim, nullptr, this, nullptr);
        anim->stop();
        anim->deleteLater();
    }
    if (m_overlay) {
        m_overlay->clear();
    }
}
