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

#include "AccountsToolsPages.h"

#include <QDialog>
#include <QFontMetrics>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>
#include <QScrollArea>
#include <QVBoxLayout>
#include <algorithm>
#include <functional>

#include "Application.h"
#include "lan/LanShareService.h"
#include "meta/DirectMojangProvider.h"
#include "minecraft/auth/AccountList.h"
#include "minecraft/auth/MinecraftAccount.h"
#include "ui/motion/FaustAudio.h"
#include "ui/motion/HoverGlowCard.h"
#include "ui/motion/ToastNotification.h"
#include "ui/shell/DownloadSourceDialog.h"
#include "ui/shell/Skin3DWidget.h"
#include "ui/shell/TransparentScrollArea.h"
#include "ui/themes/FaustIcons.h"

namespace {

QColor withAlpha(const QColor& c, int alpha)
{
    QColor out = c;
    out.setAlpha(std::clamp(alpha, 0, 255));
    return out;
}

class HubActionBtn : public QWidget {
   public:
    HubActionBtn(FaustIcons::Icon icon, const QString& text, bool gradient, std::function<void()> onClick, QWidget* parent = nullptr)
        : QWidget(parent), m_icon(icon), m_text(text), m_gradient(gradient), m_onClick(std::move(onClick))
    {
        m_tokens = DesignTokens::current();
        setCursor(Qt::PointingHandCursor);
        setFixedHeight(36);
        QFont f = font();
        f.setPixelSize(12);
        f.setWeight(QFont::DemiBold);
        setFixedWidth(14 + 16 + 8 + QFontMetrics(f).horizontalAdvance(text) + 16);
    }
    void applyTokens(const DesignTokens& tokens) { m_tokens = tokens; update(); }
   protected:
    void enterEvent(QEnterEvent* /*event*/) override { m_hov = true; update(); }
    void leaveEvent(QEvent* /*event*/) override { m_hov = false; update(); }
    void mouseReleaseEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton && rect().contains(event->position().toPoint()) && m_onClick) {
            m_onClick();
            event->accept();
            return;
        }
        QWidget::mouseReleaseEvent(event);
    }
    void paintEvent(QPaintEvent* /*event*/) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        QColor fg;
        if (m_gradient) {
            QLinearGradient g(r.topLeft(), r.bottomRight());
            g.setColorAt(0.0, m_hov ? m_tokens.accent.lighter(112) : m_tokens.accent);
            g.setColorAt(1.0, m_hov ? m_tokens.accent2.lighter(112) : m_tokens.accent2);
            p.setBrush(g);
            p.setPen(QPen(withAlpha(Qt::white, m_hov ? 120 : 65), 1.0));
            fg = m_tokens.accentText;
        } else {
            p.setBrush(m_hov ? m_tokens.surfaceHover : m_tokens.surfaceGlass);
            p.setPen(QPen(m_hov ? m_tokens.borderGlow : m_tokens.borderSubtle, 1.0));
            fg = m_hov ? m_tokens.textPrimary : m_tokens.textSecondary;
        }
        p.drawRoundedRect(r, 12.0, 12.0);
        FaustIcons::render(&p, QRectF(14.0, (height() - 16.0) * 0.5, 16.0, 16.0), m_icon, fg, 1.85);
        QFont f = font();
        f.setPixelSize(12);
        f.setWeight(QFont::DemiBold);
        p.setFont(f);
        p.setPen(fg);
        p.drawText(QRectF(38.0, 0.0, width() - 48.0, height()), Qt::AlignLeft | Qt::AlignVCenter, m_text);
    }
   private:
    FaustIcons::Icon m_icon;
    QString m_text;
    bool m_gradient;
    std::function<void()> m_onClick;
    DesignTokens m_tokens;
    bool m_hov = false;
};

