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

#include "FaustNavRail.h"

#include <QFontMetrics>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>
#include <QToolTip>
#include <QVariantAnimation>
#include <algorithm>
#include <array>

#include "BuildConfig.h"
#include "ui/motion/MotionSystem.h"
#include "ui/themes/FaustIcons.h"

namespace {

constexpr int kCollapsedWidth = 84;
constexpr int kExpandedWidth = 216;
constexpr int kNavCount = 5;

struct NavMeta {
    FaustNavRail::Page page;
    FaustIcons::Icon icon;
    const char* label;
};

constexpr std::array<NavMeta, kNavCount> kNavItems = {{
    { FaustNavRail::Page::Home, FaustIcons::Icon::Home, "Home" },
    { FaustNavRail::Page::Library, FaustIcons::Icon::Library, "Library" },
    { FaustNavRail::Page::Themes, FaustIcons::Icon::Themes, "Themes" },
    { FaustNavRail::Page::Accounts, FaustIcons::Icon::Accounts, "Accounts" },
    { FaustNavRail::Page::Tools, FaustIcons::Icon::Tools, "Tools" },
}};

QColor withAlpha(const QColor& c, int alpha)
{
    QColor out = c;
    out.setAlpha(std::clamp(alpha, 0, 255));
    return out;
}

}  // namespace

FaustNavRail::FaustNavRail(QWidget* parent) : QWidget(parent)
{
    m_tokens = DesignTokens::current();
    m_expanded = m_tokens.navExpanded;
    m_expandProgress = m_expanded ? 1.0 : 0.0;

    setMouseTracking(true);
    setAutoFillBackground(false);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);

    const int w = m_expanded ? kExpandedWidth : kCollapsedWidth;
    setFixedWidth(w);

    m_pillAnim = new QVariantAnimation(this);
    connect(m_pillAnim, &QVariantAnimation::valueChanged, this, [this](const QVariant& val) {
        m_pillY = val.toReal();
        update();
    });

    m_expandAnim = new QVariantAnimation(this);
    connect(m_expandAnim, &QVariantAnimation::valueChanged, this, [this](const QVariant& val) {
        m_expandProgress = std::clamp(val.toReal(), 0.0, 1.0);
        const int nextW = qRound(kCollapsedWidth + (kExpandedWidth - kCollapsedWidth) * m_expandProgress);
        setFixedWidth(nextW);
        syncPillTarget(false);
        update();
    });

    syncPillTarget(false);
}

QSize FaustNavRail::sizeHint() const
{
    return QSize(m_expanded ? kExpandedWidth : kCollapsedWidth, 640);
}

void FaustNavRail::setActivePage(Page page, bool animate)
{
    if (m_activePage == page && m_pillInitialized) {
        return;
    }
    m_activePage = page;
    syncPillTarget(animate);
    update();
}

void FaustNavRail::setExpanded(bool expanded, bool animate)
{
    if (m_expanded == expanded) {
        return;
    }
    m_expanded = expanded;

    m_expandAnim->stop();
    if (animate && MotionSystem::shouldAnimate()) {
        m_expandAnim->setDuration(MotionSystem::durationMs(MotionKind::Transition));
        m_expandAnim->setEasingCurve(MotionSystem::transitionEasing());
        m_expandAnim->setStartValue(m_expandProgress);
        m_expandAnim->setEndValue(expanded ? 1.0 : 0.0);
        m_expandAnim->start();
    } else {
        m_expandProgress = expanded ? 1.0 : 0.0;
        setFixedWidth(expanded ? kExpandedWidth : kCollapsedWidth);
        syncPillTarget(false);
        update();
    }
}

void FaustNavRail::setAccountSummary(const QString& displayName, const QPixmap& face, const QColor& statusColor, const QString& statusText)
{
    m_accountName = displayName;
    m_accountFace = face;
    m_accountStatusColor = statusColor;
    m_accountStatusText = statusText;
    update();
}

void FaustNavRail::applyDesignTokens(const DesignTokens& tokens)
{
    m_tokens = tokens;
    if (m_expanded != tokens.navExpanded) {
        setExpanded(tokens.navExpanded, true);
    }
    update();
}

