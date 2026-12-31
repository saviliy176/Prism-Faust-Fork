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

#include "ui/motion/HoverGlowCard.h"

#include <QContextMenuEvent>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QVariantAnimation>
#include <algorithm>

#include "ui/motion/MotionSystem.h"

namespace {
QColor blendColors(const QColor& a, const QColor& b, qreal t)
{
    const float u = static_cast<float>(std::clamp(t, 0.0, 1.0));
    const float inv = 1.0f - u;
    return QColor::fromRgbF(
        a.redF() * inv + b.redF() * u,
        a.greenF() * inv + b.greenF() * u,
        a.blueF() * inv + b.blueF() * u,
        a.alphaF() * inv + b.alphaF() * u);
}

QColor withAlpha(QColor c, qreal a)
{
    c.setAlphaF(static_cast<float>(std::clamp(a, 0.0, 1.0)));
    return c;
}
}  // namespace

HoverGlowCard::HoverGlowCard(QWidget* parent) : QWidget(parent)
{
    setAttribute(Qt::WA_Hover, true);
    setAutoFillBackground(false);
    setCursor(Qt::PointingHandCursor);
    m_tokens = DesignTokens::current();
}

void HoverGlowCard::setSelected(bool selected)
{
    if (m_selected == selected) {
        return;
    }
    m_selected = selected;
    update();
}

void HoverGlowCard::setAccentOverride(const QColor& accent, const QColor& accent2)
{
    m_accentOverride = accent;
    m_accent2Override = accent2;
    update();
}

void HoverGlowCard::clearAccentOverride()
{
    m_accentOverride = QColor();
    m_accent2Override = QColor();
    update();
}

void HoverGlowCard::setClickable(bool clickable)
{
    m_clickable = clickable;
    setCursor(clickable ? Qt::PointingHandCursor : Qt::ArrowCursor);
    update();
}

void HoverGlowCard::setCornerRadiusOverride(int radius)
{
    m_radiusOverride = radius;
    update();
}

void HoverGlowCard::setGlassOpacity(qreal opacityMultiplier)
{
    m_glassMultiplier = std::clamp(opacityMultiplier, 0.0, 2.0);
    update();
}

void HoverGlowCard::applyDesignTokens(const DesignTokens& tokens)
{
    m_tokens = tokens;
    update();
}

void HoverGlowCard::animateHoverTo(qreal target)
{
    const int duration = MotionSystem::durationMs(MotionKind::HoverPress);
    if (duration <= 0) {
        if (m_anim) {
            m_anim->stop();
        }
        m_hoverProgress = target;
        update();
        return;
    }

    if (!m_anim) {
        m_anim = new QVariantAnimation(this);
        m_anim->setEasingCurve(MotionSystem::easing());
        connect(m_anim, &QVariantAnimation::valueChanged, this, [this](const QVariant& val) {
            m_hoverProgress = std::clamp(val.toDouble(), 0.0, 1.0);
            update();
        });
    } else {
        m_anim->stop();
    }

    m_anim->setDuration(duration);
    m_anim->setStartValue(m_hoverProgress);
    m_anim->setEndValue(target);
    m_anim->start();
}

void HoverGlowCard::enterEvent(QEnterEvent* event)
{
    if (m_clickable) {
        animateHoverTo(1.0);
    }
    QWidget::enterEvent(event);
}

void HoverGlowCard::leaveEvent(QEvent* event)
{
    m_pressed = false;
    animateHoverTo(0.0);
    QWidget::leaveEvent(event);
}