class AccountCardBody : public QWidget {
   public:
    AccountCardBody(const QPixmap& face, const QString& name, const QString& typeLabel,
                    const QString& statusLabel, const QColor& statusColor, bool isDefault,
                    const DesignTokens& tokens, QWidget* parent = nullptr)
        : QWidget(parent)
        , m_face(face)
        , m_name(name)
        , m_typeLabel(typeLabel)
        , m_statusLabel(statusLabel)
        , m_statusColor(statusColor)
        , m_isDefault(isDefault)
        , m_tokens(tokens)
    {
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
    }
   protected:
    void paintEvent(QPaintEvent* /*event*/) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);

        const QRectF faceR(18.0, (height() - 56.0) * 0.5, 56.0, 56.0);
        if (!m_face.isNull()) {
            p.save();
            QPainterPath clip;
            clip.addRoundedRect(faceR, 14.0, 14.0);
            p.setClipPath(clip);
            p.drawPixmap(faceR.toRect(), m_face);
            p.restore();
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(m_isDefault ? m_tokens.accent : m_tokens.borderSubtle, m_isDefault ? 1.8 : 1.0));
            p.drawRoundedRect(faceR, 14.0, 14.0);
        } else {
            p.setBrush(withAlpha(m_tokens.accent, 45));
            p.setPen(QPen(m_tokens.borderGlow, 1.0));
            p.drawRoundedRect(faceR, 14.0, 14.0);
            FaustIcons::render(&p, faceR.adjusted(14.0, 14.0, -14.0, -14.0), FaustIcons::Icon::User, m_tokens.textPrimary, 1.8);
        }

        const int textLeft = 88;
        const int avail = qMax(40, width() - textLeft - 20);

        QFont nf = font();
        nf.setPixelSize(15);
        nf.setWeight(QFont::DemiBold);
        p.setFont(nf);
        p.setPen(m_tokens.textPrimary);
        p.drawText(QRect(textLeft, 22, avail - (m_isDefault ? 28 : 0), 22), Qt::AlignLeft | Qt::AlignVCenter,
                   QFontMetrics(nf).elidedText(m_name, Qt::ElideRight, avail - (m_isDefault ? 28 : 0)));

        if (m_isDefault) {
            const QRectF checkR(width() - 36.0, 20.0, 20.0, 20.0);
            QLinearGradient g(checkR.topLeft(), checkR.bottomRight());
            g.setColorAt(0.0, m_tokens.accent);
            g.setColorAt(1.0, m_tokens.accent2);
            p.setBrush(g);
            p.setPen(Qt::NoPen);
            p.drawEllipse(checkR);
            FaustIcons::render(&p, checkR.adjusted(4.5, 4.5, -4.5, -4.5), FaustIcons::Icon::Check, m_tokens.accentText, 2.2);
        }

        int cx = textLeft;
        auto drawChip = [&](const QString& label, const QColor& col, bool dot) {
            QFont cf = font();
            cf.setPixelSize(11);
            cf.setWeight(QFont::Medium);
            const int cw = 10 + (dot ? 10 : 0) + QFontMetrics(cf).horizontalAdvance(label) + 10;
            const QRectF cr(cx, 54.0, cw, 22.0);
            p.setBrush(withAlpha(col, m_tokens.isDark ? 46 : 28));
            p.setPen(QPen(withAlpha(col, 120), 1.0));
            p.drawRoundedRect(cr, 11.0, 11.0);
            int tx = cx + 10;
            if (dot) {
                p.setBrush(col);
                p.setPen(Qt::NoPen);
                p.drawEllipse(QPointF(cx + 10.0, 65.0), 3.5, 3.5);
                tx += 10;
            }
            p.setFont(cf);
            p.setPen(m_tokens.isDark ? m_tokens.textPrimary : col.darker(145));
            p.drawText(QRectF(tx, 54.0, cw - (tx - cx) - 6.0, 22.0), Qt::AlignLeft | Qt::AlignVCenter, label);
            cx += cw + 6;
        };

        drawChip(m_typeLabel, m_tokens.accent2, false);
        drawChip(m_statusLabel, m_statusColor, true);
    }
   private:
    QPixmap m_face;
    QString m_name;
    QString m_typeLabel;
    QString m_statusLabel;
    QColor m_statusColor;
    bool m_isDefault;
    DesignTokens m_tokens;
};

class ToolTileBody : public QWidget {
   public:
    ToolTileBody(FaustIcons::Icon icon, const QString& title, const QString& desc, const QColor& tint,
                 const DesignTokens& tokens, QWidget* parent = nullptr)
        : QWidget(parent), m_icon(icon), m_title(title), m_desc(desc), m_tint(tint), m_tokens(tokens)
    {
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
    }
   protected:
    void paintEvent(QPaintEvent* /*event*/) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);

        const QRectF badge(16.0, (height() - 44.0) * 0.5, 44.0, 44.0);
        p.setBrush(withAlpha(m_tint, m_tokens.isDark ? 50 : 30));
        p.setPen(QPen(withAlpha(m_tint, 130), 1.0));
        p.drawRoundedRect(badge, 12.0, 12.0);
        FaustIcons::render(&p, badge.adjusted(11.0, 11.0, -11.0, -11.0), m_icon, m_tint, 1.85);

        const int tl = 74;
        const int tw = qMax(40, width() - tl - 16);

        QFont tf = font();
        tf.setPixelSize(13);
        tf.setWeight(QFont::DemiBold);
        p.setFont(tf);
        p.setPen(m_tokens.textPrimary);
        p.drawText(QRect(tl, 18, tw, 20), Qt::AlignLeft | Qt::AlignVCenter,
                   QFontMetrics(tf).elidedText(m_title, Qt::ElideRight, tw));

        QFont df = font();
        df.setPixelSize(11);
        df.setWeight(QFont::Normal);
        p.setFont(df);
        p.setPen(m_tokens.textMuted);
        p.drawText(QRect(tl, 40, tw, 30), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, m_desc);
    }
   private:
    FaustIcons::Icon m_icon;
    QString m_title;
    QString m_desc;
    QColor m_tint;
    DesignTokens m_tokens;
};