QRectF FaustNavRail::navItemRect(int index) const
{
    const qreal topStart = 98.0;
    const qreal rowH = (m_expandProgress > 0.5) ? 46.0 : 58.0;
    const qreal gap = 8.0;
    const qreal padX = (m_expandProgress > 0.5) ? 12.0 : 8.0;
    return QRectF(padX, topStart + index * (rowH + gap), width() - padX * 2.0, rowH);
}

QRectF FaustNavRail::expandToggleRect() const
{
    const qreal btnSize = 28.0;
    if (m_expandProgress > 0.5) {
        return QRectF(width() - 12.0 - btnSize, 26.0, btnSize, btnSize);
    }
    return QRectF((width() - btnSize) * 0.5, 62.0, btnSize, btnSize);
}

QRectF FaustNavRail::moreBtnRect() const
{
    const qreal padX = (m_expandProgress > 0.5) ? 12.0 : 10.0;
    if (m_expandProgress > 0.5) {
        const qreal halfW = (width() - padX * 2.0 - 8.0) * 0.5;
        return QRectF(padX + halfW + 8.0, height() - 50.0, halfW, 36.0);
    }
    return QRectF(padX, height() - 48.0, width() - padX * 2.0, 34.0);
}

QRectF FaustNavRail::settingsBtnRect() const
{
    const qreal padX = (m_expandProgress > 0.5) ? 12.0 : 10.0;
    if (m_expandProgress > 0.5) {
        const qreal halfW = (width() - padX * 2.0 - 8.0) * 0.5;
        return QRectF(padX, height() - 50.0, halfW, 36.0);
    }
    return QRectF(padX, height() - 88.0, width() - padX * 2.0, 34.0);
}

QRectF FaustNavRail::accountCardRect() const
{
    const qreal padX = (m_expandProgress > 0.5) ? 12.0 : 10.0;
    if (m_expandProgress > 0.5) {
        return QRectF(padX, height() - 112.0, width() - padX * 2.0, 52.0);
    }
    return QRectF(padX, height() - 146.0, width() - padX * 2.0, 48.0);
}

void FaustNavRail::syncPillTarget(bool animate)
{
    const int idx = static_cast<int>(m_activePage);
    const qreal targetY = navItemRect(idx).top();
    m_pillTargetY = targetY;

    m_pillAnim->stop();
    if (!m_pillInitialized || !animate || !MotionSystem::shouldAnimate()) {
        m_pillY = targetY;
        m_pillInitialized = true;
        return;
    }

    m_pillStartY = m_pillY;
    m_pillAnim->setDuration(MotionSystem::durationMs(MotionKind::Transition));
    m_pillAnim->setEasingCurve(MotionSystem::easing());
    m_pillAnim->setStartValue(m_pillStartY);
    m_pillAnim->setEndValue(m_pillTargetY);
    m_pillAnim->start();
}

FaustNavRail::HitResult FaustNavRail::hitTest(const QPointF& pos) const
{
    for (int i = 0; i < kNavCount; ++i) {
        if (navItemRect(i).contains(pos)) {
            return { HitZone::NavItem, i };
        }
    }
    if (expandToggleRect().contains(pos)) {
        return { HitZone::ExpandToggle, -1 };
    }
    if (accountCardRect().contains(pos)) {
        return { HitZone::AccountCard, -1 };
    }
    if (settingsBtnRect().contains(pos)) {
        return { HitZone::SettingsBtn, -1 };
    }
    if (moreBtnRect().contains(pos)) {
        return { HitZone::MoreBtn, -1 };
    }
    return {};
}

void FaustNavRail::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    syncPillTarget(false);
}

void FaustNavRail::mouseMoveEvent(QMouseEvent* event)
{
    const HitResult next = hitTest(event->position());
    if (next.zone != m_hovered.zone || next.index != m_hovered.index) {
        m_hovered = next;
        setCursor(next.zone != HitZone::None ? Qt::PointingHandCursor : Qt::ArrowCursor);

        if (m_hovered.zone == HitZone::AccountCard && !m_accountName.isEmpty()) {
            QToolTip::showText(event->globalPosition().toPoint(),
                               m_accountStatusText.isEmpty() ? m_accountName : QStringLiteral("%1 · %2").arg(m_accountName, m_accountStatusText),
                               this);
        } else if (m_hovered.zone == HitZone::SettingsBtn) {
            QToolTip::showText(event->globalPosition().toPoint(), tr("Launcher Settings"), this);
        } else if (m_hovered.zone == HitZone::MoreBtn) {
            QToolTip::showText(event->globalPosition().toPoint(), tr("More Actions"), this);
        } else if (m_hovered.zone == HitZone::ExpandToggle) {
            QToolTip::showText(event->globalPosition().toPoint(), m_expanded ? tr("Collapse Sidebar") : tr("Expand Sidebar"), this);
        } else {
            QToolTip::hideText();
        }
        update();
    }
}

