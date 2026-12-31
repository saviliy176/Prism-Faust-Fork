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

#include "ui/motion/ToastNotification.h"

#include <QEvent>
#include <QFontMetrics>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QTimer>
#include <QVariantAnimation>
#include <algorithm>

#include "ui/motion/MotionSystem.h"
#include "ui/themes/DesignTokens.h"
#include "ui/themes/FaustIcons.h"

namespace {
constexpr int kAccentBarW = 4;
constexpr int kPadLeft = 14;
constexpr int kPadRight = 16;
constexpr int kPadV = 10;
constexpr int kBadgeSize = 26;
constexpr int kBadgeGap = 10;
constexpr int kBottomMargin = 24;
constexpr int kMaxToastWidth = 440;
constexpr int kSlideOffsetPx = 12;

QColor withAlpha(QColor c, qreal a)
{
    c.setAlphaF(static_cast<float>(std::clamp(a, 0.0, 1.0)));
    return c;
}
}  // namespace

void ToastNotification::showMessage(QWidget* host, const QString& text, ToastKind kind, int durationMs)
{
    if (!host || text.trimmed().isEmpty()) {
        return;
    }

    QWidget* anchor = host->isWindow() ? host : host->window();
    if (!anchor) {
        anchor = host;
    }

    const auto existing = anchor->findChildren<ToastNotification*>(QString(), Qt::FindDirectChildrenOnly);
    for (auto* oldToast : existing) {
        oldToast->dismiss(true);
    }

    new ToastNotification(anchor, text.trimmed(), kind, durationMs);
}

ToastNotification::ToastNotification(QWidget* host, const QString& text, ToastKind kind, int durationMs)
    : QWidget(host), m_host(host), m_text(text), m_kind(kind), m_displayDurationMs(durationMs)
{
    setAttribute(Qt::WA_DeleteOnClose, false);
    setAutoFillBackground(false);
    setFocusPolicy(Qt::NoFocus);
    setCursor(Qt::PointingHandCursor);

    QFont f = font();
    f.setWeight(QFont::Medium);
    f.setItalic(false);
    setFont(f);

    if (m_host) {
        m_host->installEventFilter(this);
    }

    auto* timer = new QTimer(this);
    timer->setSingleShot(true);
    m_dismissTimer = timer;
    connect(timer, &QTimer::timeout, this, [this]() { dismiss(false); });

    const int animMs = MotionSystem::durationMs(MotionKind::Toast);
    if (animMs <= 0) {
        m_progress = 1.0;
        updateMetricsAndPosition();
        raise();
        show();
        if (m_displayDurationMs > 0) {
            timer->start(m_displayDurationMs);
        }
        return;
    }

    m_progress = 0.0;
    updateMetricsAndPosition();
    raise();
    show();

    auto* anim = new QVariantAnimation(this);
    anim->setStartValue(0.0);
    anim->setEndValue(1.0);
    anim->setDuration(animMs);
    anim->setEasingCurve(MotionSystem::easing());
    m_animation = anim;

    connect(anim, &QVariantAnimation::valueChanged, this, [this](const QVariant& value) {
        m_progress = qBound(0.0, value.toDouble(), 1.0);
        updateMetricsAndPosition();
        update();
    });

    connect(anim, &QVariantAnimation::finished, this, [this, anim]() {
        if (m_animation == anim) {
            m_animation.clear();
        }
        anim->deleteLater();
        if (!m_dismissing && m_dismissTimer && m_displayDurationMs > 0) {
            m_dismissTimer->start(m_displayDurationMs);
        }
    });

    anim->start();
}