class DownloadSourceBannerBody : public QWidget {
   public:
    DownloadSourceBannerBody(bool directMode, const QString& titleText, const QString& activeModeLabel,
                             const QString& descText, const QString& actionText,
                             const DesignTokens& tokens, QWidget* parent = nullptr)
        : QWidget(parent),
          m_directMode(directMode),
          m_titleText(titleText),
          m_activeModeLabel(activeModeLabel),
          m_descText(descText),
          m_actionText(actionText),
          m_tokens(tokens)
    {
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
    }

   protected:
    void paintEvent(QPaintEvent* /*event*/) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);

        const QColor hair = withAlpha(m_tokens.textPrimary, m_tokens.isDark ? 22 : 20);
        const QColor dotColor = m_directMode ? m_tokens.positive : m_tokens.accent;

        // Neutral icon tile: 44x44 at (20, 20), radius 10px
        const QRectF iconTile(20.5, 20.5, 43.0, 43.0);
        p.setBrush(m_tokens.raisedBg);
        p.setPen(QPen(hair, 1.0));
        p.drawRoundedRect(iconTile, 10.0, 10.0);
        FaustIcons::render(&p, QRectF(33.0, 33.0, 18.0, 18.0), FaustIcons::Icon::Download, m_tokens.textSecondary, 1.5);

        QFont actionFont = font();
        actionFont.setPixelSize(12);
        actionFont.setWeight(QFont::Medium);
        const QFontMetrics actionFm(actionFont);

        const bool showActionLabel = width() >= 480;
        const int actionLabelW = actionFm.horizontalAdvance(m_actionText);
        const int rightReserve = showActionLabel ? (20 + 14 + 6 + actionLabelW + 16) : (20 + 14 + 12);
        const int textLeft = 80;
        const int textAvail = qMax(40, width() - textLeft - rightReserve);

        // Line 1 (y=20, h=20): title only, no pill
        QFont titleFont = font();
        titleFont.setPixelSize(14);
        titleFont.setWeight(QFont::Medium);
        const QFontMetrics titleFm(titleFont);
        p.setFont(titleFont);
        p.setPen(m_tokens.textPrimary);
        p.drawText(QRect(textLeft, 20, textAvail, 20), Qt::AlignLeft | Qt::AlignVCenter,
                   titleFm.elidedText(m_titleText, Qt::ElideRight, textAvail));

        // Line 2 (y=44, h=18): 6x6 solid semantic dot + 6px gap + mode + muted middot suffix
        const QRectF dotRect(static_cast<qreal>(textLeft), 50.0, 6.0, 6.0);
        p.setPen(Qt::NoPen);
        p.setBrush(dotColor);
        p.drawEllipse(dotRect);

        QFont metaFont = font();
        metaFont.setPixelSize(12);
        metaFont.setWeight(QFont::Normal);
        const QFontMetrics metaFm(metaFont);
        p.setFont(metaFont);

        const int modeX = textLeft + 6 + 6;
        const int modeAvail = qMax(0, width() - modeX - rightReserve);
        if (modeAvail > 0) {
            const int modeW = metaFm.horizontalAdvance(m_activeModeLabel);
            const int modeDrawW = qMin(modeW, modeAvail);
            p.setPen(m_tokens.textSecondary);
            p.drawText(QRect(modeX, 44, modeDrawW, 18), Qt::AlignLeft | Qt::AlignVCenter,
                       metaFm.elidedText(m_activeModeLabel, Qt::ElideRight, modeDrawW));

            const int suffixX = modeX + modeDrawW;
            const int suffixAvail = modeAvail - modeDrawW;
            if (suffixAvail > 0) {
                const QString suffix = QString::fromUtf8(" \xC2\xB7 ") + m_descText;
                p.setPen(m_tokens.textMuted);
                p.drawText(QRect(suffixX, 44, suffixAvail, 18), Qt::AlignLeft | Qt::AlignVCenter,
                           metaFm.elidedText(suffix, Qt::ElideRight, suffixAvail));
            }
        }

        // Right action: plain quiet "Configure" label (brightens subtly on hover) + 14x14 ChevronRight
        const qreal chevX = static_cast<qreal>(width() - 20 - 14);
        const qreal chevY = (static_cast<qreal>(height()) - 14.0) * 0.5;
        if (showActionLabel) {
            qreal hov = 0.0;
            if (const auto* card = qobject_cast<const HoverGlowCard*>(parentWidget())) {
                hov = std::clamp(card->hoverProgress(), 0.0, 1.0);
            }
            const auto lerpCh = [hov](int a, int b) {
                return std::clamp(static_cast<int>(a + (b - a) * hov + 0.5), 0, 255);
            };
            const QColor baseFg = m_tokens.textSecondary;
            const QColor hoverFg = m_tokens.textPrimary;
            const QColor actionColor(
                lerpCh(baseFg.red(), hoverFg.red()),
                lerpCh(baseFg.green(), hoverFg.green()),
                lerpCh(baseFg.blue(), hoverFg.blue()),
                lerpCh(baseFg.alpha(), hoverFg.alpha()));

            p.setFont(actionFont);
            p.setPen(actionColor);
            const qreal labelX = chevX - 6.0 - static_cast<qreal>(actionLabelW);
            p.drawText(QRectF(labelX, 0.0, static_cast<qreal>(actionLabelW), static_cast<qreal>(height())),
                       Qt::AlignRight | Qt::AlignVCenter, m_actionText);
        }

        FaustIcons::render(&p, QRectF(chevX, chevY, 14.0, 14.0),
                           FaustIcons::Icon::ChevronRight, m_tokens.textMuted, 1.5);
    }

   private:
    bool m_directMode = false;
    QString m_titleText;
    QString m_activeModeLabel;
    QString m_descText;
    QString m_actionText;
    DesignTokens m_tokens;
};