void FaustNavRail::leaveEvent(QEvent* event)
{
    m_hovered = {};
    setCursor(Qt::ArrowCursor);
    QToolTip::hideText();
    update();
    QWidget::leaveEvent(event);
}

void FaustNavRail::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton) {
        m_pressed = hitTest(event->position());
        update();
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void FaustNavRail::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton) {
        const HitResult hit = hitTest(event->position());
        const bool same = (hit.zone == m_pressed.zone && hit.index == m_pressed.index);
        m_pressed = {};
        update();

        if (same) {
            switch (hit.zone) {
                case HitZone::NavItem:
                    if (hit.index >= 0 && hit.index < kNavCount) {
                        const Page nextPage = kNavItems[static_cast<size_t>(hit.index)].page;
                        setActivePage(nextPage, true);
                        emit pageSelected(nextPage);
                    }
                    break;
                case HitZone::ExpandToggle:
                    setExpanded(!m_expanded, true);
                    emit expandToggled(m_expanded);
                    break;
                case HitZone::AccountCard:
                    emit accountClicked();
                    break;
                case HitZone::SettingsBtn:
                    emit settingsClicked();
                    break;
                case HitZone::MoreBtn: {
                    const QRectF r = moreBtnRect();
                    emit moreClicked(mapToGlobal(QPoint(qRound(r.right()) + 6, qRound(r.top()))));
                    break;
                }
                case HitZone::None:
                    break;
            }
        }
        event->accept();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}

