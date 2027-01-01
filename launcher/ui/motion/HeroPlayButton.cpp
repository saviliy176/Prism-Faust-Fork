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

#include "ui/motion/HeroPlayButton.h"

#include <QFontMetrics>
#include <QHideEvent>
#include <QKeyEvent>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>
#include <QShowEvent>
#include <QTimer>
#include <algorithm>
#include <cmath>

#include "ui/motion/MotionSystem.h"
#include "ui/themes/FaustIcons.h"

namespace {
constexpr qreal kBloomPadX = 8.0;
constexpr qreal kBloomPadY = 7.0;

QColor alphaColor(QColor c, qreal a)
{
    c.setAlphaF(static_cast<float>(std::clamp(a, 0.0, 1.0)));
    return c;
}

QColor safeCol(const QColor& c, const QColor& fallback)
{
    return c.isValid() ? c : fallback;
}
}  // namespace

HeroPlayButton::HeroPlayButton(QWidget* parent) : QWidget(parent)
{
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::StrongFocus);
    setAttribute(Qt::WA_Hover, true);
    setAutoFillBackground(false);
    setSizePolicy(QSizePolicy::MinimumExpanding, QSizePolicy::Fixed);

    m_tokens = DesignTokens::current();

    auto* timer = new QTimer(this);
    timer->setTimerType(Qt::PreciseTimer);
    timer->setObjectName(QStringLiteral("FaustPlayFrameTimer"));
    m_timer = timer;
    connect(timer, &QTimer::timeout, this, &HeroPlayButton::tick);

    auto* idle = new QTimer(this);
    idle->setObjectName(QStringLiteral("FaustPlayIdleTimer"));
    idle->setSingleShot(true);
    idle->setInterval(4200);
    m_idleTimer = idle;
    connect(idle, &QTimer::timeout, this, [this] {
        if (window()->isActiveWindow() && MotionSystem::frameIntervalMs(this) > 0 &&
            MotionSystem::shouldAnimate() && !m_tokens.reducedMotion && m_state == State::Ready) {
            m_sheenPos = 0.0;
            ensureAnimationRunning();
            update();
        }
    });
    MotionSystem::watchWindowState(this, [this] { ensureAnimationRunning(); });
}

HeroPlayButton::~HeroPlayButton()
{
    if (m_timer) {
        m_timer->stop();
    }
}

void HeroPlayButton::setState(State state)
{
    if (m_state == state) {
        return;
    }
    m_state = state;
    if (m_state == State::Disabled) {
        setCursor(Qt::ArrowCursor);
        m_pressed = false;
    } else {
        setCursor(Qt::PointingHandCursor);
    }
    ensureAnimationRunning();
    update();
}

void HeroPlayButton::setLabel(const QString& label)
{
    if (m_label == label) {
        return;
    }
    m_label = label;
    update();
}

void HeroPlayButton::setSubLabel(const QString& subLabel)
{
    if (m_subLabel == subLabel) {
        return;
    }
    m_subLabel = subLabel;
    update();
}

void HeroPlayButton::applyDesignTokens(const DesignTokens& tokens)
{
    m_tokens = tokens;
    ensureAnimationRunning();
    update();
}

QSize HeroPlayButton::sizeHint() const
{
    return QSize(296, 76);
}

QSize HeroPlayButton::minimumSizeHint() const
{
    return QSize(268, 68);
}

QString HeroPlayButton::resolvedLabel() const
{
    if (!m_label.isEmpty()) {
        return m_label;
    }
    switch (m_state) {
        case State::Launching:
            return tr("LAUNCHING...");
        case State::Running:
            return tr("IN GAME");
        case State::Disabled:
        case State::Ready:
            return tr("PLAY");
    }
    return tr("PLAY");
}

void HeroPlayButton::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    ensureAnimationRunning();
}

void HeroPlayButton::hideEvent(QHideEvent* event)
{
    if (m_timer) {
        m_timer->stop();
    }
    if (m_idleTimer) {
        m_idleTimer->stop();
    }
    QWidget::hideEvent(event);
}