class SkinShowcaseCard : public QWidget {
   public:
    explicit SkinShowcaseCard(QWidget* parent = nullptr) : QWidget(parent)
    {
        m_tokens = DesignTokens::current();
        setAutoFillBackground(false);
        setFixedWidth(290);
        setMinimumHeight(424);
        setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
    }

    void applyTokens(const DesignTokens& tokens)
    {
        m_tokens = tokens;
        update();
    }

   protected:
    void paintEvent(QPaintEvent* /*event*/) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);

        const qreal r = static_cast<qreal>(m_tokens.baseRadius == 0 ? 0 : qBound(12, m_tokens.cardRadius() + 4, 24));
        const QRectF bg = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);

        QColor glass = m_tokens.surfaceGlass;
        if (glass.alpha() < 165) {
            glass.setAlpha(m_tokens.isDark ? 185 : 220);
        }

        QPainterPath clip;
        clip.addRoundedRect(bg, r, r);

        p.save();
        p.setClipPath(clip);
        p.fillRect(bg, glass);

        // Soft ambient studio glow behind the 3D character
        QRadialGradient topAura(QPointF(bg.center().x(), bg.top() + bg.height() * 0.42), bg.width() * 0.72);
        topAura.setColorAt(0.0, withAlpha(m_tokens.accent, m_tokens.isDark ? 52 : 28));
        topAura.setColorAt(0.55, withAlpha(m_tokens.accent2, m_tokens.isDark ? 24 : 14));
        topAura.setColorAt(1.0, Qt::transparent);
        p.fillRect(bg, topAura);
        p.restore();

        // Frosted accent rim
        QLinearGradient rim(bg.topLeft(), bg.bottomRight());
        rim.setColorAt(0.0, withAlpha(m_tokens.accent, m_tokens.isDark ? 125 : 95));
        rim.setColorAt(0.5, m_tokens.borderSubtle);
        rim.setColorAt(1.0, withAlpha(m_tokens.accent2, m_tokens.isDark ? 125 : 95));
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QBrush(rim), 1.1));
        p.drawRoundedRect(bg, r, r);

        // Crisp top specular highlight line
        QLinearGradient topEdge(bg.topLeft(), bg.topRight());
        topEdge.setColorAt(0.0, Qt::transparent);
        topEdge.setColorAt(0.3, withAlpha(m_tokens.accent, 145));
        topEdge.setColorAt(0.7, withAlpha(m_tokens.accent2, 145));
        topEdge.setColorAt(1.0, Qt::transparent);
        p.setPen(QPen(QBrush(topEdge), 1.4));
        p.drawLine(QPointF(bg.left() + r, bg.top() + 0.5), QPointF(bg.right() - r, bg.top() + 0.5));
    }

   private:
    DesignTokens m_tokens;
};

void clearLayout(QLayout* lay)
{
    if (!lay) {
        return;
    }
    while (QLayoutItem* item = lay->takeAt(0)) {
        if (QWidget* w = item->widget()) {
            w->deleteLater();
        }
        delete item;
    }
}

}  // namespace

// ======================== AccountsPage ========================