void HoverGlowCard::mousePressEvent(QMouseEvent* event)
{
    if (m_clickable && event->button() == Qt::LeftButton) {
        m_pressed = true;
        update();
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void HoverGlowCard::mouseReleaseEvent(QMouseEvent* event)
{
    if (m_clickable && event->button() == Qt::LeftButton) {
        const bool wasPressed = m_pressed;
        m_pressed = false;
        update();
        if (wasPressed && rect().contains(event->position().toPoint())) {
            emit clicked();
        }
        event->accept();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}

void HoverGlowCard::mouseDoubleClickEvent(QMouseEvent* event)
{
    if (m_clickable && event->button() == Qt::LeftButton) {
        emit doubleClicked();
        event->accept();
        return;
    }
    QWidget::mouseDoubleClickEvent(event);
}

void HoverGlowCard::contextMenuEvent(QContextMenuEvent* event)
{
    emit contextMenuRequested(event->globalPos());
    event->accept();
}

void HoverGlowCard::paintEvent(QPaintEvent* /*event*/)
{
    if (width() <= 2 || height() <= 2) {
        return;
    }

    const QColor baseGlass = m_tokens.surfaceGlass.isValid() ? m_tokens.surfaceGlass : QColor(14, 30, 27, 190);
    const QColor hoverGlass = m_tokens.surfaceHover.isValid() ? m_tokens.surfaceHover : QColor(22, 48, 43, 215);
    const QColor subtleBorder = m_tokens.borderSubtle.isValid() ? m_tokens.borderSubtle : QColor(110, 231, 183, 46);
    const QColor glowBorder = m_tokens.borderGlow.isValid() ? m_tokens.borderGlow : QColor(16, 185, 129, 140);
    const QColor accent1 = m_accentOverride.isValid() ? m_accentOverride : (m_tokens.accent.isValid() ? m_tokens.accent : QColor(16, 185, 129));
    const QColor accent2 =
        m_accent2Override.isValid() ? m_accent2Override : (m_tokens.accent2.isValid() ? m_tokens.accent2 : accent1);

    const qreal h = m_hoverProgress;
    const qreal radius = (m_radiusOverride >= 0) ? static_cast<qreal>(m_radiusOverride) : static_cast<qreal>(m_tokens.cardRadius());
    const qreal inset = 2.0;
    const qreal pressDrop = m_pressed ? 0.8 : 0.0;
    const QRectF cardRect = QRectF(rect()).adjusted(inset, inset + pressDrop, -inset, -inset + pressDrop);

    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    // 1. Subtle outer glow rim on hover or selected
    const qreal glowPower = m_selected ? (0.34 + h * 0.16) : (h * 0.24);
    if (glowPower > 0.01) {
        const QRectF outerRect = cardRect.adjusted(-1.5, -1.5, 1.5, 1.5);
        QPainterPath gp;
        gp.addRoundedRect(outerRect, radius + 1.5, radius + 1.5);
        QLinearGradient gg(outerRect.topLeft(), outerRect.bottomRight());
        gg.setColorAt(0.0, withAlpha(accent1, glowPower * 0.72));
        gg.setColorAt(1.0, withAlpha(accent2, glowPower * 0.72));
        p.setPen(QPen(gg, 2.2));
        p.setBrush(Qt::NoBrush);
        p.drawPath(gp);
    }

    // 2. Main translucent glass card surface
    QPainterPath cardPath;
    cardPath.addRoundedRect(cardRect, radius, radius);

    QColor fill = blendColors(baseGlass, hoverGlass, h);
    fill.setAlphaF(static_cast<float>(std::clamp(fill.alphaF() * m_glassMultiplier, 0.0, 1.0)));
    p.setPen(Qt::NoPen);
    p.setBrush(fill);
    p.drawPath(cardPath);

    // 3. Soft accent wash when selected or strongly hovered
    if (m_selected || h > 0.01) {
        const qreal washAlpha = m_selected ? (m_tokens.isDark ? 0.16 : 0.10) : (m_tokens.isDark ? 0.07 : 0.05) * h;
        QLinearGradient wash(cardRect.topLeft(), cardRect.bottomRight());
        wash.setColorAt(0.0, withAlpha(accent1, washAlpha));
        wash.setColorAt(1.0, withAlpha(accent2, washAlpha * 0.45));
        p.setBrush(wash);
        p.drawPath(cardPath);
    }

    // 4. Subtle top inner specular sheen
    p.save();
    p.setClipPath(cardPath);
    QLinearGradient spec(cardRect.topLeft(), QPointF(cardRect.left(), cardRect.top() + std::min(36.0, cardRect.height() * 0.38)));
    const qreal specA = (m_tokens.isDark ? 0.07 : 0.25) + h * 0.06;
    spec.setColorAt(0.0, QColor::fromRgbF(1.0f, 1.0f, 1.0f, static_cast<float>(specA)));
    spec.setColorAt(1.0, QColor(255, 255, 255, 0));
    p.fillRect(cardRect, spec);
    p.restore();

    // 5. Crisp border rim
    if (m_selected) {
        QLinearGradient bGrad(cardRect.topLeft(), cardRect.bottomRight());
        bGrad.setColorAt(0.0, accent1);
        bGrad.setColorAt(1.0, accent2);
        p.setPen(QPen(bGrad, 1.6));
    } else if (m_accentOverride.isValid() && h > 0.01) {
        p.setPen(QPen(blendColors(subtleBorder, withAlpha(accent1, 0.78), h), 1.2));
    } else {
        p.setPen(QPen(blendColors(subtleBorder, glowBorder, h), 1.0 + h * 0.35));
    }
    p.setBrush(Qt::NoBrush);
    p.drawPath(cardPath);
}