void HeroPlayButton::ensureAnimationRunning()
{
    if (!m_timer) {
        return;
    }
    const int interval = MotionSystem::frameIntervalMs(this, m_state == State::Ready ? 60 : 30);
    if (interval == 0) {
        m_timer->stop();
        m_idleTimer->stop();
        return;
    }
    if (!MotionSystem::shouldAnimate() || m_tokens.reducedMotion || m_tokens.animationSpeed <= 0.0) {
        m_timer->stop();
        m_idleTimer->stop();
        m_hoverProg = m_hovered ? 1.0 : 0.0;
        m_pressProg = m_pressed ? 1.0 : 0.0;
        m_sheenPos = -1.0;
        m_rippleProg = -1.0;
        return;
    }

    const bool needContinuous = (m_state == State::Launching || m_state == State::Running);
    const bool needTransient = (m_hoverProg != (m_hovered ? 1.0 : 0.0)) || (m_pressProg != (m_pressed ? 1.0 : 0.0)) ||
                               (m_sheenPos >= 0.0) || (m_rippleProg >= 0.0);
    if (needContinuous || needTransient) {
        m_idleTimer->stop();
        if (m_timer->interval() != interval) {
            m_timer->setInterval(interval);
        }
        if (!m_timer->isActive()) {
            m_clock.start();
            m_timer->start();
        }
    } else {
        m_timer->stop();
        if (m_state == State::Ready && window()->isActiveWindow()) {
            if (!m_idleTimer->isActive()) {
                m_idleTimer->start();
            }
        } else {
            m_idleTimer->stop();
        }
    }
}

void HeroPlayButton::tick()
{
    if (MotionSystem::frameIntervalMs(this) == 0) {
        ensureAnimationRunning();
        return;
    }
    const qreal rawDt = m_clock.isValid() ? static_cast<qreal>(m_clock.restart()) / 1000.0 : 0.016;
    const qreal dt = std::clamp(rawDt, 0.0, 0.25) * MotionSystem::speedFactor();
    if (dt <= 0.0) {
        ensureAnimationRunning();
        update();
        return;
    }

    m_phase += dt;

    const qreal targetHover = (m_hovered && m_state != State::Disabled) ? 1.0 : 0.0;
    const qreal targetPress = (m_pressed && m_state != State::Disabled) ? 1.0 : 0.0;
    const qreal hoverRate = dt * 11.0;
    const qreal pressRate = dt * 18.0;

    m_hoverProg += (targetHover - m_hoverProg) * std::clamp(hoverRate, 0.0, 1.0);
    if (std::abs(targetHover - m_hoverProg) < 0.004)
        m_hoverProg = targetHover;

    m_pressProg += (targetPress - m_pressProg) * std::clamp(pressRate, 0.0, 1.0);
    if (std::abs(targetPress - m_pressProg) < 0.004)
        m_pressProg = targetPress;

    // Sheen sweep
    if (m_sheenPos >= 0.0) {
        m_sheenPos += dt * 1.45;
        if (m_sheenPos > 1.35) {
            m_sheenPos = -1.0;
        }
    }

    // Click ripple wave
    if (m_rippleProg >= 0.0) {
        m_rippleProg += dt * 2.1;
        if (m_rippleProg > 1.0) {
            m_rippleProg = -1.0;
        }
    }

    update();

    ensureAnimationRunning();
}

void HeroPlayButton::enterEvent(QEnterEvent* event)
{
    m_hovered = true;
    if (m_state != State::Disabled && MotionSystem::shouldAnimate()) {
        m_sheenPos = 0.0;
    }
    ensureAnimationRunning();
    update();
    QWidget::enterEvent(event);
}

void HeroPlayButton::leaveEvent(QEvent* event)
{
    m_hovered = false;
    m_pressed = false;
    ensureAnimationRunning();
    update();
    QWidget::leaveEvent(event);
}

void HeroPlayButton::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && m_state != State::Disabled) {
        m_pressed = true;
        m_rippleCenter = event->position();
        if (MotionSystem::shouldAnimate()) {
            m_rippleProg = 0.0;
        }
        ensureAnimationRunning();
        update();
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void HeroPlayButton::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton) {
        const bool wasPressed = m_pressed;
        m_pressed = false;
        ensureAnimationRunning();
        update();
        if (wasPressed && m_state != State::Disabled && rect().contains(event->position().toPoint())) {
            emit clicked();
        }
        event->accept();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}