AccountsPage::AccountsPage(QWidget* parent) : QWidget(parent)
{
    m_tokens = DesignTokens::current();
    setAutoFillBackground(false);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(28, 18, 28, 16);
    root->setSpacing(14);

    auto* header = new QHBoxLayout;
    header->setSpacing(12);

    m_title = new QLabel(tr("Accounts"), this);
    header->addWidget(m_title);

    m_countPill = new QLabel(QStringLiteral("0"), this);
    m_countPill->setFixedHeight(26);
    m_countPill->setAlignment(Qt::AlignCenter);
    header->addWidget(m_countPill);

    header->addStretch(1);

    m_skinsBtn = new HubActionBtn(FaustIcons::Icon::User, tr("Manage Skins"), false,
                                  [this] { emit manageSkinsClicked(); }, this);
    header->addWidget(m_skinsBtn);

    m_manageBtn = new HubActionBtn(FaustIcons::Icon::Plus, tr("Manage Accounts"), true,
                                   [this] { emit manageAccountsClicked(); }, this);
    header->addWidget(m_manageBtn);

    root->addLayout(header);

    auto* split = new QHBoxLayout;
    split->setContentsMargins(0, 0, 0, 0);
    split->setSpacing(18);

    // Left: Glowing frosted 3D Character Showcase Card (~290px fixed width)
    auto* showcase = new SkinShowcaseCard(this);
    m_showcaseCard = showcase;
    auto* showcaseLay = new QVBoxLayout(showcase);
    showcaseLay->setContentsMargins(14, 14, 14, 12);
    showcaseLay->setSpacing(8);

    auto* showcaseTop = new QHBoxLayout;
    showcaseTop->setSpacing(8);

    m_showcaseBadge = new QLabel(tr("Active Skin"), showcase);
    m_showcaseBadge->setFixedHeight(22);
    m_showcaseBadge->setAlignment(Qt::AlignCenter);
    showcaseTop->addWidget(m_showcaseBadge);

    showcaseTop->addStretch(1);

    m_showcaseType = new QLabel(tr("3D Preview"), showcase);
    m_showcaseType->setFixedHeight(22);
    m_showcaseType->setAlignment(Qt::AlignCenter);
    showcaseTop->addWidget(m_showcaseType);

    showcaseLay->addLayout(showcaseTop);

    m_skin3D = new Skin3DWidget(showcase);
    m_skin3D->setMinimumHeight(380);
    m_skin3D->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    m_skin3D->setAutoRotate(true);
    showcaseLay->addWidget(m_skin3D, 1);

    split->addWidget(showcase, 0);

    // Right: Fluid scrollable grid of account cards
    m_scroll = new TransparentScrollArea(this);
    m_scroll->setWidgetResizable(true);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    m_container = new QWidget(m_scroll);
    m_container->setAutoFillBackground(false);
    m_grid = new QGridLayout(m_container);
    m_grid->setContentsMargins(0, 4, 8, 20);
    m_grid->setHorizontalSpacing(14);
    m_grid->setVerticalSpacing(14);
    m_grid->setAlignment(Qt::AlignTop | Qt::AlignLeft);

    m_scroll->setWidget(m_container);
    split->addWidget(m_scroll, 1);

    root->addLayout(split, 1);

    applyDesignTokens(m_tokens);
}

void AccountsPage::paintEvent(QPaintEvent* /*event*/) {}

void AccountsPage::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    const int cols = calculateColumns();
    if (cols != m_lastCols) {
        refreshAccounts();
    }
}

int AccountsPage::calculateColumns() const
{
    constexpr int cardW = 308;
    constexpr int showcaseReserve = 290 + 18;
    const int avail = qMax(cardW, width() - 68 - showcaseReserve);
    return qMax(1, (avail + 14) / (cardW + 14));
}

void AccountsPage::applyDesignTokens(const DesignTokens& tokens)
{
    m_tokens = tokens;

    QFont tf = font();
    if (!tokens.fontFamily.isEmpty()) {
        tf.setFamily(tokens.fontFamily);
    }
    tf.setPixelSize(26);
    tf.setWeight(QFont::Bold);
    m_title->setFont(tf);
    m_title->setStyleSheet(QStringLiteral("color: %1; background: transparent;").arg(tokens.textPrimary.name()));

    m_countPill->setStyleSheet(
        QStringLiteral(
            "QLabel { background-color: %1; color: %2; border: 1px solid %3; "
            "border-radius: 13px; padding: 0px 10px; font-size: 11px; font-weight: 600; }")
            .arg(tokens.surfaceGlass.name(QColor::HexArgb), tokens.textSecondary.name(), tokens.borderSubtle.name(QColor::HexArgb)));

    if (auto* sb = dynamic_cast<HubActionBtn*>(m_skinsBtn)) {
        sb->applyTokens(tokens);
    }
    if (auto* mb = dynamic_cast<HubActionBtn*>(m_manageBtn)) {
        mb->applyTokens(tokens);
    }
    if (auto* sc = dynamic_cast<SkinShowcaseCard*>(m_showcaseCard)) {
        sc->applyTokens(tokens);
    }
    if (m_showcaseBadge) {
        m_showcaseBadge->setStyleSheet(
            QStringLiteral(
                "QLabel { background-color: %1; color: %2; border: 1px solid %3; "
                "border-radius: 11px; padding: 0px 9px; font-size: 10px; font-weight: 600; }")
                .arg(withAlpha(tokens.accent, tokens.isDark ? 48 : 28).name(QColor::HexArgb),
                     tokens.isDark ? tokens.textPrimary.name() : tokens.accent.darker(150).name(),
                     withAlpha(tokens.accent, 115).name(QColor::HexArgb)));
    }
    if (m_showcaseType) {
        m_showcaseType->setStyleSheet(
            QStringLiteral(
                "QLabel { color: %1; background: transparent; font-size: 10px; font-weight: 500; padding: 0px 4px; }")
                .arg(tokens.textMuted.name()));
    }
    if (m_skin3D) {
        m_skin3D->applyDesignTokens(tokens);
    }

    refreshAccounts();
}