void ToastNotification::updateMetricsAndPosition()
{
    if (!m_host) {
        return;
    }

    const int availHostWidth = std::max(160, m_host->width() - 32);
    const int maxBoxWidth = std::min(kMaxToastWidth, availHostWidth);
    const int chromeWidth = kAccentBarW + kPadLeft + kBadgeSize + kBadgeGap + kPadRight;
    const int maxTextWidth = std::max(60, maxBoxWidth - chromeWidth);

    const QFontMetrics fm(font());
    const QRect textBounds = fm.boundingRect(QRect(0, 0, maxTextWidth, 1000), Qt::TextWordWrap | Qt::AlignLeft, m_text);

    const int totalWidth = std::min(maxBoxWidth, chromeWidth + textBounds.width() + 4);
    const int totalHeight = std::max(kBadgeSize, textBounds.height()) + kPadV * 2;

    const int x = (m_host->width() - totalWidth) / 2;
    const int restingY = m_host->height() - totalHeight - kBottomMargin;
    const int slideY = qRound((1.0 - m_progress) * static_cast<double>(kSlideOffsetPx));

    setGeometry(x, restingY + slideY, totalWidth, totalHeight);
}

void ToastNotification::dismiss(bool immediate)
{
    if (m_dismissing) {
        if (immediate) {
            if (m_animation) {
                QVariantAnimation* anim = m_animation.data();
                m_animation.clear();
                disconnect(anim, nullptr, this, nullptr);
                anim->stop();
                anim->deleteLater();
            }
            if (m_host) {
                m_host->removeEventFilter(this);
            }
            hide();
            deleteLater();
        }
        return;
    }
    m_dismissing = true;

    if (m_dismissTimer) {
        m_dismissTimer->stop();
    }
    if (m_animation) {
        QVariantAnimation* anim = m_animation.data();
        m_animation.clear();
        disconnect(anim, nullptr, this, nullptr);
        anim->stop();
        anim->deleteLater();
    }

    const int animMs = immediate ? 0 : MotionSystem::durationMs(MotionKind::Toast);
    if (animMs <= 0) {
        if (m_host) {
            m_host->removeEventFilter(this);
        }
        hide();
        deleteLater();
        return;
    }

    auto* anim = new QVariantAnimation(this);
    anim->setStartValue(m_progress);
    anim->setEndValue(0.0);
    anim->setDuration(animMs);
    anim->setEasingCurve(MotionSystem::easing());
    m_animation = anim;

    connect(anim, &QVariantAnimation::valueChanged, this, [this](const QVariant& value) {
        m_progress = qBound(0.0, value.toDouble(), 1.0);
        updateMetricsAndPosition();
        update();
    });

    connect(anim, &QVariantAnimation::finished, this, [this]() {
        if (m_host) {
            m_host->removeEventFilter(this);
        }
        hide();
        deleteLater();
    });

    anim->start();
}

QPair<QColor, QColor> ToastNotification::accentGradient() const
{
    const DesignTokens& tokens = DesignTokens::current();
    switch (m_kind) {
        case ToastKind::Success: {
            const QColor c = tokens.positive.isValid() ? tokens.positive : QColor(QStringLiteral("#34D399"));
            return { c, c.darker(118) };
        }
        case ToastKind::Warning: {
            const QColor c = tokens.warning.isValid() ? tokens.warning : QColor(QStringLiteral("#FBBF24"));
            return { c, c.darker(116) };
        }
        case ToastKind::Error: {
            const QColor c = tokens.danger.isValid() ? tokens.danger : QColor(QStringLiteral("#FB7185"));
            return { c, c.darker(118) };
        }
        case ToastKind::Info:
        default: {
            const QColor c1 = tokens.accent.isValid() ? tokens.accent : QColor(QStringLiteral("#10B981"));
            const QColor c2 = tokens.accent2.isValid() ? tokens.accent2 : QColor(QStringLiteral("#06B6D4"));
            return { c1, c2 };
        }
    }
}