void HeroPlayButton::keyPressEvent(QKeyEvent* event)
{
    if ((event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter || event->key() == Qt::Key_Space) &&
        m_state != State::Disabled) {
        m_rippleCenter = QPointF(width() * 0.5, height() * 0.5);
        if (MotionSystem::shouldAnimate()) {
            m_rippleProg = 0.0;
        }
        ensureAnimationRunning();
        emit clicked();
        event->accept();
        return;
    }
    QWidget::keyPressEvent(event);
}

void HeroPlayButton::paintEvent(QPaintEvent* /*event*/)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    QColor c1 = safeCol(m_tokens.accent, QColor(QStringLiteral("#10B981")));
    QColor c2 = safeCol(m_tokens.accent2, QColor(QStringLiteral("#06B6D4")));
    QColor fg = safeCol(m_tokens.accentText, QColor(QStringLiteral("#041510")));
    const QColor solid = safeCol(m_tokens.surfaceSolid, QColor(QStringLiteral("#0E1E1B")));
    const QColor mutedText = safeCol(m_tokens.textMuted, QColor(QStringLiteral("#6B9B8E")));
    const QColor borderSubtle = safeCol(m_tokens.borderSubtle, QColor(255, 255, 255, 45));

    if (m_state == State::Running) {
        c1 = QColor(QStringLiteral("#10B981"));
        c2 = QColor(QStringLiteral("#059669"));
        fg = QColor(QStringLiteral("#041A12"));
    }

    const qreal liftY = -1.6 * m_hoverProg + 2.0 * m_pressProg;
    QRectF btnRect(kBloomPadX, kBloomPadY + liftY, width() - kBloomPadX * 2.0, height() - kBloomPadY * 2.0);
    if (btnRect.width() <= 4.0 || btnRect.height() <= 4.0) {
        return;
    }

    const qreal scale = 1.0 - 0.022 * m_pressProg;
    if (scale < 0.999) {
        const QPointF ctr = btnRect.center();
        p.translate(ctr);
        p.scale(scale, scale);
        p.translate(-ctr);
    }

    const qreal radius = (m_tokens.baseRadius == 0) ? 0.0 : std::clamp(static_cast<qreal>(m_tokens.cardRadius()), 12.0, btnRect.height() * 0.42);

    // 1. Soft multi-ring outer bloom glow (clipped comfortably inside kBloomPad)
    if (m_state != State::Disabled) {
        const qreal pulseBoost = (m_state == State::Running || m_state == State::Launching) ? (0.5 + 0.5 * std::sin(m_phase * 3.4)) * 0.14 : 0.0;
        const qreal glowStrength = (m_tokens.isDark ? 0.24 : 0.18) + m_hoverProg * 0.22 + pulseBoost;
        for (int ring = 3; ring >= 1; --ring) {
            const qreal spread = static_cast<qreal>(ring) * 2.1;
            const QRectF gRect = btnRect.adjusted(-spread, -spread + 0.6, spread, spread + 0.6);
            QPainterPath gp;
            gp.addRoundedRect(gRect, radius + spread, radius + spread);
            QLinearGradient gGrad(gRect.topLeft(), gRect.bottomRight());
            const qreal a = glowStrength / static_cast<qreal>(ring + 0.6);
            gGrad.setColorAt(0.0, alphaColor(c1, a));
            gGrad.setColorAt(1.0, alphaColor(c2, a));
            p.setPen(Qt::NoPen);
            p.setBrush(gGrad);
            p.drawPath(gp);
        }
    }

    QPainterPath clipPath;
    clipPath.addRoundedRect(btnRect, radius, radius);

    // 2. Main button fill according to state & PlayButtonStyle
    if (m_state == State::Disabled) {
        p.setPen(QPen(borderSubtle, 1.0));
        p.setBrush(alphaColor(solid, 0.72));
        p.drawPath(clipPath);
        fg = mutedText;
    } else if (m_tokens.playButtonStyle == PlayButtonStyle::OutlineGlow && m_state != State::Running) {
        p.setPen(Qt::NoPen);
        p.setBrush(alphaColor(solid, 0.86 + m_hoverProg * 0.08));
        p.drawPath(clipPath);

        if (m_hoverProg > 0.01) {
            QLinearGradient tint(btnRect.topLeft(), btnRect.bottomRight());
            tint.setColorAt(0.0, alphaColor(c1, 0.18 * m_hoverProg));
            tint.setColorAt(1.0, alphaColor(c2, 0.18 * m_hoverProg));
            p.setBrush(tint);
            p.drawPath(clipPath);
        }

        QLinearGradient rimGrad(btnRect.topLeft(), btnRect.bottomRight());
        rimGrad.setColorAt(0.0, c1.lighter(110 + static_cast<int>(m_hoverProg * 15)));
        rimGrad.setColorAt(1.0, c2.lighter(110 + static_cast<int>(m_hoverProg * 15)));
        p.setPen(QPen(rimGrad, 2.2));
        p.setBrush(Qt::NoBrush);
        p.drawPath(clipPath);

        fg = m_tokens.isDark ? c1.lighter(135) : c1.darker(115);
    } else {
        QLinearGradient fillGrad(btnRect.topLeft(), btnRect.bottomRight());
        const int brightBoost = 100 + static_cast<int>(m_hoverProg * 14.0 - m_pressProg * 8.0);
        if (m_tokens.playButtonStyle == PlayButtonStyle::Solid && m_state == State::Ready) {
            fillGrad.setColorAt(0.0, c1.lighter(brightBoost + 6));
            fillGrad.setColorAt(1.0, c1.darker(108));
        } else {
            fillGrad.setColorAt(0.0, c1.lighter(brightBoost));
            fillGrad.setColorAt(1.0, c2.lighter(brightBoost));
        }
        p.setPen(Qt::NoPen);
        p.setBrush(fillGrad);
        p.drawPath(clipPath);

        // Crisp inner top bevel highlight
        p.save();
        p.setClipPath(clipPath);
        QLinearGradient topBevel(btnRect.topLeft(), QPointF(btnRect.left(), btnRect.top() + btnRect.height() * 0.42));
        topBevel.setColorAt(0.0, QColor(255, 255, 255, 76 + static_cast<int>(m_hoverProg * 28.0)));
        topBevel.setColorAt(1.0, QColor(255, 255, 255, 0));
        p.fillRect(btnRect, topBevel);
        p.restore();

        // Crisp specular hairline border
        p.setPen(QPen(QColor(255, 255, 255, 65 + static_cast<int>(m_hoverProg * 45.0)), 1.0));
        p.setBrush(Qt::NoBrush);
        p.drawPath(clipPath);
    }

    // 3. Clipped animated effects (Launching shimmer, sheen sweep, click ripple)
    p.save();
    p.setClipPath(clipPath);

    if (m_state == State::Launching) {
        const qreal waveW = btnRect.width() * 0.45;
        const qreal pos = std::fmod(m_phase * 0.85, 1.0) * (btnRect.width() + waveW * 2.0) - waveW;
        QLinearGradient sweep(btnRect.left() + pos - waveW * 0.5, btnRect.top(), btnRect.left() + pos + waveW * 0.5, btnRect.bottom());
        sweep.setColorAt(0.0, QColor(255, 255, 255, 0));
        sweep.setColorAt(0.5, QColor(255, 255, 255, 78));
        sweep.setColorAt(1.0, QColor(255, 255, 255, 0));
        p.fillRect(btnRect, sweep);
    }

    if (m_sheenPos >= 0.0 && m_state != State::Disabled) {
        const qreal bandX = btnRect.left() + (m_sheenPos - 0.18) * (btnRect.width() * 1.15);
        const qreal bandW = 54.0;
        QPainterPath sheen;
        sheen.moveTo(bandX, btnRect.top() - 4.0);
        sheen.lineTo(bandX + bandW, btnRect.top() - 4.0);
        sheen.lineTo(bandX + bandW - 28.0, btnRect.bottom() + 4.0);
        sheen.lineTo(bandX - 28.0, btnRect.bottom() + 4.0);
        sheen.closeSubpath();

        QLinearGradient sGrad(bandX, btnRect.top(), bandX + bandW, btnRect.top());
        sGrad.setColorAt(0.0, QColor(255, 255, 255, 0));
        sGrad.setColorAt(0.5, QColor(255, 255, 255, 92));
        sGrad.setColorAt(1.0, QColor(255, 255, 255, 0));
        p.fillPath(sheen, sGrad);
    }

    if (m_rippleProg >= 0.0) {
        const qreal ease = 1.0 - std::pow(1.0 - m_rippleProg, 3.0);
        const qreal maxR = std::hypot(btnRect.width(), btnRect.height()) * 0.92;
        const qreal r = maxR * ease;
        const qreal a = (1.0 - m_rippleProg) * 0.38;
        p.setPen(Qt::NoPen);
        p.setBrush(QColor::fromRgbF(1.0f, 1.0f, 1.0f, static_cast<float>(a)));
        p.drawEllipse(m_rippleCenter, r, r);
    }

    p.restore();

    // 4. Crisp icon + bold display title + optional subtitle
    const QString title = resolvedLabel();
    QFont titleFont = font();
    titleFont.setPointSize(m_subLabel.isEmpty() ? 15 : 14);
    titleFont.setWeight(QFont::Bold);
    titleFont.setLetterSpacing(QFont::AbsoluteSpacing, 0.9);
    titleFont.setItalic(false);

    QFont subFont = font();
    subFont.setPointSize(9);
    subFont.setWeight(QFont::Medium);
    subFont.setItalic(false);

    const QFontMetrics titleFm(titleFont);
    const QFontMetrics subFm(subFont);
    const qreal iconSize = 20.0;
    const qreal iconGap = 10.0;
    const int titleW = titleFm.horizontalAdvance(title);
    const int subW = m_subLabel.isEmpty() ? 0 : subFm.horizontalAdvance(m_subLabel);
    const qreal textBlockW = static_cast<qreal>(std::max(titleW, subW));
    const qreal contentW = iconSize + iconGap + textBlockW;
    const qreal startX = btnRect.left() + (btnRect.width() - contentW) * 0.5;

    const QRectF iconRect(startX, btnRect.top() + (btnRect.height() - iconSize) * 0.5, iconSize, iconSize);
    if (m_state == State::Running) {
        // Crisp live pulsing emerald/white indicator dot
        const qreal pulse = 0.5 + 0.5 * std::sin(m_phase * 4.2);
        const QPointF dotCtr = iconRect.center();
        p.setPen(Qt::NoPen);
        p.setBrush(alphaColor(fg, 0.24 + 0.20 * pulse));
        p.drawEllipse(dotCtr, 7.5 + pulse * 1.8, 7.5 + pulse * 1.8);
        p.setBrush(fg);
        p.drawEllipse(dotCtr, 4.6, 4.6);
    } else if (m_state == State::Launching) {
        FaustIcons::render(&p, iconRect, FaustIcons::Icon::Sparkles, fg, 2.0);
    } else {
        FaustIcons::render(&p, iconRect, FaustIcons::Icon::Play, fg, 2.0);
    }

    const qreal textX = startX + iconSize + iconGap;
    const qreal textW = std::max(0.0, btnRect.right() - textX - 10.0);
    if (m_subLabel.isEmpty()) {
        p.setFont(titleFont);
        p.setPen(fg);
        p.drawText(QRectF(textX, btnRect.top(), textW, btnRect.height()), Qt::AlignLeft | Qt::AlignVCenter, title);
    } else {
        const qreal totalTextH = static_cast<qreal>(titleFm.height() + subFm.height() - 1);
        const qreal topY = btnRect.top() + (btnRect.height() - totalTextH) * 0.5;
        p.setFont(titleFont);
        p.setPen(fg);
        p.drawText(QRectF(textX, topY, textW, static_cast<qreal>(titleFm.height())), Qt::AlignLeft | Qt::AlignVCenter, title);

        p.setFont(subFont);
        p.setPen(alphaColor(fg, 0.80));
        const QString elidedSub = subFm.elidedText(m_subLabel, Qt::ElideRight, static_cast<int>(textW));
        p.drawText(QRectF(textX, topY + static_cast<qreal>(titleFm.height()) - 1.0, textW, static_cast<qreal>(subFm.height())),
                   Qt::AlignLeft | Qt::AlignVCenter, elidedSub);
    }

    // 5. Crisp keyboard focus ring
    if (hasFocus()) {
        QPainterPath focusPath;
        focusPath.addRoundedRect(btnRect.adjusted(-2.5, -2.5, 2.5, 2.5), radius + 2.5, radius + 2.5);
        p.setPen(QPen(alphaColor(c1.lighter(130), 0.85), 1.6));
        p.setBrush(Qt::NoBrush);
        p.drawPath(focusPath);
    }
}