void AccountsPage::refreshShowcase()
{
    if (!m_skin3D) {
        return;
    }
    auto* accounts = APPLICATION->accounts();
    const MinecraftAccountPtr defaultAcc = accounts ? accounts->defaultAccount() : MinecraftAccountPtr();
    if (defaultAcc) {
        const auto* accData = defaultAcc->accountData();
        const QByteArray skinBytes = accData ? accData->minecraftProfile.skin.data : QByteArray();
        const bool slimArms = accData && (accData->minecraftProfile.skin.variant.compare(QStringLiteral("SLIM"), Qt::CaseInsensitive) == 0);
        m_skin3D->setSkinData(skinBytes, slimArms);
        m_skin3D->setPlayerName(defaultAcc->displayName());
        if (m_showcaseType) {
            const QString modelLabel = slimArms ? tr("Slim") : tr("Classic");
            const QString typeLabel = (defaultAcc->accountType() == AccountType::MSA) ? tr("Microsoft") : tr("Offline");
            m_showcaseType->setText(QStringLiteral("%1 · %2").arg(typeLabel, modelLabel));
        }
        if (m_showcaseBadge) {
            m_showcaseBadge->setText(defaultAcc->isInUse() ? tr("In Game") : tr("Active"));
        }
    } else {
        m_skin3D->setSkinData(QByteArray(), false);
        m_skin3D->setPlayerName(tr("No Account"));
        if (m_showcaseBadge) {
            m_showcaseBadge->setText(tr("Preview"));
        }
        if (m_showcaseType) {
            m_showcaseType->setText(tr("Classic"));
        }
    }
}

void AccountsPage::refreshAccounts()
{
    refreshShowcase();
    clearLayout(m_grid);
    auto* accounts = APPLICATION->accounts();
    if (!accounts) {
        return;
    }
    const int count = accounts->count();
    m_countPill->setText(QString::number(count));
    const MinecraftAccountPtr defaultAcc = accounts->defaultAccount();

    const int cols = calculateColumns();
    m_lastCols = cols;

    if (count == 0) {
        auto* emptyLbl = new QLabel(tr("No accounts added yet. Click \"Manage Accounts\" to sign in with Microsoft or add an offline profile."),
                                    m_container);
        emptyLbl->setWordWrap(true);
        emptyLbl->setStyleSheet(QStringLiteral("color: %1; font-size: 14px; padding: 32px 8px; background: transparent;")
                                    .arg(m_tokens.textSecondary.name()));
        m_grid->addWidget(emptyLbl, 0, 0, 1, cols);
        return;
    }

    for (int i = 0; i < count; ++i) {
        MinecraftAccountPtr acc = accounts->at(i);
        const bool isDefault = (acc == defaultAcc);

        QString statusText = tr("Ready");
        QColor statusColor = m_tokens.positive;
        if (acc->isInUse()) {
            statusText = tr("In Game");
            statusColor = m_tokens.positive;
        } else {
            switch (acc->accountState()) {
                case AccountState::Online:
                    statusText = isDefault ? tr("Active") : tr("Online");
                    statusColor = m_tokens.positive;
                    break;
                case AccountState::Offline:
                    statusText = tr("Offline");
                    statusColor = m_tokens.warning;
                    break;
                case AccountState::Expired:
                case AccountState::Errored:
                case AccountState::Gone:
                    statusText = tr("Needs Sign-in");
                    statusColor = m_tokens.danger;
                    break;
                case AccountState::Working:
                    statusText = tr("Refreshing");
                    statusColor = m_tokens.accent2;
                    break;
                case AccountState::Disabled:
                    statusText = tr("Disabled");
                    statusColor = m_tokens.textMuted;
                    break;
                case AccountState::Unchecked:
                default:
                    statusText = isDefault ? tr("Active") : tr("Ready");
                    statusColor = isDefault ? m_tokens.positive : m_tokens.textSecondary;
                    break;
            }
        }

        const QString typeLabel = (acc->accountType() == AccountType::MSA) ? tr("Microsoft") : tr("Offline");
        auto* card = new HoverGlowCard(m_container);
        card->setFixedSize(308, 96);
        card->setSelected(isDefault);
        card->applyDesignTokens(m_tokens);

        auto* lay = new QVBoxLayout(card);
        lay->setContentsMargins(0, 0, 0, 0);
        lay->addWidget(new AccountCardBody(acc->getFace(56, 56), acc->displayName(), typeLabel, statusText, statusColor, isDefault, m_tokens, card));

        connect(card, &HoverGlowCard::clicked, this, [this, acc] {
            APPLICATION->accounts()->setDefaultAccount(acc);
            FaustAudio::play(FaustAudio::Sound::Click);
            ToastNotification::showMessage(window(), tr("Active account: %1").arg(acc->displayName()), ToastKind::Success, 2200);
            refreshAccounts();
        });

        m_grid->addWidget(card, i / cols, i % cols);
    }
}