void FaustNavRail::paintEvent(QPaintEvent* /*event*/)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);

    const qreal w = width();
    const qreal h = height();
    const bool wide = (m_expandProgress > 0.5);

    // Translucent frosted glass rail backdrop
    QColor glass = m_tokens.surfaceGlass;
    if (glass.alpha() < 165) {
        glass.setAlpha(m_tokens.isDark ? 195 : 220);
    }
    p.fillRect(rect(), glass);

    // Subtle vertical ambient accent glow near top of rail
    QRadialGradient topAura(QPointF(w * 0.5, 36.0), 110.0);
    topAura.setColorAt(0.0, withAlpha(m_tokens.accent, m_tokens.isDark ? 42 : 28));
    topAura.setColorAt(1.0, Qt::transparent);
    p.fillRect(QRectF(0.0, 0.0, w, 160.0), topAura);

    // Crisp right divider hairline
    p.setPen(QPen(m_tokens.borderSubtle, 1.0));
    p.drawLine(QPointF(w - 0.5, 0.0), QPointF(w - 0.5, h));

    // Brand Mark & Wordmark
    {
        const qreal markSize = wide ? 34.0 : 30.0;
        const QRectF markRect = wide ? QRectF(16.0, 22.0, markSize, markSize)
                                     : QRectF((w - markSize) * 0.5, 13.0, markSize, markSize);
        QRadialGradient markGlow(markRect.center(), markSize * 0.95);
        markGlow.setColorAt(0.0, withAlpha(m_tokens.accent, 65));
        markGlow.setColorAt(0.55, withAlpha(m_tokens.accent2, 24));
        markGlow.setColorAt(1.0, Qt::transparent);
        p.setBrush(markGlow);
        p.setPen(Qt::NoPen);
        p.drawEllipse(markRect.center(), markSize * 0.95, markSize * 0.95);

        FaustIcons::renderBrandMark(&p, markRect, m_tokens.accent, m_tokens.accent2);

        const QString versionLabel = QStringLiteral("v") + BuildConfig.printableVersionString();
        if (wide) {
            QFont brandFont = font();
            if (!m_tokens.fontFamily.isEmpty()) {
                brandFont.setFamily(m_tokens.fontFamily);
            }
            brandFont.setPixelSize(16);
            brandFont.setWeight(QFont::Bold);
            brandFont.setLetterSpacing(QFont::AbsoluteSpacing, 1.8);
            p.setFont(brandFont);
            p.setPen(m_tokens.textPrimary);
            p.drawText(QRectF(markRect.right() + 10.0, markRect.top() - 2.0, w - markRect.right() - 52.0, 22.0),
                       Qt::AlignLeft | Qt::AlignVCenter, QStringLiteral("FAUST"));

            QFont subFont = font();
            subFont.setPixelSize(10);
            subFont.setWeight(QFont::Medium);
            p.setFont(subFont);
            p.setPen(m_tokens.textMuted);
            p.drawText(QRectF(markRect.right() + 10.0, markRect.top() + 18.0, w - markRect.right() - 52.0, 14.0),
                       Qt::AlignLeft | Qt::AlignVCenter, versionLabel);
        } else {
            QFont verFont = font();
            if (!m_tokens.fontFamily.isEmpty()) {
                verFont.setFamily(m_tokens.fontFamily);
            }
            verFont.setPixelSize(9);
            verFont.setWeight(QFont::DemiBold);
            p.setFont(verFont);
            p.setPen(m_tokens.textMuted);
            p.drawText(QRectF(2.0, markRect.bottom() + 2.0, w - 4.0, 13.0),
                       Qt::AlignHCenter | Qt::AlignVCenter, versionLabel);
        }
    }

    // Expand / Collapse toggle button
    {
        const QRectF tRect = expandToggleRect();
        const bool hov = (m_hovered.zone == HitZone::ExpandToggle);
        p.setBrush(hov ? m_tokens.surfaceHover : withAlpha(m_tokens.raisedBg, 100));
        p.setPen(QPen(hov ? m_tokens.borderGlow : m_tokens.borderSubtle, 1.0));
        p.drawRoundedRect(tRect.adjusted(0.5, 0.5, -0.5, -0.5), 8.0, 8.0);
        FaustIcons::render(&p, tRect.adjusted(7.0, 7.0, -7.0, -7.0),
                           wide ? FaustIcons::Icon::ChevronLeft : FaustIcons::Icon::ChevronRight,
                           hov ? m_tokens.textPrimary : m_tokens.textSecondary, 1.8);
    }

    // Subtle separator under brand area
    p.setPen(QPen(withAlpha(m_tokens.borderSubtle, 110), 1.0));
    p.drawLine(QPointF(14.0, 92.0), QPointF(w - 14.0, 92.0));

    // Sliding active indicator pill (animated Y position)
    {
        const QRectF refRect = navItemRect(static_cast<int>(m_activePage));
        const QRectF pillRect(refRect.left(), m_pillY, refRect.width(), refRect.height());
        const qreal pillR = qMin(static_cast<qreal>(m_tokens.controlRadius()), 14.0);

        // Soft outer aura
        p.setBrush(withAlpha(m_tokens.accent, m_tokens.isDark ? 36 : 26));
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(pillRect.adjusted(-2.0, -2.0, 2.0, 2.0), pillR + 2.0, pillR + 2.0);

        // Gradient pill fill
        QLinearGradient pillGrad(pillRect.topLeft(), pillRect.bottomRight());
        pillGrad.setColorAt(0.0, withAlpha(m_tokens.accent, m_tokens.isDark ? 62 : 42));
        pillGrad.setColorAt(1.0, withAlpha(m_tokens.accent2, m_tokens.isDark ? 48 : 30));
        p.setBrush(pillGrad);

        QLinearGradient borderGrad(pillRect.topLeft(), pillRect.bottomRight());
        borderGrad.setColorAt(0.0, withAlpha(m_tokens.accent, 190));
        borderGrad.setColorAt(1.0, withAlpha(m_tokens.accent2, 160));
        p.setPen(QPen(QBrush(borderGrad), 1.25));
        p.drawRoundedRect(pillRect.adjusted(0.5, 0.5, -0.5, -0.5), pillR, pillR);

        // Vivid vertical left accent bar
        QLinearGradient barGrad(QPointF(0.0, pillRect.top()), QPointF(0.0, pillRect.bottom()));
        barGrad.setColorAt(0.0, m_tokens.accent);
        barGrad.setColorAt(1.0, m_tokens.accent2);
        p.setPen(Qt::NoPen);
        p.setBrush(barGrad);
        const qreal barH = pillRect.height() - 16.0;
        p.drawRoundedRect(QRectF(pillRect.left() + 2.0, pillRect.center().y() - barH * 0.5, 3.0, barH), 1.5, 1.5);
    }

    // Navigation items
    for (int i = 0; i < kNavCount; ++i) {
        const auto& meta = kNavItems[static_cast<size_t>(i)];
        const QRectF r = navItemRect(i);
        const bool isActive = (m_activePage == meta.page);
        const bool isHov = (m_hovered.zone == HitZone::NavItem && m_hovered.index == i);
        const bool isPress = (m_pressed.zone == HitZone::NavItem && m_pressed.index == i);

        if (!isActive && (isHov || isPress)) {
            const qreal itemR = qMin(static_cast<qreal>(m_tokens.controlRadius()), 14.0);
            p.setBrush(isPress ? withAlpha(m_tokens.surfaceHover, 220) : withAlpha(m_tokens.surfaceHover, 150));
            p.setPen(QPen(withAlpha(m_tokens.borderGlow, isHov ? 95 : 50), 1.0));
            p.drawRoundedRect(r.adjusted(0.5, 0.5, -0.5, -0.5), itemR, itemR);
        }

        const QColor iconColor = isActive ? (m_tokens.isDark ? m_tokens.textPrimary : m_tokens.accent)
                                          : (isHov ? m_tokens.textPrimary : m_tokens.textSecondary);
        const QColor textColor = isActive ? m_tokens.textPrimary : (isHov ? m_tokens.textPrimary : m_tokens.textSecondary);

        if (wide) {
            const QRectF icoRect(r.left() + 14.0, r.center().y() - 10.0, 20.0, 20.0);
            FaustIcons::render(&p, icoRect, meta.icon, iconColor, isActive ? 2.0 : 1.75);

            QFont lblFont = font();
            if (!m_tokens.fontFamily.isEmpty()) {
                lblFont.setFamily(m_tokens.fontFamily);
            }
            lblFont.setPixelSize(13);
            lblFont.setWeight(isActive ? QFont::DemiBold : QFont::Medium);
            p.setFont(lblFont);
            p.setPen(textColor);
            p.drawText(QRectF(icoRect.right() + 12.0, r.top(), r.right() - icoRect.right() - 20.0, r.height()),
                       Qt::AlignLeft | Qt::AlignVCenter, tr(meta.label));
        } else {
            const QRectF icoRect(r.center().x() - 10.0, r.top() + 10.0, 20.0, 20.0);
            FaustIcons::render(&p, icoRect, meta.icon, iconColor, isActive ? 2.0 : 1.75);

            QFont capFont = font();
            if (!m_tokens.fontFamily.isEmpty()) {
                capFont.setFamily(m_tokens.fontFamily);
            }
            capFont.setPixelSize(10);
            capFont.setWeight(isActive ? QFont::DemiBold : QFont::Medium);
            p.setFont(capFont);
            p.setPen(textColor);
            p.drawText(QRectF(r.left() + 2.0, icoRect.bottom() + 4.0, r.width() - 4.0, 16.0),
                       Qt::AlignHCenter | Qt::AlignVCenter, tr(meta.label));
        }
    }

    // Bottom Account Mini-Card
    {
        const QRectF aRect = accountCardRect();
        const bool isHov = (m_hovered.zone == HitZone::AccountCard);
        const qreal r = qMin(static_cast<qreal>(m_tokens.controlRadius()), 12.0);
        p.setBrush(isHov ? m_tokens.surfaceHover : withAlpha(m_tokens.raisedBg, 130));
        p.setPen(QPen(isHov ? m_tokens.borderGlow : m_tokens.borderSubtle, 1.0));
        p.drawRoundedRect(aRect.adjusted(0.5, 0.5, -0.5, -0.5), r, r);

        const qreal faceSize = wide ? 30.0 : 28.0;
        const QRectF faceRect = wide ? QRectF(aRect.left() + 10.0, aRect.center().y() - faceSize * 0.5, faceSize, faceSize)
                                     : QRectF(aRect.center().x() - faceSize * 0.5, aRect.center().y() - faceSize * 0.5, faceSize, faceSize);

        if (!m_accountFace.isNull()) {
            p.save();
            QPainterPath clip;
            clip.addRoundedRect(faceRect, 7.0, 7.0);
            p.setClipPath(clip);
            p.drawPixmap(faceRect.toRect(), m_accountFace);
            p.restore();
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(withAlpha(m_tokens.borderSubtle, 160), 1.0));
            p.drawRoundedRect(faceRect, 7.0, 7.0);
        } else {
            p.setBrush(withAlpha(m_tokens.accent, 45));
            p.setPen(QPen(withAlpha(m_tokens.accent, 120), 1.0));
            p.drawRoundedRect(faceRect, 7.0, 7.0);
            FaustIcons::render(&p, faceRect.adjusted(6.0, 6.0, -6.0, -6.0), FaustIcons::Icon::User, m_tokens.textPrimary, 1.75);
        }

        // Live account status dot
        const QColor dotCol = m_accountStatusColor.isValid() ? m_accountStatusColor : m_tokens.textMuted;
        p.setBrush(dotCol);
        p.setPen(QPen(m_tokens.surfaceSolid, 1.5));
        p.drawEllipse(QPointF(faceRect.right() - 1.0, faceRect.bottom() - 1.0), 4.2, 4.2);

        if (wide) {
            QFont nameFont = font();
            nameFont.setPixelSize(12);
            nameFont.setWeight(QFont::DemiBold);
            p.setFont(nameFont);
            p.setPen(m_tokens.textPrimary);
            const QString name = m_accountName.isEmpty() ? tr("No Account") : m_accountName;
            const int availW = qMax(20, static_cast<int>(aRect.right() - faceRect.right() - 18.0));
            p.drawText(QRectF(faceRect.right() + 10.0, aRect.top() + 8.0, availW, 18.0),
                       Qt::AlignLeft | Qt::AlignVCenter, QFontMetrics(nameFont).elidedText(name, Qt::ElideRight, availW));

            QFont stFont = font();
            stFont.setPixelSize(10);
            stFont.setWeight(QFont::Normal);
            p.setFont(stFont);
            p.setPen(m_tokens.textMuted);
            const QString sub = m_accountStatusText.isEmpty() ? tr("Click to manage") : m_accountStatusText;
            p.drawText(QRectF(faceRect.right() + 10.0, aRect.top() + 26.0, availW, 16.0),
                       Qt::AlignLeft | Qt::AlignVCenter, QFontMetrics(stFont).elidedText(sub, Qt::ElideRight, availW));
        }
    }

    // Bottom Settings & More buttons
    auto drawBottomBtn = [&](const QRectF& rect, FaustIcons::Icon icon, const QString& label, bool hovered) {
        const qreal r = qMin(static_cast<qreal>(m_tokens.controlRadius()), 10.0);
        p.setBrush(hovered ? m_tokens.surfaceHover : withAlpha(m_tokens.raisedBg, 90));
        p.setPen(QPen(hovered ? m_tokens.borderGlow : m_tokens.borderSubtle, 1.0));
        p.drawRoundedRect(rect.adjusted(0.5, 0.5, -0.5, -0.5), r, r);

        const QColor fg = hovered ? m_tokens.textPrimary : m_tokens.textSecondary;
        if (wide) {
            const QRectF ir(rect.left() + 10.0, rect.center().y() - 8.0, 16.0, 16.0);
            FaustIcons::render(&p, ir, icon, fg, 1.75);
            QFont bf = font();
            bf.setPixelSize(11);
            bf.setWeight(QFont::Medium);
            p.setFont(bf);
            p.setPen(fg);
            p.drawText(QRectF(ir.right() + 6.0, rect.top(), rect.right() - ir.right() - 10.0, rect.height()),
                       Qt::AlignLeft | Qt::AlignVCenter, label);
        } else {
            FaustIcons::render(&p, QRectF(rect.center().x() - 8.0, rect.center().y() - 8.0, 16.0, 16.0), icon, fg, 1.75);
        }
    };

    drawBottomBtn(settingsBtnRect(), FaustIcons::Icon::Settings, tr("Settings"), m_hovered.zone == HitZone::SettingsBtn);
    drawBottomBtn(moreBtnRect(), FaustIcons::Icon::Menu, tr("More"), m_hovered.zone == HitZone::MoreBtn);
}