void ToastNotification::paintEvent(QPaintEvent* /*event*/)
{
    if (m_progress <= 0.0) {
        return;
    }

    const DesignTokens& tokens = DesignTokens::current();
    QColor bg = tokens.surfaceSolid.isValid() ? tokens.surfaceSolid : (tokens.cardBg.isValid() ? tokens.cardBg : palette().color(QPalette::Base));
    bg.setAlpha(tokens.isDark ? 236 : 246);
    const QColor fg = tokens.textPrimary.isValid() ? tokens.textPrimary : palette().color(QPalette::Text);
    const auto [c1, c2] = accentGradient();
    const qreal radius = (tokens.baseRadius == 0) ? 0.0 : std::clamp(static_cast<qreal>(tokens.cardRadius()), 10.0, 16.0);

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setOpacity(m_progress);

    const QRectF cardRect = QRectF(rect()).adjusted(1.0, 1.0, -1.0, -1.0);
    QPainterPath cardPath;
    cardPath.addRoundedRect(cardRect, radius, radius);

    // Translucent glass fill
    painter.fillPath(cardPath, bg);

    // Vibrant gradient left accent strip + subtle inner glow wash
    painter.save();
    painter.setClipPath(cardPath);

    QLinearGradient edgeGrad(cardRect.left(), cardRect.top(), cardRect.left(), cardRect.bottom());
    edgeGrad.setColorAt(0.0, c1);
    edgeGrad.setColorAt(1.0, c2);
    painter.fillRect(QRectF(cardRect.left(), cardRect.top(), static_cast<qreal>(kAccentBarW), cardRect.height()), edgeGrad);

    QLinearGradient wash(cardRect.left(), cardRect.top(), cardRect.left() + 90.0, cardRect.bottom());
    wash.setColorAt(0.0, withAlpha(c1, tokens.isDark ? 0.16 : 0.10));
    wash.setColorAt(1.0, withAlpha(c1, 0.0));
    painter.fillRect(cardRect, wash);

    painter.restore();

    // Subtle colored border
    painter.setPen(QPen(withAlpha(c1, 0.52), 1.1));
    painter.setBrush(Qt::NoBrush);
    painter.drawPath(cardPath);

    // Soft tinted icon badge circle
    const qreal badgeX = cardRect.left() + static_cast<qreal>(kAccentBarW) + static_cast<qreal>(kPadLeft - 2);
    const qreal badgeY = (static_cast<qreal>(height()) - static_cast<qreal>(kBadgeSize)) * 0.5;
    const QRectF badgeRect(badgeX, badgeY, static_cast<qreal>(kBadgeSize), static_cast<qreal>(kBadgeSize));
    painter.setPen(QPen(withAlpha(c1, 0.40), 1.0));
    painter.setBrush(withAlpha(c1, tokens.isDark ? 0.22 : 0.14));
    painter.drawEllipse(badgeRect);

    FaustIcons::Icon icon = FaustIcons::Icon::Info;
    switch (m_kind) {
        case ToastKind::Success:
            icon = FaustIcons::Icon::Check;
            break;
        case ToastKind::Warning:
            icon = FaustIcons::Icon::Flame;
            break;
        case ToastKind::Error:
            icon = FaustIcons::Icon::Shield;
            break;
        case ToastKind::Info:
        default:
            icon = FaustIcons::Icon::Sparkles;
            break;
    }
    const QColor iconColor = tokens.isDark ? c1.lighter(135) : c1.darker(115);
    FaustIcons::render(&painter, badgeRect.adjusted(5.5, 5.5, -5.5, -5.5), icon, iconColor, 1.8);

    // Crisp message text
    const int textX = qRound(badgeRect.right()) + kBadgeGap;
    const QRect textRect(textX, kPadV, std::max(0, width() - textX - kPadRight), std::max(0, height() - kPadV * 2));
    painter.setFont(font());
    painter.setPen(fg);
    painter.drawText(textRect, Qt::TextWordWrap | Qt::AlignLeft | Qt::AlignVCenter, m_text);
}

void ToastNotification::mousePressEvent(QMouseEvent* event)
{
    event->accept();
    dismiss(false);
}

bool ToastNotification::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_host && event) {
        if (event->type() == QEvent::Resize) {
            updateMetricsAndPosition();
        } else if (event->type() == QEvent::Hide || event->type() == QEvent::Close) {
            dismiss(true);
        }
    }
    return QWidget::eventFilter(watched, event);
}