// ======================== ToolsPage ========================

ToolsPage::ToolsPage(QWidget* parent) : QWidget(parent)
{
    m_tokens = DesignTokens::current();
    setAutoFillBackground(false);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(28, 18, 28, 16);
    root->setSpacing(12);

    m_title = new QLabel(tr("Tools & Hub"), this);
    root->addWidget(m_title);

    m_scroll = new TransparentScrollArea(this);
    m_scroll->setWidgetResizable(true);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    m_container = new QWidget(m_scroll);
    m_container->setAutoFillBackground(false);
    m_body = new QVBoxLayout(m_container);
    m_body->setContentsMargins(0, 4, 10, 24);
    m_body->setSpacing(18);
    m_scroll->setWidget(m_container);
    root->addWidget(m_scroll, 1);

    connect(FaustLan::LanShareService::instance(), &FaustLan::LanShareService::sessionChanged, this, [this] { rebuildHub(); });

    applyDesignTokens(m_tokens);
}

void ToolsPage::paintEvent(QPaintEvent* /*event*/) {}

void ToolsPage::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    const int cols = calculateColumns();
    if (cols != m_lastCols) {
        rebuildHub();
    }
}

int ToolsPage::calculateColumns() const
{
    constexpr int cardW = 248;
    const int avail = qMax(cardW, width() - 78);
    return qMax(1, (avail + 12) / (cardW + 12));
}

void ToolsPage::applyDesignTokens(const DesignTokens& tokens)
{
    m_tokens = tokens;
    QFont tf = font();
    if (!tokens.fontFamily.isEmpty()) {
        tf.setFamily(tokens.fontFamily);
    }
    tf.setPixelSize(26);
    tf.setWeight(QFont::Bold);
    m_title->setFont(tf);
    m_title->setStyleSheet(QStringLiteral("color: %1; background: transparent;").arg(tokens.textPrimary.name()));
    rebuildHub();
}

void ToolsPage::rebuildHub()
{
    while (QLayoutItem* item = m_body->takeAt(0)) {
        if (QLayout* sub = item->layout()) {
            clearLayout(sub);
        } else if (QWidget* w = item->widget()) {
            w->deleteLater();
        }
        delete item;
    }

    const int cols = calculateColumns();
    m_lastCols = cols;

    // Featured Download Source card spanning the hub grid width
    {
        const bool directMode = Meta::DirectMojangProvider::isDirectMode();
        const QString activeModeLabel = directMode ? tr("Mojang Direct") : tr("Prism Meta");
        const QString descText = tr("Manifest v2 and loader endpoints");
        const QColor sourceTint = directMode ? m_tokens.positive : m_tokens.accent;
        const int featuredW = cols * 248 + (cols - 1) * 12;

        auto* sourceCard = new HoverGlowCard(m_container);
        sourceCard->setFixedSize(featuredW, 84);
        sourceCard->setAccentOverride(sourceTint, m_tokens.accent2);
        sourceCard->applyDesignTokens(m_tokens);

        auto* sourceLay = new QVBoxLayout(sourceCard);
        sourceLay->setContentsMargins(0, 0, 0, 0);
        sourceLay->addWidget(new DownloadSourceBannerBody(directMode, tr("Download Source"), activeModeLabel,
                                                          descText, tr("Configure"), m_tokens, sourceCard));

        connect(sourceCard, &HoverGlowCard::clicked, this, [this] {
            FaustAudio::play(FaustAudio::Sound::Click);
            DownloadSourceDialog dlg(window());
            if (dlg.exec() == QDialog::Accepted) {
                const bool changed = dlg.modeChanged();
                const QString updatedLabel = Meta::DirectMojangProvider::isDirectMode()
                                                 ? tr("Official Mojang Direct (Manifest v2)")
                                                 : tr("Prism Meta (Default)");
                rebuildHub();
                if (changed) {
                    ToastNotification::showMessage(window(), tr("Download source updated: %1").arg(updatedLabel), ToastKind::Success, 2800);
                } else {
                    ToastNotification::showMessage(window(), tr("Download source settings saved"), ToastKind::Success, 2200);
                }
            }
        });

        m_body->addWidget(sourceCard, 0, Qt::AlignLeft);
    }

    struct HubItem {
        FaustIcons::Icon icon;
        QString title;
        QString desc;
        QColor tint;
        std::function<void()> action;
    };

    auto addGroup = [&](const QString& heading, const QList<HubItem>& items) {
        auto* hLbl = new QLabel(heading, m_container);
        hLbl->setStyleSheet(QStringLiteral("color: %1; font-size: 13px; font-weight: 600; background: transparent;")
                                .arg(m_tokens.textSecondary.name()));
        m_body->addWidget(hLbl);

        auto* grid = new QGridLayout;
        grid->setHorizontalSpacing(12);
        grid->setVerticalSpacing(12);
        grid->setAlignment(Qt::AlignTop | Qt::AlignLeft);

        for (int i = 0; i < items.size(); ++i) {
            const auto& item = items[i];
            auto* card = new HoverGlowCard(m_container);
            card->setFixedSize(248, 84);
            card->setAccentOverride(item.tint, m_tokens.accent2);
            card->applyDesignTokens(m_tokens);

            auto* lay = new QVBoxLayout(card);
            lay->setContentsMargins(0, 0, 0, 0);
            lay->addWidget(new ToolTileBody(item.icon, item.title, item.desc, item.tint, m_tokens, card));

            auto fn = item.action;
            connect(card, &HoverGlowCard::clicked, this, [fn] {
                if (fn) {
                    fn();
                }
            });
            grid->addWidget(card, i / cols, i % cols);
        }
        m_body->addLayout(grid);
    };

    const auto lanSession = FaustLan::LanShareService::instance()->session();
    const bool lanHosting = lanSession.active && lanSession.lanPort > 0;
    const QString lanSubtitle = lanHosting ? tr("Hosting :%1").arg(lanSession.lanPort) : tr("Host or join LAN worlds");
    const QColor lanTint = lanHosting ? m_tokens.positive : m_tokens.accent2;

    addGroup(tr("Discover & Manage"), {
        { FaustIcons::Icon::User, tr("Play Together"), lanSubtitle, lanTint, [this] { emit lanShareClicked(); } },
        { FaustIcons::Icon::Export, tr("Shared Packs"), tr("Invite codes, updates & rollback"), m_tokens.positive, [this] { emit sharedPacksClicked(); } },
        { FaustIcons::Icon::Plus, tr("New Instance"), tr("Create vanilla or import modpacks"), m_tokens.accent, [this] { emit addInstanceClicked(); } },
        { FaustIcons::Icon::Settings, tr("Launcher Settings"), tr("Java, memory, network & defaults"), m_tokens.accent2, [this] { emit openSettingsClicked(); } },
        { FaustIcons::Icon::Console, tr("Global Console"), tr("Inspect launcher logs & errors"), m_tokens.positive, [this] { emit openGlobalLogClicked(); } },
        { FaustIcons::Icon::News, tr("News & Releases"), tr("Read latest Prism updates & posts"), m_tokens.warning, [this] { emit openNewsClicked(); } },
        { FaustIcons::Icon::Refresh, tr("Refresh Instances"), tr("Rescan instance folders from disk"), m_tokens.accent, [this] { emit refreshInstancesClicked(); } },
    });

    addGroup(tr("Quick Folders"), {
        { FaustIcons::Icon::Folder, tr("Instances Folder"), tr("Open all installed instances"), m_tokens.accent, [this] { emit openInstancesFolderClicked(); } },
        { FaustIcons::Icon::Mods, tr("Central Mods"), tr("Quick-access shared mods folder"), m_tokens.accent2, [this] { emit openCentralModsFolderClicked(); } },
        { FaustIcons::Icon::Console, tr("Logs Folder"), tr("Browse saved launcher log files"), m_tokens.warning, [this] { emit openLogsFolderClicked(); } },
        { FaustIcons::Icon::Cpu, tr("Java Folder"), tr("View auto-downloaded Java runtimes"), m_tokens.positive, [this] { emit openJavaFolderClicked(); } },
    });

    addGroup(tr("Launcher"), {
        { FaustIcons::Icon::Download, tr("Check Updates"), tr("Look for newer launcher builds"), m_tokens.accent, [this] { emit checkUpdatesClicked(); } },
        { FaustIcons::Icon::Reset, tr("Undo Delete"), tr("Restore last trashed instance"), m_tokens.warning, [this] { emit undoTrashClicked(); } },
        { FaustIcons::Icon::External, tr("Wiki & Docs"), tr("Open online documentation"), m_tokens.accent2, [this] { emit openWikiClicked(); } },
        { FaustIcons::Icon::Info, tr("About"), tr("Version info and contributors"), m_tokens.positive, [this] { emit openAboutClicked(); } },
        { FaustIcons::Icon::Keyboard, tr("Classic Prism UI"), tr("Switch to legacy toolbar layout"), m_tokens.danger, [this] { emit toggleLegacyModeClicked(); } },
    });

    m_body->addStretch(1);
}
