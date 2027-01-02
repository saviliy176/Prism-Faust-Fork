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

#include "LanShareDialog.h"

#include <QClipboard>
#include <QComboBox>
#include <QEasingCurve>
#include <QEnterEvent>
#include <QEvent>
#include <QFont>
#include <QFontMetrics>
#include <QGridLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QPainterPath>
#include <QResizeEvent>
#include <QScreen>
#include <QScrollArea>
#include <QShowEvent>
#include <QSignalBlocker>
#include <QSizePolicy>
#include <QStackedWidget>
#include <QVBoxLayout>
#include <QVariantAnimation>
#include <algorithm>
#include <functional>

#include "Application.h"
#include "InstanceList.h"
#include "lan/LanInvite.h"
#include "lan/LanShareService.h"
#include "minecraft/MinecraftInstance.h"
#include "minecraft/PackProfile.h"
#include "ui/motion/FaustAudio.h"
#include "ui/motion/ToastNotification.h"
#include "ui/shell/DwmTitleBar.h"
#include "ui/themes/DesignTokens.h"
#include "ui/themes/FaustIcons.h"

namespace {

constexpr int kDialogWidth = 760;
constexpr int kDialogHeight = 580;
constexpr int kScreenMargin = 48;
constexpr int kPanelRadius = 12;
constexpr int kControlRadius = 8;

struct InstanceEntry {
    QString id;
    QString name;
    QString mcVersion;
    QString loader;
};

QColor withAlpha(const QColor& c, int alpha)
{
    QColor out = c;
    out.setAlpha(std::clamp(alpha, 0, 255));
    return out;
}

QColor lerpColor(const QColor& a, const QColor& b, qreal t)
{
    const qreal k = std::clamp(t, 0.0, 1.0);
    return QColor(qRound(a.red() + (b.red() - a.red()) * k),
                  qRound(a.green() + (b.green() - a.green()) * k),
                  qRound(a.blue() + (b.blue() - a.blue()) * k),
                  qRound(a.alpha() + (b.alpha() - a.alpha()) * k));
}

QColor baseDeep(const DesignTokens& tokens)
{
    return tokens.bgDeep.isValid() ? tokens.bgDeep : (tokens.isDark ? QColor(QStringLiteral("#0B1018")) : QColor(QStringLiteral("#F0F4FA")));
}

QColor baseSurface(const DesignTokens& tokens)
{
    return tokens.surfaceSolid.isValid() ? tokens.surfaceSolid : tokens.cardBg;
}

QColor baseRaised(const DesignTokens& tokens)
{
    return tokens.raisedBg.isValid() ? tokens.raisedBg : baseSurface(tokens);
}

QColor hairColor(const DesignTokens& tokens)
{
    return withAlpha(tokens.textPrimary, tokens.isDark ? 22 : 20);
}

QColor hoverHairColor(const DesignTokens& tokens)
{
    return withAlpha(tokens.textPrimary, tokens.isDark ? 42 : 36);
}

QColor neutralSecondary(const DesignTokens& tokens)
{
    return withAlpha(tokens.textPrimary, tokens.isDark ? 182 : 185);
}

QColor tonedStatusText(const QColor& base, const QColor& bg, bool isDark)
{
    if (!base.isValid() || !bg.isValid()) {
        return base;
    }
    QColor c = base;
    if (DesignTokens::contrastRatio(c, bg) >= 4.5) {
        return c;
    }
    for (int i = 0; i < 12; ++i) {
        c = isDark ? c.lighter(112) : c.darker(112);
        if (DesignTokens::contrastRatio(c, bg) >= 4.5) {
            return c;
        }
    }
    return isDark ? QColor(QStringLiteral("#F2F3F5")) : QColor(QStringLiteral("#111316"));
}

QFont makeUiFont(const DesignTokens& tokens, int pixelSize, QFont::Weight weight = QFont::Normal)
{
    QFont f;
    if (!tokens.fontFamily.isEmpty()) {
        f.setFamily(tokens.fontFamily);
    }
    f.setPixelSize(std::max(11, pixelSize));
    f.setWeight(weight);
    return f;
}

QFont makeMonoFont(const DesignTokens& tokens, int pixelSize, QFont::Weight weight = QFont::Normal)
{
    QFont f;
    if (!tokens.monoFontFamily.isEmpty()) {
        f.setFamily(tokens.monoFontFamily);
    } else {
        f.setFamily(QStringLiteral("Cascadia Code"));
        f.setStyleHint(QFont::Monospace);
    }
    f.setPixelSize(std::max(11, pixelSize));
    f.setWeight(weight);
    f.setFeature(QFont::Tag("tnum"), 1);
    return f;
}

int animDuration(const DesignTokens& tokens, int baseMs)
{
    if (tokens.reducedMotion || tokens.animationSpeed <= 0.0) {
        return 0;
    }
    return std::max(40, qRound(baseMs / std::clamp(tokens.animationSpeed, 0.25, 3.0)));
}

QString cssRgba(const QColor& c)
{
    return QStringLiteral("rgba(%1, %2, %3, %4)").arg(c.red()).arg(c.green()).arg(c.blue()).arg(c.alpha());
}

void drawStatusDot(QPainter& p, const QPointF& center, const QColor& color, qreal diameter = 6.0)
{
    p.save();
    p.setPen(Qt::NoPen);
    p.setBrush(color);
    const qreal r = diameter * 0.5;
    p.drawEllipse(center, r, r);
    p.restore();
}

InstanceEntry readInstanceEntry(MinecraftInstance* inst)
{
    InstanceEntry entry;
    if (!inst) {
        return entry;
    }
    entry.id = inst->id();
    entry.name = inst->name();
    if (PackProfile* profile = inst->getPackProfile()) {
        entry.mcVersion = profile->getComponentVersion(QStringLiteral("net.minecraft"));
        if (!profile->getComponentVersion(QStringLiteral("net.neoforged")).isEmpty()) {
            entry.loader = QStringLiteral("NeoForge");
        } else if (!profile->getComponentVersion(QStringLiteral("net.minecraftforge")).isEmpty()) {
            entry.loader = QStringLiteral("Forge");
        } else if (!profile->getComponentVersion(QStringLiteral("org.quiltmc.quilt-loader")).isEmpty()) {
            entry.loader = QStringLiteral("Quilt");
        } else if (!profile->getComponentVersion(QStringLiteral("net.fabricmc.fabric-loader")).isEmpty()) {
            entry.loader = QStringLiteral("Fabric");
        } else {
            entry.loader = QStringLiteral("Vanilla");
        }
    }
    return entry;
}

QString modeDisplayName(const QString& mode)
{
    const QString key = mode.trimmed().toLower();
    if (key == QStringLiteral("upnp")) {
        return QStringLiteral("UPnP");
    }
    if (key == QStringLiteral("ipv6")) {
        return QStringLiteral("IPv6");
    }
    if (key == QStringLiteral("radmin")) {
        return QStringLiteral("Radmin VPN");
    }
    if (key == QStringLiteral("tailscale")) {
        return QStringLiteral("Tailscale");
    }
    if (key == QStringLiteral("vpn")) {
        return QStringLiteral("VPN");
    }
    if (key == QStringLiteral("lan")) {
        return QStringLiteral("LAN");
    }
    return mode.trimmed();
}

void copyToClipboard(const QString& text)
{
    if (QClipboard* cb = QGuiApplication::clipboard()) {
        cb->setText(text);
    }
}

// ---------------------------------------------------------------------------
// HeaderBar (48px)
// ---------------------------------------------------------------------------
class LanHeaderBar : public QWidget {
   public:
    explicit LanHeaderBar(QWidget* parent = nullptr) : QWidget(parent)
    {
        setFixedHeight(48);
        setAttribute(Qt::WA_NoSystemBackground, true);
    }

    void setTokens(const DesignTokens& tokens)
    {
        m_tokens = tokens;
        update();
    }

    void setStatus(const QString& text, const QColor& dotColor)
    {
        if (m_statusText != text || m_dotColor != dotColor) {
            m_statusText = text;
            m_dotColor = dotColor;
            update();
        }
    }

   protected:
    void paintEvent(QPaintEvent* /*event*/) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);

        const qreal tileSize = 32.0;
        const QRectF tileRect(0.0, (height() - tileSize) * 0.5, tileSize, tileSize);
        p.setBrush(baseRaised(m_tokens));
        p.setPen(QPen(hairColor(m_tokens), 1.0));
        p.drawRoundedRect(tileRect.adjusted(0.5, 0.5, -0.5, -0.5), kControlRadius, kControlRadius);

        const QRectF iconRect(tileRect.center().x() - 8.0, tileRect.center().y() - 8.0, 16.0, 16.0);
        FaustIcons::render(&p, iconRect, FaustIcons::Icon::External, neutralSecondary(m_tokens), 1.5);

        const QString status = m_statusText.isEmpty() ? QObject::tr("Idle") : m_statusText;
        const QFont statusFont = makeMonoFont(m_tokens, 12, QFont::Normal);
        const QFontMetrics statusFm(statusFont);
        const qreal statusTextW = statusFm.horizontalAdvance(status);
        const qreal statusTotalW = 6.0 + 8.0 + statusTextW;
        const qreal statusLeft = width() - statusTotalW;

        const QColor dot = m_dotColor.isValid() ? m_dotColor : m_tokens.textMuted;
        drawStatusDot(p, QPointF(statusLeft + 3.0, height() * 0.5), dot, 6.0);

        p.setFont(statusFont);
        p.setPen(neutralSecondary(m_tokens));
        p.drawText(QRectF(statusLeft + 14.0, 0.0, statusTextW + 2.0, height()), Qt::AlignLeft | Qt::AlignVCenter, status);

        const qreal textLeft = 44.0;
        const qreal textWidth = std::max(40.0, statusLeft - textLeft - 16.0);

        const QFont titleFont = makeUiFont(m_tokens, 20, QFont::Medium);
        p.setFont(titleFont);
        p.setPen(m_tokens.textPrimary);
        p.drawText(QRectF(textLeft, 2.0, textWidth, 26.0),
                   Qt::AlignLeft | Qt::AlignVCenter,
                   QFontMetrics(titleFont).elidedText(QObject::tr("Play Together"), Qt::ElideRight, qRound(textWidth)));

        const QFont subFont = makeUiFont(m_tokens, 12, QFont::Normal);
        p.setFont(subFont);
        p.setPen(neutralSecondary(m_tokens));
        p.drawText(QRectF(textLeft, 28.0, textWidth, 18.0),
                   Qt::AlignLeft | Qt::AlignVCenter,
                   QFontMetrics(subFont).elidedText(QObject::tr("Host or join a Minecraft LAN world directly without a VPS"),
                                                    Qt::ElideRight,
                                                    qRound(textWidth)));
    }

   private:
    DesignTokens m_tokens;
    QString m_statusText;
    QColor m_dotColor;
};

// ---------------------------------------------------------------------------
// FlatButton
// ---------------------------------------------------------------------------
class FlatButton : public QWidget {
   public:
    enum class Variant {
        Neutral,
        Primary,
        Ghost,
    };

    FlatButton(const QString& text, Variant variant, int heightPx, std::function<void()> onClick, QWidget* parent = nullptr)
        : QWidget(parent), m_text(text), m_variant(variant), m_onClick(std::move(onClick))
    {
        setCursor(Qt::PointingHandCursor);
        setFixedHeight(heightPx);
        setAttribute(Qt::WA_NoSystemBackground, true);

        m_hoverAnim = new QVariantAnimation(this);
        m_hoverAnim->setEasingCurve(QEasingCurve::OutCubic);
        connect(m_hoverAnim, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) {
            m_hover = v.toReal();
            update();
        });

        updateMetrics();
    }

    void setTokens(const DesignTokens& tokens)
    {
        m_tokens = tokens;
        updateMetrics();
        update();
    }

    void setText(const QString& text)
    {
        if (m_text != text) {
            m_text = text;
            updateMetrics();
            update();
        }
    }

    void setIcon(FaustIcons::Icon icon, int sizePx = 12)
    {
        m_hasIcon = true;
        m_icon = icon;
        m_iconSize = sizePx;
        updateMetrics();
        update();
    }

    void setHorizontalPadding(int padX)
    {
        m_padX = padX;
        updateMetrics();
        update();
    }

    void setEnabledState(bool enabled)
    {
        if (m_enabled != enabled) {
            m_enabled = enabled;
            setCursor(enabled ? Qt::PointingHandCursor : Qt::ArrowCursor);
            if (!enabled) {
                m_pressed = false;
                m_hoverAnim->stop();
                m_hover = 0.0;
            }
            update();
        }
    }

    bool isEnabledState() const { return m_enabled; }

   protected:
    void enterEvent(QEnterEvent* /*event*/) override
    {
        if (m_enabled) {
            animateHover(1.0);
        }
    }

    void leaveEvent(QEvent* /*event*/) override
    {
        m_pressed = false;
        animateHover(0.0);
    }

    void mousePressEvent(QMouseEvent* event) override
    {
        if (m_enabled && event->button() == Qt::LeftButton) {
            m_pressed = true;
            update();
            event->accept();
            return;
        }
        QWidget::mousePressEvent(event);
    }

    void mouseReleaseEvent(QMouseEvent* event) override
    {
        if (m_enabled && event->button() == Qt::LeftButton && m_pressed) {
            m_pressed = false;
            update();
            if (rect().contains(event->position().toPoint()) && m_onClick) {
                m_onClick();
            }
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
        const QFont f = fontForVariant();
        QColor fg = m_tokens.textPrimary;

        if (!m_enabled) {
            p.setOpacity(0.48);
        }

        if (m_variant == Variant::Primary) {
            const QColor baseBg = m_tokens.isDark ? QColor(QStringLiteral("#F2F3F5")) : m_tokens.accent;
            const QColor hovBg = m_tokens.isDark ? QColor(QStringLiteral("#E2E5E9")) : m_tokens.accent.darker(108);
            const QColor pressBg = m_tokens.isDark ? QColor(QStringLiteral("#D4D8DD")) : m_tokens.accent.darker(115);
            QColor bg = lerpColor(baseBg, hovBg, m_hover);
            if (m_pressed) {
                bg = pressBg;
            }
            p.setPen(Qt::NoPen);
            p.setBrush(bg);
            p.drawRoundedRect(QRectF(rect()), kControlRadius, kControlRadius);
            fg = m_tokens.isDark ? QColor(QStringLiteral("#111316")) : m_tokens.accentText;
        } else if (m_variant == Variant::Neutral) {
            const QColor baseBg = baseRaised(m_tokens);
            const QColor hovBg = lerpColor(baseBg, m_tokens.textPrimary, m_tokens.isDark ? 0.05 : 0.04);
            const QColor pressBg = lerpColor(baseBg, m_tokens.textPrimary, m_tokens.isDark ? 0.09 : 0.07);
            QColor bg = lerpColor(baseBg, hovBg, m_hover);
            if (m_pressed) {
                bg = pressBg;
            }
            const QColor bd = lerpColor(hairColor(m_tokens), hoverHairColor(m_tokens), m_hover);
            p.setBrush(bg);
            p.setPen(QPen(bd, 1.0));
            p.drawRoundedRect(r, kControlRadius, kControlRadius);
            fg = m_tokens.textPrimary;
        } else {
            if (m_hover > 0.005 || m_pressed) {
                const int alpha = m_pressed ? 16 : qRound(10 * m_hover);
                p.setPen(Qt::NoPen);
                p.setBrush(withAlpha(m_tokens.textPrimary, alpha));
                p.drawRoundedRect(QRectF(rect()), kControlRadius, kControlRadius);
            }
            fg = lerpColor(neutralSecondary(m_tokens), m_tokens.textPrimary, m_hover);
        }

        const QFontMetrics fm(f);
        p.setFont(f);
        p.setPen(fg);
        if (!m_hasIcon) {
            p.drawText(QRectF(rect()), Qt::AlignCenter, m_text);
            return;
        }

        const qreal gap = 6.0;
        const qreal textW = fm.horizontalAdvance(m_text);
        const qreal totalW = m_iconSize + gap + textW;
        const qreal startX = (width() - totalW) * 0.5;
        const QRectF iconRect(startX, (height() - m_iconSize) * 0.5, m_iconSize, m_iconSize);
        FaustIcons::render(&p, iconRect, m_icon, fg, 1.6);
        p.drawText(QRectF(iconRect.right() + gap, 0.0, textW + 2.0, height()), Qt::AlignLeft | Qt::AlignVCenter, m_text);
    }

   private:
    QFont fontForVariant() const { return makeUiFont(m_tokens, 12, m_variant == Variant::Ghost ? QFont::Normal : QFont::Medium); }

    void animateHover(qreal target)
    {
        const int dur = animDuration(m_tokens, 140);
        m_hoverAnim->stop();
        if (dur <= 0) {
            m_hover = target;
            update();
            return;
        }
        m_hoverAnim->setDuration(dur);
        m_hoverAnim->setStartValue(m_hover);
        m_hoverAnim->setEndValue(target);
        m_hoverAnim->start();
    }

    void updateMetrics()
    {
        const QFont f = fontForVariant();
        const int textW = QFontMetrics(f).horizontalAdvance(m_text);
        const int iconExtra = m_hasIcon ? (m_iconSize + 6) : 0;
        setFixedWidth(m_padX * 2 + iconExtra + textW);
    }

    QString m_text;
    Variant m_variant;
    std::function<void()> m_onClick;
    DesignTokens m_tokens;
    bool m_hasIcon = false;
    FaustIcons::Icon m_icon = FaustIcons::Icon::Refresh;
    int m_iconSize = 12;
    int m_padX = 14;
    bool m_enabled = true;
    bool m_pressed = false;
    qreal m_hover = 0.0;
    QVariantAnimation* m_hoverAnim = nullptr;
};

// ---------------------------------------------------------------------------
// SegmentedTabBar (2 equal flat tabs with smooth sliding indicator)
// ---------------------------------------------------------------------------
class SegmentedTabBar : public QWidget {
   public:
    SegmentedTabBar(const QString& leftLabel, const QString& rightLabel, std::function<void(int)> onSelect, QWidget* parent = nullptr)
        : QWidget(parent), m_labels{leftLabel, rightLabel}, m_onSelect(std::move(onSelect))
    {
        setFixedHeight(38);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        setAttribute(Qt::WA_NoSystemBackground, true);
        setMouseTracking(true);
        setCursor(Qt::PointingHandCursor);

        m_slideAnim = new QVariantAnimation(this);
        m_slideAnim->setEasingCurve(QEasingCurve::OutCubic);
        connect(m_slideAnim, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) {
            m_pos = v.toReal();
            update();
        });
    }

    void setTokens(const DesignTokens& tokens)
    {
        m_tokens = tokens;
        update();
    }

    void setCurrentIndex(int index, bool animate)
    {
        const int clamped = std::clamp(index, 0, 1);
        m_index = clamped;
        const qreal target = static_cast<qreal>(clamped);
        const int dur = animate ? animDuration(m_tokens, 160) : 0;
        m_slideAnim->stop();
        if (dur <= 0) {
            m_pos = target;
            update();
            return;
        }
        m_slideAnim->setDuration(dur);
        m_slideAnim->setStartValue(m_pos);
        m_slideAnim->setEndValue(target);
        m_slideAnim->start();
    }

   protected:
    void mouseMoveEvent(QMouseEvent* event) override
    {
        const int hov = event->position().x() < width() * 0.5 ? 0 : 1;
        if (hov != m_hovered) {
            m_hovered = hov;
            update();
        }
    }

    void leaveEvent(QEvent* /*event*/) override
    {
        if (m_hovered != -1) {
            m_hovered = -1;
            update();
        }
    }

    void mouseReleaseEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton && rect().contains(event->position().toPoint())) {
            const int clicked = event->position().x() < width() * 0.5 ? 0 : 1;
            if (clicked != m_index && m_onSelect) {
                m_onSelect(clicked);
            }
            event->accept();
            return;
        }
        QWidget::mouseReleaseEvent(event);
    }

    void paintEvent(QPaintEvent* /*event*/) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);

        const QRectF outer = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        p.setBrush(baseSurface(m_tokens));
        p.setPen(QPen(hairColor(m_tokens), 1.0));
        p.drawRoundedRect(outer, kControlRadius, kControlRadius);

        const qreal pad = 3.0;
        const qreal segW = (width() - pad * 2.0) * 0.5;
        const qreal segH = height() - pad * 2.0;

        // Sliding raised indicator
        const QRectF pillRect(pad + m_pos * segW, pad, segW, segH);
        p.setBrush(baseRaised(m_tokens));
        p.setPen(QPen(hoverHairColor(m_tokens), 1.0));
        p.drawRoundedRect(pillRect.adjusted(0.5, 0.5, -0.5, -0.5), kControlRadius - 2.0, kControlRadius - 2.0);

        const QFont font = makeUiFont(m_tokens, 12, QFont::Medium);
        p.setFont(font);
        for (int i = 0; i < 2; ++i) {
            const QRectF cell(pad + i * segW, pad, segW, segH);
            const qreal activeBlend = 1.0 - std::clamp(std::abs(m_pos - i), 0.0, 1.0);
            QColor fg = lerpColor(neutralSecondary(m_tokens), m_tokens.textPrimary, activeBlend);
            if (m_hovered == i && activeBlend < 0.5) {
                fg = lerpColor(fg, m_tokens.textPrimary, 0.45);
            }
            p.setPen(fg);
            p.drawText(cell, Qt::AlignCenter, m_labels[i]);
        }
    }

   private:
    QString m_labels[2];
    std::function<void(int)> m_onSelect;
    DesignTokens m_tokens;
    int m_index = 0;
    int m_hovered = -1;
    qreal m_pos = 0.0;
    QVariantAnimation* m_slideAnim = nullptr;
};

// ---------------------------------------------------------------------------
// SurfacePanel (flat surfaceSolid + 1px hairline container)
// ---------------------------------------------------------------------------
class SurfacePanel : public QWidget {
   public:
    explicit SurfacePanel(QWidget* parent = nullptr) : QWidget(parent) { setAttribute(Qt::WA_NoSystemBackground, true); }

    void setTokens(const DesignTokens& tokens)
    {
        m_tokens = tokens;
        update();
    }

   protected:
    void paintEvent(QPaintEvent* /*event*/) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        p.setBrush(baseSurface(m_tokens));
        p.setPen(QPen(hairColor(m_tokens), 1.0));
        p.drawRoundedRect(r, kPanelRadius, kPanelRadius);
    }

   private:
    DesignTokens m_tokens;
};

// ---------------------------------------------------------------------------
// InvitePreviewPanel (live parsed preview on Join tab)
// ---------------------------------------------------------------------------
class InvitePreviewPanel : public QWidget {
   public:
    explicit InvitePreviewPanel(QWidget* parent = nullptr) : QWidget(parent)
    {
        setFixedHeight(138);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        setAttribute(Qt::WA_NoSystemBackground, true);
    }

    void setTokens(const DesignTokens& tokens)
    {
        m_tokens = tokens;
        update();
    }

    void setPreview(bool hasInput, const FaustLan::InviteInfo& info)
    {
        m_hasInput = hasInput;
        m_info = info;
        update();
    }

   protected:
    void paintEvent(QPaintEvent* /*event*/) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);

        const QColor surface = baseSurface(m_tokens);
        const QColor hair = hairColor(m_tokens);
        const QRectF outer = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        const bool joinable = m_info.isJoinable();
        const QColor border = joinable ? lerpColor(hair, m_tokens.positive, 0.35)
                                       : (m_hasInput ? lerpColor(hair, m_tokens.danger, 0.40) : hair);
        p.setBrush(surface);
        p.setPen(QPen(border, 1.0));
        p.drawRoundedRect(outer, kPanelRadius, kPanelRadius);

        const qreal padX = 16.0;
        const qreal innerR = width() - padX;

        // Top status row
        QColor dotColor = m_tokens.textMuted;
        QString statusText = QObject::tr("Paste an invite link or server address");
        if (joinable) {
            dotColor = m_tokens.positive;
            statusText = QObject::tr("Ready to join");
        } else if (m_hasInput) {
            dotColor = m_tokens.danger;
            statusText = QObject::tr("Could not parse invite or host:port");
        }

        drawStatusDot(p, QPointF(padX + 3.0, 22.0), dotColor, 6.0);

        const QString modeText = joinable ? modeDisplayName(m_info.mode) : QString();
        qreal modeReserved = 0.0;
        if (!modeText.isEmpty()) {
            const QFont modeFont = makeUiFont(m_tokens, 12, QFont::Normal);
            modeReserved = QFontMetrics(modeFont).horizontalAdvance(modeText) + 12.0;
            p.setFont(modeFont);
            p.setPen(neutralSecondary(m_tokens));
            p.drawText(QRectF(innerR - modeReserved, 10.0, modeReserved, 24.0), Qt::AlignRight | Qt::AlignVCenter, modeText);
        }

        const QFont statusFont = makeUiFont(m_tokens, 12, QFont::Medium);
        p.setFont(statusFont);
        p.setPen(joinable ? tonedStatusText(m_tokens.positive, surface, m_tokens.isDark)
                          : (m_hasInput ? tonedStatusText(m_tokens.danger, surface, m_tokens.isDark) : neutralSecondary(m_tokens)));
        p.drawText(QRectF(padX + 14.0, 10.0, std::max(40.0, innerR - padX - 14.0 - modeReserved), 24.0),
                   Qt::AlignLeft | Qt::AlignVCenter,
                   statusText);

        // Mono host:port line
        const QString addrText = joinable ? m_info.hostPortString() : QStringLiteral("\u2014");
        const QFont addrFont = makeMonoFont(m_tokens, 18, QFont::Medium);
        p.setFont(addrFont);
        p.setPen(joinable ? m_tokens.textPrimary : m_tokens.textMuted);
        p.drawText(QRectF(padX, 40.0, innerR - padX, 30.0),
                   Qt::AlignLeft | Qt::AlignVCenter,
                   QFontMetrics(addrFont).elidedText(addrText, Qt::ElideRight, qRound(innerR - padX)));

        // Subtle divider before metadata grid
        const qreal divY = 82.0;
        p.setPen(QPen(hair, 1.0));
        p.drawLine(QPointF(padX, divY + 0.5), QPointF(innerR, divY + 0.5));

        struct MetaCell {
            QString label;
            QString value;
        };
        const QString mcVal = m_info.mcVersion.trimmed().isEmpty() ? QStringLiteral("\u2014") : m_info.mcVersion.trimmed();
        const QString loaderVal = m_info.loader.trimmed().isEmpty() ? QStringLiteral("\u2014") : m_info.loader.trimmed();
        const QString hostVal = m_info.hostPlayer.trimmed().isEmpty() ? QStringLiteral("\u2014") : m_info.hostPlayer.trimmed();
        const QString worldVal = m_info.instanceName.trimmed().isEmpty() ? QStringLiteral("\u2014") : m_info.instanceName.trimmed();

        const MetaCell cells[4] = {
            {QObject::tr("Host"), hostVal},
            {QObject::tr("Version"), mcVal},
            {QObject::tr("Loader"), loaderVal},
            {QObject::tr("Instance"), worldVal},
        };

        const qreal colW = (innerR - padX) / 4.0;
        const QFont lblFont = makeUiFont(m_tokens, 11, QFont::Normal);
        const QFont valFont = makeMonoFont(m_tokens, 12, QFont::Normal);
        const QFontMetrics valFm(valFont);

        for (int i = 0; i < 4; ++i) {
            const qreal cx = padX + i * colW;
            const qreal cw = colW - (i < 3 ? 12.0 : 0.0);
            p.setFont(lblFont);
            p.setPen(m_tokens.textMuted);
            p.drawText(QRectF(cx, divY + 10.0, cw, 16.0), Qt::AlignLeft | Qt::AlignVCenter, cells[i].label);

            p.setFont(valFont);
            p.setPen(cells[i].value == QStringLiteral("\u2014") ? m_tokens.textMuted : m_tokens.textPrimary);
            p.drawText(QRectF(cx, divY + 26.0, cw, 20.0),
                       Qt::AlignLeft | Qt::AlignVCenter,
                       valFm.elidedText(cells[i].value, Qt::ElideRight, qRound(cw)));
        }
    }

   private:
    DesignTokens m_tokens;
    bool m_hasInput = false;
    FaustLan::InviteInfo m_info;
};

// ---------------------------------------------------------------------------
// EndpointPickerPanel (hairline-divided rows, NO nested boxes)
// ---------------------------------------------------------------------------
class EndpointPickerPanel : public QWidget {
   public:
    EndpointPickerPanel(std::function<void(const QString&, const QString&)> onPick,
                        std::function<void()> onRefresh,
                        QWidget* parent = nullptr)
        : QWidget(parent), m_onPick(std::move(onPick))
    {
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        setAttribute(Qt::WA_NoSystemBackground, true);
        setMouseTracking(true);

        m_refreshBtn = new FlatButton(QObject::tr("Refresh"), FlatButton::Variant::Neutral, 26, std::move(onRefresh), this);
        m_refreshBtn->setIcon(FaustIcons::Icon::Refresh, 11);
        m_refreshBtn->setHorizontalPadding(10);

        updateHeight();
    }

    void setTokens(const DesignTokens& tokens)
    {
        m_tokens = tokens;
        m_refreshBtn->setTokens(tokens);
        positionButton();
        update();
    }

    void setEndpoints(const QList<FaustLan::NetworkEndpoint>& endpoints, const QString& selectedHost, const QString& selectedMode)
    {
        m_endpoints = endpoints;
        m_selectedHost = selectedHost;
        m_selectedMode = selectedMode;
        m_hoveredRow = -1;
        updateHeight();
        positionButton();
        update();
    }

   protected:
    void resizeEvent(QResizeEvent* event) override
    {
        QWidget::resizeEvent(event);
        positionButton();
    }

    void mouseMoveEvent(QMouseEvent* event) override
    {
        const int row = rowAt(event->position().toPoint());
        if (row != m_hoveredRow) {
            m_hoveredRow = row;
            setCursor(row >= 0 ? Qt::PointingHandCursor : Qt::ArrowCursor);
            update();
        }
    }

    void leaveEvent(QEvent* /*event*/) override
    {
        if (m_hoveredRow != -1) {
            m_hoveredRow = -1;
            setCursor(Qt::ArrowCursor);
            update();
        }
    }

    void mouseReleaseEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton) {
            const int row = rowAt(event->position().toPoint());
            if (row >= 0 && row < m_endpoints.size() && m_onPick) {
                const auto& ep = m_endpoints.at(row);
                m_onPick(ep.host, ep.modeKey);
                event->accept();
                return;
            }
        }
        QWidget::mouseReleaseEvent(event);
    }

    void paintEvent(QPaintEvent* /*event*/) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);

        const QRectF outer = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        const QColor surface = baseSurface(m_tokens);
        const QColor hair = hairColor(m_tokens);

        QPainterPath clipPath;
        clipPath.addRoundedRect(outer, kPanelRadius, kPanelRadius);
        p.fillPath(clipPath, surface);

        // Header
        const QFont titleFont = makeUiFont(m_tokens, 13, QFont::Medium);
        const QString titleText = QObject::tr("Network address");
        const qreal titleW = QFontMetrics(titleFont).horizontalAdvance(titleText);
        p.setFont(titleFont);
        p.setPen(m_tokens.textPrimary);
        p.drawText(QRectF(16.0, 0.0, titleW + 2.0, kHeaderH), Qt::AlignLeft | Qt::AlignVCenter, titleText);

        const QFont countFont = makeUiFont(m_tokens, 12, QFont::Normal);
        const QString countText = m_endpoints.isEmpty() ? QObject::tr("None detected")
                                                        : (m_endpoints.size() == 1 ? QObject::tr("1 address")
                                                                                   : QObject::tr("%1 addresses").arg(m_endpoints.size()));
        p.setFont(countFont);
        p.setPen(m_tokens.textMuted);
        p.drawText(QRectF(16.0 + titleW + 10.0, 0.0, std::max(40.0, m_refreshBtn->x() - (16.0 + titleW + 20.0)), kHeaderH),
                   Qt::AlignLeft | Qt::AlignVCenter,
                   countText);

        p.save();
        p.setClipPath(clipPath);

        // Header divider
        p.setPen(QPen(hair, 1.0));
        p.drawLine(QPointF(0.0, kHeaderH + 0.5), QPointF(width(), kHeaderH + 0.5));

        if (m_endpoints.isEmpty()) {
            p.setFont(makeUiFont(m_tokens, 12, QFont::Normal));
            p.setPen(m_tokens.textMuted);
            p.drawText(QRectF(16.0, kHeaderH, width() - 32.0, kRowH),
                       Qt::AlignLeft | Qt::AlignVCenter,
                       QObject::tr("No usable network interfaces detected."));
            p.restore();
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(hair, 1.0));
            p.drawRoundedRect(outer, kPanelRadius, kPanelRadius);
            return;
        }

        const QFont labelFont = makeUiFont(m_tokens, 12, QFont::Medium);
        const QFont ipFont = makeMonoFont(m_tokens, 12, QFont::Normal);
        const QFont detailFont = makeUiFont(m_tokens, 11, QFont::Normal);
        const QFontMetrics detailFm(detailFont);
        const QFontMetrics ipFm(ipFont);
        const QFontMetrics labelFm(labelFont);
        const QColor warnText = tonedStatusText(m_tokens.warning, surface, m_tokens.isDark);

        for (int i = 0; i < m_endpoints.size(); ++i) {
            const auto& ep = m_endpoints.at(i);
            const qreal y = kHeaderH + i * kRowH;
            const QRectF rowRect(0.0, y, width(), kRowH);
            const bool selected = (ep.host == m_selectedHost) &&
                                  (m_selectedMode.isEmpty() || ep.modeKey.compare(m_selectedMode, Qt::CaseInsensitive) == 0);

            if (selected) {
                p.fillRect(rowRect, withAlpha(m_tokens.accent, m_tokens.isDark ? 22 : 16));
            } else if (i == m_hoveredRow) {
                p.fillRect(rowRect, withAlpha(m_tokens.textPrimary, 8));
            }

            if (i > 0) {
                p.setPen(QPen(hair, 1.0));
                p.drawLine(QPointF(16.0, y + 0.5), QPointF(width() - 16.0, y + 0.5));
            }

            // Radio circle
            const QRectF radioRect(16.0, y + (kRowH - 14.0) * 0.5, 14.0, 14.0);
            if (selected) {
                p.setPen(QPen(m_tokens.accent, 1.5));
                p.setBrush(Qt::NoBrush);
                p.drawEllipse(radioRect.adjusted(0.75, 0.75, -0.75, -0.75));
                p.setPen(Qt::NoPen);
                p.setBrush(m_tokens.accent);
                p.drawEllipse(radioRect.center(), 3.25, 3.25);
            } else {
                const QColor ring = withAlpha(m_tokens.textPrimary, m_tokens.isDark ? 64 : 56);
                p.setPen(QPen(ring, 1.5));
                p.setBrush(Qt::NoBrush);
                p.drawEllipse(radioRect.adjusted(0.75, 0.75, -0.75, -0.75));
            }

            // Right: mono IP (measured first so left text never collides on narrow widths)
            const qreal ipRight = width() - 16.0;
            const qreal ipMaxW = std::min(260.0, width() * 0.48);
            const QString ipStr = ipFm.elidedText(ep.host, Qt::ElideMiddle, qRound(ipMaxW));
            const qreal ipW = ipFm.horizontalAdvance(ipStr);

            // Left: label + optional CGNAT note
            const qreal labelLeft = 40.0;
            const qreal detailW = std::max(40.0, ipRight - ipW - 16.0 - labelLeft);
            const qreal labelMaxW = detailW;
            p.setFont(labelFont);
            p.setPen(m_tokens.textPrimary);
            p.drawText(QRectF(labelLeft, y + 5.0, labelMaxW, 18.0),
                       Qt::AlignLeft | Qt::AlignVCenter,
                       labelFm.elidedText(ep.label, Qt::ElideRight, qRound(labelMaxW)));

            QString subLine = ep.detail;
            if (ep.cgnatWarning) {
                subLine = subLine.isEmpty() ? QObject::tr("CGNAT detected") : QStringLiteral("%1 \u00B7 %2").arg(QObject::tr("CGNAT"), subLine);
            }
            p.setFont(detailFont);
            p.setPen(ep.cgnatWarning ? warnText : m_tokens.textMuted);
            p.drawText(QRectF(labelLeft, y + 22.0, detailW, 16.0),
                       Qt::AlignLeft | Qt::AlignVCenter,
                       detailFm.elidedText(subLine, Qt::ElideRight, qRound(detailW)));

            p.setFont(ipFont);
            p.setPen(selected ? m_tokens.textPrimary : neutralSecondary(m_tokens));
            p.drawText(QRectF(ipRight - ipW - 2.0, y, ipW + 2.0, kRowH), Qt::AlignRight | Qt::AlignVCenter, ipStr);
        }

        p.restore();

        // Outer hairline border
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(hair, 1.0));
        p.drawRoundedRect(outer, kPanelRadius, kPanelRadius);
    }

   private:
    static constexpr int kHeaderH = 40;
    static constexpr int kRowH = 44;

    int rowAt(const QPoint& pt) const
    {
        if (m_endpoints.isEmpty() || pt.y() < kHeaderH) {
            return -1;
        }
        const int idx = (pt.y() - kHeaderH) / kRowH;
        if (idx >= 0 && idx < m_endpoints.size()) {
            return idx;
        }
        return -1;
    }

    void updateHeight()
    {
        const int rows = std::max(1, static_cast<int>(m_endpoints.size()));
        setFixedHeight(kHeaderH + rows * kRowH);
    }

    void positionButton()
    {
        if (m_refreshBtn) {
            m_refreshBtn->move(width() - 12 - m_refreshBtn->width(), (kHeaderH - m_refreshBtn->height()) / 2);
        }
    }

    std::function<void(const QString&, const QString&)> m_onPick;
    FlatButton* m_refreshBtn = nullptr;
    DesignTokens m_tokens;
    QList<FaustLan::NetworkEndpoint> m_endpoints;
    QString m_selectedHost;
    QString m_selectedMode;
    int m_hoveredRow = -1;
};

// ---------------------------------------------------------------------------
// FooterBar (60px, full-width 1px top hairline)
// ---------------------------------------------------------------------------
class LanFooterBar : public QWidget {
   public:
    explicit LanFooterBar(QWidget* parent = nullptr) : QWidget(parent)
    {
        setFixedHeight(60);
        setAttribute(Qt::WA_OpaquePaintEvent, true);
    }

    void setTokens(const DesignTokens& tokens)
    {
        m_tokens = tokens;
        update();
    }

   protected:
    void paintEvent(QPaintEvent* /*event*/) override
    {
        QPainter p(this);
        p.fillRect(rect(), baseDeep(m_tokens));
        p.setPen(QPen(withAlpha(m_tokens.textPrimary, m_tokens.isDark ? 36 : 28), 1.0));
        p.drawLine(QPointF(0.0, 0.5), QPointF(width(), 0.5));
    }

   private:
    DesignTokens m_tokens;
};

// ---------------------------------------------------------------------------
// StatusDotLabel (tiny dot + text row helper)
// ---------------------------------------------------------------------------
class StatusDotWidget : public QWidget {
   public:
    explicit StatusDotWidget(QWidget* parent = nullptr) : QWidget(parent)
    {
        setFixedSize(8, 8);
        setAttribute(Qt::WA_NoSystemBackground, true);
    }

    void setColor(const QColor& c)
    {
        if (m_color != c) {
            m_color = c;
            update();
        }
    }

   protected:
    void paintEvent(QPaintEvent* /*event*/) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        drawStatusDot(p, QPointF(width() * 0.5, height() * 0.5), m_color, 6.0);
    }

   private:
    QColor m_color;
};

}  // namespace

// ---------------------------------------------------------------------------
// LanShareDialog::State
// ---------------------------------------------------------------------------
struct LanShareDialog::State : public QObject {
    explicit State(QObject* parent) : QObject(parent) {}

    DesignTokens tokens;
    FaustLan::InviteInfo parsedInvite;
    QList<InstanceEntry> instances;
    QString upnpLastDetail;

    // Chrome
    LanHeaderBar* header = nullptr;
    SegmentedTabBar* tabBar = nullptr;
    QStackedWidget* stack = nullptr;
    QScrollArea* hostScroll = nullptr;
    LanFooterBar* footerBar = nullptr;
    QLabel* footerHint = nullptr;
    FlatButton* closeBtn = nullptr;
    FlatButton* joinBtn = nullptr;

    // Join tab
    QLabel* joinInputLabel = nullptr;
    QLineEdit* joinInput = nullptr;
    FlatButton* pasteBtn = nullptr;
    InvitePreviewPanel* previewPanel = nullptr;
    QLabel* instanceLabel = nullptr;
    QComboBox* instanceCombo = nullptr;
    StatusDotWidget* matchDot = nullptr;
    QLabel* matchHint = nullptr;

    // Host tab
    SurfacePanel* sessionPanel = nullptr;
    StatusDotWidget* sessionDot = nullptr;
    QLabel* sessionTitle = nullptr;
    QLabel* sessionPort = nullptr;
    QLabel* sessionSub = nullptr;
    StatusDotWidget* upnpDot = nullptr;
    QLabel* upnpLabel = nullptr;
    QWidget* upnpRow = nullptr;
    FlatButton* retryUpnpBtn = nullptr;
    FlatButton* stopShareBtn = nullptr;

    EndpointPickerPanel* endpointPicker = nullptr;

    SurfacePanel* invitePanel = nullptr;
    QLabel* inviteLinkLabel = nullptr;
    QLineEdit* inviteLinkEdit = nullptr;
    FlatButton* copyLinkBtn = nullptr;
    QLabel* hostPortLabel = nullptr;
    QLineEdit* hostPortEdit = nullptr;
    FlatButton* copyAddrBtn = nullptr;

    SurfacePanel* protocolPanel = nullptr;
    StatusDotWidget* protoDot = nullptr;
    QLabel* protoTitle = nullptr;
    QLabel* protoStatus = nullptr;
    FlatButton* registerProtoBtn = nullptr;

    void applyTokens(LanShareDialog* dlg, const DesignTokens& nextTokens)
    {
        tokens = nextTokens;
        header->setTokens(tokens);
        tabBar->setTokens(tokens);
        previewPanel->setTokens(tokens);
        sessionPanel->setTokens(tokens);
        endpointPicker->setTokens(tokens);
        invitePanel->setTokens(tokens);
        protocolPanel->setTokens(tokens);
        footerBar->setTokens(tokens);

        for (FlatButton* btn :
             {pasteBtn, closeBtn, joinBtn, retryUpnpBtn, stopShareBtn, copyLinkBtn, copyAddrBtn, registerProtoBtn}) {
            if (btn) {
                btn->setTokens(tokens);
            }
        }

        const QFont ui12 = makeUiFont(tokens, 12, QFont::Normal);
        const QFont ui12Med = makeUiFont(tokens, 12, QFont::Medium);
        const QFont ui14Med = makeUiFont(tokens, 14, QFont::Medium);
        const QFont mono12 = makeMonoFont(tokens, 12, QFont::Normal);
        const QFont mono14Med = makeMonoFont(tokens, 14, QFont::Medium);

        const QString secondaryCss = QStringLiteral("color: %1; background: transparent;").arg(cssRgba(neutralSecondary(tokens)));
        const QString mutedCss = QStringLiteral("color: %1; background: transparent;").arg(cssRgba(tokens.textMuted));
        const QString primaryCss = QStringLiteral("color: %1; background: transparent;").arg(cssRgba(tokens.textPrimary));

        joinInputLabel->setFont(ui12Med);
        joinInputLabel->setStyleSheet(secondaryCss);
        instanceLabel->setFont(ui12Med);
        instanceLabel->setStyleSheet(secondaryCss);
        matchHint->setFont(ui12);
        footerHint->setFont(ui12);
        footerHint->setStyleSheet(mutedCss);

        sessionTitle->setFont(ui14Med);
        sessionTitle->setStyleSheet(primaryCss);
        sessionPort->setFont(mono14Med);
        sessionPort->setStyleSheet(primaryCss);
        sessionSub->setFont(ui12);
        sessionSub->setStyleSheet(secondaryCss);
        upnpLabel->setFont(ui12);

        inviteLinkLabel->setFont(ui12Med);
        inviteLinkLabel->setStyleSheet(secondaryCss);
        hostPortLabel->setFont(ui12Med);
        hostPortLabel->setStyleSheet(secondaryCss);

        protoTitle->setFont(ui12Med);
        protoTitle->setStyleSheet(primaryCss);
        protoStatus->setFont(ui12);
        protoStatus->setStyleSheet(secondaryCss);

        const QColor inputBg = baseDeep(tokens);
        const QColor hair = hairColor(tokens);
        const QString editStyle = QStringLiteral(
                                      "QLineEdit {"
                                      "  background: %1;"
                                      "  color: %2;"
                                      "  border: 1px solid %3;"
                                      "  border-radius: 8px;"
                                      "  padding: 0 10px;"
                                      "  selection-background-color: %4;"
                                      "  selection-color: %5;"
                                      "}"
                                      "QLineEdit:focus {"
                                      "  border: 1px solid %4;"
                                      "}")
                                      .arg(inputBg.name(), tokens.textPrimary.name(), cssRgba(hair), tokens.accent.name(), tokens.accentText.name());

        for (QLineEdit* edit : {joinInput, inviteLinkEdit, hostPortEdit}) {
            edit->setFont(mono12);
            edit->setStyleSheet(editStyle);
        }

        const QColor comboBg = baseSurface(tokens);
        const QColor popupBg = baseRaised(tokens);
        const QString comboStyle = QStringLiteral(
                                       "QComboBox {"
                                       "  background: %1;"
                                       "  color: %2;"
                                       "  border: 1px solid %3;"
                                       "  border-radius: 8px;"
                                       "  padding: 0 12px;"
                                       "}"
                                       "QComboBox:hover {"
                                       "  border: 1px solid %4;"
                                       "}"
                                       "QComboBox:focus {"
                                       "  border: 1px solid %5;"
                                       "}"
                                       "QComboBox::drop-down {"
                                       "  border: none;"
                                       "  width: 28px;"
                                       "}"
                                       "QComboBox QAbstractItemView {"
                                       "  background: %6;"
                                       "  color: %2;"
                                       "  border: 1px solid %3;"
                                       "  border-radius: 8px;"
                                       "  padding: 4px;"
                                       "  outline: 0;"
                                       "  selection-background-color: %7;"
                                       "  selection-color: %2;"
                                       "}")
                                       .arg(comboBg.name(),
                                            tokens.textPrimary.name(),
                                            cssRgba(hair),
                                            cssRgba(hoverHairColor(tokens)),
                                            tokens.accent.name(),
                                            popupBg.name(),
                                            cssRgba(withAlpha(tokens.accent, tokens.isDark ? 48 : 36)));
        instanceCombo->setFont(ui12);
        instanceCombo->setStyleSheet(comboStyle);
        if (auto* view = instanceCombo->view()) {
            view->setFont(ui12);
        }

        const QColor handle = withAlpha(tokens.textMuted, tokens.isDark ? 72 : 84);
        const QColor handleHov = withAlpha(neutralSecondary(tokens), tokens.isDark ? 120 : 130);
        hostScroll->setStyleSheet(QStringLiteral(
                                      "QScrollArea { background: transparent; border: none; }"
                                      "QScrollBar:vertical { background: transparent; width: 7px; margin: 4px 2px; }"
                                      "QScrollBar::handle:vertical { background: %1; border-radius: 3px; min-height: 28px; }"
                                      "QScrollBar::handle:vertical:hover { background: %2; }"
                                      "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }"
                                      "QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: transparent; }")
                                      .arg(cssRgba(handle), cssRgba(handleHov)));

        if (dlg->testAttribute(Qt::WA_WState_Created)) {
            DwmTitleBar::apply(dlg, baseDeep(tokens), tokens.textPrimary, tokens.isDark);
        }

        refreshHeaderStatus();
        updateJoinState();
        refreshHostView();
        dlg->update();
    }

    void populateInstances()
    {
        instances.clear();
        instanceCombo->blockSignals(true);
        instanceCombo->clear();

        if (InstanceList* list = APPLICATION ? APPLICATION->instances() : nullptr) {
            for (int i = 0; i < list->count(); ++i) {
                MinecraftInstance* inst = list->at(i);
                if (!inst) {
                    continue;
                }
                const InstanceEntry entry = readInstanceEntry(inst);
                instances.append(entry);

                QString meta;
                if (!entry.mcVersion.isEmpty() && !entry.loader.isEmpty()) {
                    meta = QStringLiteral("%1 %2").arg(entry.mcVersion, entry.loader);
                } else if (!entry.mcVersion.isEmpty()) {
                    meta = entry.mcVersion;
                } else {
                    meta = entry.loader;
                }

                const QString label = meta.isEmpty() ? entry.name : QStringLiteral("%1 \u00B7 %2").arg(entry.name, meta);
                instanceCombo->addItem(label, entry.id);
            }
        }
        instanceCombo->blockSignals(false);
    }

    bool autoSelectMatchingInstance()
    {
        if (instances.isEmpty() || !parsedInvite.isJoinable()) {
            return false;
        }
        const QString targetVer = parsedInvite.mcVersion.trimmed();
        const QString targetLoader = parsedInvite.loader.trimmed();
        if (targetVer.isEmpty()) {
            return false;
        }

        int exactIdx = -1;
        int verOnlyIdx = -1;
        for (int i = 0; i < instances.size(); ++i) {
            const auto& e = instances.at(i);
            if (e.mcVersion.compare(targetVer, Qt::CaseInsensitive) != 0) {
                continue;
            }
            if (verOnlyIdx < 0) {
                verOnlyIdx = i;
            }
            if (!targetLoader.isEmpty() && e.loader.compare(targetLoader, Qt::CaseInsensitive) == 0) {
                exactIdx = i;
                break;
            }
        }

        const int best = exactIdx >= 0 ? exactIdx : (targetLoader.isEmpty() ? verOnlyIdx : -1);
        if (best >= 0 && instanceCombo->currentIndex() != best) {
            const QSignalBlocker blocker(instanceCombo);
            instanceCombo->setCurrentIndex(best);
            return true;
        }
        return false;
    }

    void updateJoinState()
    {
        const QString raw = joinInput->text().trimmed();
        const bool hasInput = !raw.isEmpty();
        parsedInvite = hasInput ? FaustLan::parseInvite(raw) : FaustLan::InviteInfo{};
        previewPanel->setPreview(hasInput, parsedInvite);

        const QColor surface = baseDeep(tokens);
        const QString mutedCss = QStringLiteral("color: %1; background: transparent;").arg(cssRgba(tokens.textMuted));
        const QString okCss =
            QStringLiteral("color: %1; background: transparent;").arg(cssRgba(tonedStatusText(tokens.positive, surface, tokens.isDark)));
        const QString warnCss =
            QStringLiteral("color: %1; background: transparent;").arg(cssRgba(tonedStatusText(tokens.warning, surface, tokens.isDark)));

        if (instances.isEmpty()) {
            matchDot->setColor(tokens.warning);
            matchHint->setStyleSheet(warnCss);
            matchHint->setText(tr("No instances installed yet."));
        } else if (parsedInvite.isJoinable() && !parsedInvite.mcVersion.trimmed().isEmpty()) {
            const QString targetVer = parsedInvite.mcVersion.trimmed();
            const QString targetLoader = parsedInvite.loader.trimmed();
            const int idx = instanceCombo->currentIndex();
            bool selectedMatches = false;
            if (idx >= 0 && idx < instances.size()) {
                const auto& cur = instances.at(idx);
                const bool verOk = cur.mcVersion.compare(targetVer, Qt::CaseInsensitive) == 0;
                const bool loaderOk = targetLoader.isEmpty() || cur.loader.compare(targetLoader, Qt::CaseInsensitive) == 0;
                selectedMatches = verOk && loaderOk;
            }

            const QString targetDesc = targetLoader.isEmpty() ? targetVer : QStringLiteral("%1 %2").arg(targetVer, targetLoader);
            if (selectedMatches) {
                matchDot->setColor(tokens.positive);
                matchHint->setStyleSheet(okCss);
                matchHint->setText(tr("Matches %1").arg(targetDesc));
            } else {
                matchDot->setColor(tokens.warning);
                matchHint->setStyleSheet(warnCss);
                matchHint->setText(tr("Invite targets %1 \u00B7 select a matching instance if installed").arg(targetDesc));
            }
        } else {
            matchDot->setColor(tokens.textMuted);
            matchHint->setStyleSheet(mutedCss);
            matchHint->setText(tr("Selected instance launches and connects automatically."));
        }

        const bool canJoin = parsedInvite.isJoinable() && instanceCombo->currentIndex() >= 0 && !instanceCombo->currentData().toString().isEmpty();
        joinBtn->setEnabledState(canJoin);
    }

    void refreshHeaderStatus()
    {
        auto* svc = FaustLan::LanShareService::instance();
        const auto sess = svc ? svc->session() : FaustLan::ActiveSession{};
        if (sess.active && sess.lanPort > 0) {
            header->setStatus(tr("Hosting :%1").arg(sess.lanPort), tokens.positive);
        } else if (FaustLan::LanShareService::isProtocolRegistered()) {
            header->setStatus(tr("Protocol ready"), tokens.accent);
        } else {
            header->setStatus(tr("Idle"), tokens.textMuted);
        }
    }

    void refreshHostView()
    {
        auto* svc = FaustLan::LanShareService::instance();
        const auto sess = svc ? svc->session() : FaustLan::ActiveSession{};
        const QColor surface = baseSurface(tokens);

        const QString secondaryCss = QStringLiteral("color: %1; background: transparent;").arg(cssRgba(neutralSecondary(tokens)));
        const QString okCss =
            QStringLiteral("color: %1; background: transparent;").arg(cssRgba(tonedStatusText(tokens.positive, surface, tokens.isDark)));
        const QString warnCss =
            QStringLiteral("color: %1; background: transparent;").arg(cssRgba(tonedStatusText(tokens.warning, surface, tokens.isDark)));
        const QString accentCss =
            QStringLiteral("color: %1; background: transparent;").arg(cssRgba(tonedStatusText(tokens.accent, surface, tokens.isDark)));

        if (sess.active) {
            sessionDot->setColor(tokens.positive);
            sessionTitle->setText(sess.instanceName.isEmpty() ? tr("Active LAN world") : sess.instanceName);
            sessionPort->setText(QStringLiteral(":%1").arg(sess.lanPort));
            sessionPort->setVisible(true);

            QStringList meta;
            if (!sess.mcVersion.isEmpty()) {
                meta.append(QStringLiteral("MC %1").arg(sess.mcVersion));
            }
            if (!sess.loader.isEmpty()) {
                meta.append(sess.loader);
            }
            if (!sess.hostPlayer.isEmpty()) {
                meta.append(sess.hostPlayer);
            }
            sessionSub->setText(meta.isEmpty() ? tr("LAN world detected and ready to share.") : meta.join(QStringLiteral(" \u00B7 ")));

            upnpRow->setVisible(true);
            retryUpnpBtn->setVisible(true);
            stopShareBtn->setVisible(true);
            retryUpnpBtn->setEnabledState(!sess.upnpBusy);
            retryUpnpBtn->setText(sess.upnpBusy ? tr("Mapping") : tr("Retry UPnP"));

            if (sess.upnpBusy) {
                upnpDot->setColor(tokens.accent);
                upnpLabel->setStyleSheet(accentCss);
                upnpLabel->setText(tr("Mapping router"));
            } else if (sess.upnpMapped) {
                upnpDot->setColor(tokens.positive);
                upnpLabel->setStyleSheet(okCss);
                upnpLabel->setText(sess.upnpExternalIp.isEmpty() ? tr("UPnP mapped")
                                                                 : tr("UPnP mapped \u00B7 %1").arg(sess.upnpExternalIp));
            } else {
                upnpDot->setColor(tokens.warning);
                upnpLabel->setStyleSheet(warnCss);
                const QString reason = !sess.upnpError.isEmpty() ? sess.upnpError : upnpLastDetail;
                upnpLabel->setText(tr("UPnP unavailable \u2014 use VPN or IPv6"));
                upnpLabel->setToolTip(reason.toHtmlEscaped());
            }

            invitePanel->setVisible(true);
            inviteLinkEdit->setText(svc ? svc->currentInviteLink() : QString());
            hostPortEdit->setText(svc ? svc->currentHostPort() : QString());
            copyLinkBtn->setEnabledState(!inviteLinkEdit->text().trimmed().isEmpty());
            copyAddrBtn->setEnabledState(!hostPortEdit->text().trimmed().isEmpty());
        } else {
            sessionDot->setColor(tokens.textMuted);
            sessionTitle->setText(tr("Waiting for Open to LAN"));
            sessionPort->clear();
            sessionPort->setVisible(false);
            sessionSub->setText(
                tr("Launch any Minecraft version, open a singleplayer world, and click Open to LAN. The launcher detects the port automatically."));

            upnpRow->setVisible(false);
            retryUpnpBtn->setVisible(false);
            stopShareBtn->setVisible(false);
            invitePanel->setVisible(false);
        }

        const auto endpoints = svc ? svc->discoverEndpoints() : QList<FaustLan::NetworkEndpoint>{};
        endpointPicker->setEndpoints(endpoints, sess.selectedHost, sess.selectedMode);

        const bool registered = FaustLan::LanShareService::isProtocolRegistered();
        protoDot->setColor(registered ? tokens.positive : tokens.warning);
        protoStatus->setStyleSheet(registered ? okCss : secondaryCss);
        protoStatus->setText(registered ? tr("Registered") : tr("Not registered"));
#ifdef Q_OS_WIN
        registerProtoBtn->setVisible(true);
        registerProtoBtn->setText(registered ? tr("Re-register") : tr("Register"));
#else
        registerProtoBtn->setVisible(false);
#endif

        refreshHeaderStatus();
    }
};

// ---------------------------------------------------------------------------
// LanShareDialog
// ---------------------------------------------------------------------------
LanShareDialog::LanShareDialog(Tab initialTab, const QString& initialInvite, QWidget* parent) : QDialog(parent), m_state(new State(this))
{
    m_state->tokens = DesignTokens::current();
    setWindowTitle(tr("Play Together"));
    setModal(true);
    setAttribute(Qt::WA_OpaquePaintEvent, true);
    setAutoFillBackground(false);

    QScreen* screen = parent && parent->screen() ? parent->screen() : QGuiApplication::primaryScreen();
    const QSize avail = screen ? screen->availableGeometry().size() : QSize(1280, 800);
    const int targetW = std::clamp(kDialogWidth, 640, std::max(640, avail.width() - kScreenMargin));
    const int targetH = std::clamp(kDialogHeight, 480, std::max(480, avail.height() - kScreenMargin));
    resize(targetW, targetH);
    setMinimumSize(std::min(640, targetW), std::min(480, targetH));

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // Top body area (Header + Segmented Tabs + Stacked Content)
    auto* body = new QWidget(this);
    body->setAutoFillBackground(false);
    auto* bodyLayout = new QVBoxLayout(body);
    bodyLayout->setContentsMargins(24, 16, 24, 12);
    bodyLayout->setSpacing(12);

    m_state->header = new LanHeaderBar(body);
    bodyLayout->addWidget(m_state->header);

    m_state->tabBar = new SegmentedTabBar(
        tr("Join world"),
        tr("Host world"),
        [this](int idx) {
            FaustAudio::play(FaustAudio::Sound::TabSwitch);
            setTab(idx == 1 ? Tab::Host : Tab::Join);
        },
        body);
    bodyLayout->addWidget(m_state->tabBar);

    m_state->stack = new QStackedWidget(body);
    m_state->stack->setAutoFillBackground(false);

    // ---- Tab 0: Join world ----
    auto* joinPage = new QWidget(m_state->stack);
    joinPage->setAutoFillBackground(false);
    auto* joinLayout = new QVBoxLayout(joinPage);
    joinLayout->setContentsMargins(0, 4, 0, 0);
    joinLayout->setSpacing(12);

    m_state->joinInputLabel = new QLabel(tr("Invite link or server address"), joinPage);
    joinLayout->addWidget(m_state->joinInputLabel);

    auto* inputRow = new QHBoxLayout();
    inputRow->setSpacing(8);
    m_state->joinInput = new QLineEdit(joinPage);
    m_state->joinInput->setPlaceholderText(QStringLiteral("faust://join/... or host:port"));
    m_state->joinInput->setClearButtonEnabled(true);
    m_state->joinInput->setFixedHeight(36);

    m_state->pasteBtn = new FlatButton(
        tr("Paste"),
        FlatButton::Variant::Neutral,
        36,
        [this] {
            FaustAudio::play(FaustAudio::Sound::Click);
            if (QClipboard* cb = QGuiApplication::clipboard()) {
                const QString clip = cb->text().trimmed();
                if (!clip.isEmpty()) {
                    setJoinInput(clip);
                } else {
                    ToastNotification::showMessage(this, tr("Clipboard is empty."), ToastKind::Info, 2200);
                }
            }
        },
        joinPage);
    m_state->pasteBtn->setHorizontalPadding(16);

    inputRow->addWidget(m_state->joinInput, 1);
    inputRow->addWidget(m_state->pasteBtn);
    joinLayout->addLayout(inputRow);

    m_state->previewPanel = new InvitePreviewPanel(joinPage);
    joinLayout->addWidget(m_state->previewPanel);

    auto* instBlock = new QVBoxLayout();
    instBlock->setSpacing(6);
    m_state->instanceLabel = new QLabel(tr("Launch instance"), joinPage);
    m_state->instanceCombo = new QComboBox(joinPage);
    m_state->instanceCombo->setFixedHeight(36);

    auto* matchRow = new QHBoxLayout();
    matchRow->setContentsMargins(2, 0, 0, 0);
    matchRow->setSpacing(8);
    m_state->matchDot = new StatusDotWidget(joinPage);
    m_state->matchHint = new QLabel(joinPage);
    m_state->matchHint->setTextFormat(Qt::PlainText);
    matchRow->addWidget(m_state->matchDot, 0, Qt::AlignVCenter);
    matchRow->addWidget(m_state->matchHint, 1, Qt::AlignVCenter);

    instBlock->addWidget(m_state->instanceLabel);
    instBlock->addWidget(m_state->instanceCombo);
    instBlock->addLayout(matchRow);
    joinLayout->addLayout(instBlock);
    joinLayout->addStretch(1);

    m_state->stack->addWidget(joinPage);

    // ---- Tab 1: Host world (scrollable cleanly) ----
    m_state->hostScroll = new QScrollArea(m_state->stack);
    m_state->hostScroll->setFrameShape(QFrame::NoFrame);
    m_state->hostScroll->setWidgetResizable(true);
    m_state->hostScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_state->hostScroll->setAutoFillBackground(false);
    m_state->hostScroll->viewport()->setAutoFillBackground(false);
    m_state->hostScroll->viewport()->setAttribute(Qt::WA_OpaquePaintEvent, true);
    m_state->hostScroll->viewport()->installEventFilter(this);

    auto* hostContent = new QWidget(m_state->hostScroll);
    hostContent->setAutoFillBackground(false);
    auto* hostLayout = new QVBoxLayout(hostContent);
    hostLayout->setContentsMargins(0, 4, 2, 4);
    hostLayout->setSpacing(12);

    // Active session panel
    m_state->sessionPanel = new SurfacePanel(hostContent);
    auto* sessLayout = new QVBoxLayout(m_state->sessionPanel);
    sessLayout->setContentsMargins(16, 14, 16, 14);
    sessLayout->setSpacing(8);

    auto* sessTop = new QHBoxLayout();
    sessTop->setSpacing(10);
    m_state->sessionDot = new StatusDotWidget(m_state->sessionPanel);
    m_state->sessionTitle = new QLabel(m_state->sessionPanel);
    m_state->sessionTitle->setTextFormat(Qt::PlainText);
    m_state->sessionPort = new QLabel(m_state->sessionPanel);
    sessTop->addWidget(m_state->sessionDot, 0, Qt::AlignVCenter);
    sessTop->addWidget(m_state->sessionTitle, 1, Qt::AlignVCenter);
    sessTop->addWidget(m_state->sessionPort, 0, Qt::AlignVCenter);
    sessLayout->addLayout(sessTop);

    m_state->sessionSub = new QLabel(m_state->sessionPanel);
    m_state->sessionSub->setTextFormat(Qt::PlainText);
    m_state->sessionSub->setWordWrap(true);
    sessLayout->addWidget(m_state->sessionSub);

    m_state->upnpRow = new QWidget(m_state->sessionPanel);
    m_state->upnpRow->setAttribute(Qt::WA_NoSystemBackground, true);
    auto* upnpLayout = new QHBoxLayout(m_state->upnpRow);
    upnpLayout->setContentsMargins(0, 4, 0, 0);
    upnpLayout->setSpacing(8);
    m_state->upnpDot = new StatusDotWidget(m_state->upnpRow);
    m_state->upnpLabel = new QLabel(m_state->upnpRow);
    m_state->upnpLabel->setTextFormat(Qt::PlainText);
    m_state->upnpLabel->setWordWrap(true);
    m_state->retryUpnpBtn = new FlatButton(
        tr("Retry UPnP"),
        FlatButton::Variant::Neutral,
        28,
        [this] {
            FaustAudio::play(FaustAudio::Sound::Click);
            if (auto* svc = FaustLan::LanShareService::instance()) {
                svc->tryMapUpnp();
            }
        },
        m_state->upnpRow);
    m_state->retryUpnpBtn->setHorizontalPadding(12);

    m_state->stopShareBtn = new FlatButton(
        tr("Stop sharing"),
        FlatButton::Variant::Neutral,
        28,
        [this] {
            FaustAudio::play(FaustAudio::Sound::Click);
            if (auto* svc = FaustLan::LanShareService::instance()) {
                svc->stopHosting();
            }
            ToastNotification::showMessage(this, tr("Stopped sharing LAN session."), ToastKind::Info, 2200);
        },
        m_state->upnpRow);
    m_state->stopShareBtn->setHorizontalPadding(12);

    upnpLayout->addWidget(m_state->upnpDot, 0, Qt::AlignVCenter);
    upnpLayout->addWidget(m_state->upnpLabel, 1, Qt::AlignVCenter);
    upnpLayout->addWidget(m_state->retryUpnpBtn);
    upnpLayout->addWidget(m_state->stopShareBtn);
    sessLayout->addWidget(m_state->upnpRow);

    hostLayout->addWidget(m_state->sessionPanel);

    // Network address picker table
    m_state->endpointPicker = new EndpointPickerPanel(
        [this](const QString& host, const QString& modeKey) {
            FaustAudio::play(FaustAudio::Sound::Click);
            if (auto* svc = FaustLan::LanShareService::instance()) {
                svc->setSelectedEndpoint(host, modeKey);
            }
            m_state->refreshHostView();
        },
        [this] {
            FaustAudio::play(FaustAudio::Sound::Click);
            m_state->refreshHostView();
        },
        hostContent);
    hostLayout->addWidget(m_state->endpointPicker);

    // Shareable invite block (visible when active)
    m_state->invitePanel = new SurfacePanel(hostContent);
    auto* invGrid = new QGridLayout(m_state->invitePanel);
    invGrid->setContentsMargins(16, 14, 16, 14);
    invGrid->setHorizontalSpacing(10);
    invGrid->setVerticalSpacing(10);
    invGrid->setColumnStretch(0, 1);

    m_state->inviteLinkLabel = new QLabel(tr("Invite link"), m_state->invitePanel);
    m_state->inviteLinkEdit = new QLineEdit(m_state->invitePanel);
    m_state->inviteLinkEdit->setReadOnly(true);
    m_state->inviteLinkEdit->setFixedHeight(32);
    m_state->copyLinkBtn = new FlatButton(
        tr("Copy link"),
        FlatButton::Variant::Neutral,
        32,
        [this] {
            const QString val = m_state->inviteLinkEdit->text().trimmed();
            if (!val.isEmpty()) {
                copyToClipboard(val);
                FaustAudio::play(FaustAudio::Sound::Success);
                ToastNotification::showMessage(this, tr("Invite link copied."), ToastKind::Success, 2200);
            }
        },
        m_state->invitePanel);
    m_state->copyLinkBtn->setIcon(FaustIcons::Icon::Copy, 12);
    m_state->copyLinkBtn->setHorizontalPadding(12);

    m_state->hostPortLabel = new QLabel(tr("Direct address"), m_state->invitePanel);
    m_state->hostPortEdit = new QLineEdit(m_state->invitePanel);
    m_state->hostPortEdit->setReadOnly(true);
    m_state->hostPortEdit->setFixedHeight(32);
    m_state->copyAddrBtn = new FlatButton(
        tr("Copy address"),
        FlatButton::Variant::Neutral,
        32,
        [this] {
            const QString val = m_state->hostPortEdit->text().trimmed();
            if (!val.isEmpty()) {
                copyToClipboard(val);
                FaustAudio::play(FaustAudio::Sound::Success);
                ToastNotification::showMessage(this, tr("Server address copied."), ToastKind::Success, 2200);
            }
        },
        m_state->invitePanel);
    m_state->copyAddrBtn->setIcon(FaustIcons::Icon::Copy, 12);
    m_state->copyAddrBtn->setHorizontalPadding(12);

    invGrid->addWidget(m_state->inviteLinkLabel, 0, 0, 1, 2);
    invGrid->addWidget(m_state->inviteLinkEdit, 1, 0);
    invGrid->addWidget(m_state->copyLinkBtn, 1, 1);
    invGrid->addWidget(m_state->hostPortLabel, 2, 0, 1, 2);
    invGrid->addWidget(m_state->hostPortEdit, 3, 0);
    invGrid->addWidget(m_state->copyAddrBtn, 3, 1);
    hostLayout->addWidget(m_state->invitePanel);

    // Deep-link protocol row
    m_state->protocolPanel = new SurfacePanel(hostContent);
    m_state->protocolPanel->setFixedHeight(48);
    auto* protoLayout = new QHBoxLayout(m_state->protocolPanel);
    protoLayout->setContentsMargins(16, 0, 12, 0);
    protoLayout->setSpacing(10);

    m_state->protoDot = new StatusDotWidget(m_state->protocolPanel);
    m_state->protoTitle = new QLabel(QStringLiteral("faust:// protocol handler"), m_state->protocolPanel);
    m_state->protoStatus = new QLabel(m_state->protocolPanel);
    m_state->protoStatus->setTextFormat(Qt::PlainText);
    m_state->registerProtoBtn = new FlatButton(
        tr("Register"),
        FlatButton::Variant::Neutral,
        28,
        [this] {
            FaustAudio::play(FaustAudio::Sound::Click);
            QString err;
            if (FaustLan::LanShareService::registerProtocolHandler(&err)) {
                FaustAudio::play(FaustAudio::Sound::Success);
                ToastNotification::showMessage(this, tr("Registered faust:// protocol handler."), ToastKind::Success, 2600);
            } else {
                FaustAudio::play(FaustAudio::Sound::Warning);
                ToastNotification::showMessage(this,
                                               err.isEmpty() ? tr("Failed to register faust:// protocol handler.") : err,
                                               ToastKind::Error,
                                               3600);
            }
            m_state->refreshHostView();
        },
        m_state->protocolPanel);
    m_state->registerProtoBtn->setHorizontalPadding(12);

    protoLayout->addWidget(m_state->protoDot, 0, Qt::AlignVCenter);
    protoLayout->addWidget(m_state->protoTitle, 0, Qt::AlignVCenter);
    protoLayout->addWidget(m_state->protoStatus, 1, Qt::AlignVCenter);
    protoLayout->addWidget(m_state->registerProtoBtn, 0, Qt::AlignVCenter);
    hostLayout->addWidget(m_state->protocolPanel);

    hostLayout->addStretch(1);
    m_state->hostScroll->setWidget(hostContent);
    m_state->stack->addWidget(m_state->hostScroll);

    bodyLayout->addWidget(m_state->stack, 1);
    root->addWidget(body, 1);

    // Pinned Footer Bar (60px)
    m_state->footerBar = new LanFooterBar(this);
    auto* footerLayout = new QHBoxLayout(m_state->footerBar);
    footerLayout->setContentsMargins(24, 0, 24, 0);
    footerLayout->setSpacing(8);

    m_state->footerHint = new QLabel(tr("No VPS required \u00B7 Direct LAN, UPnP, IPv6, Radmin, or Tailscale"), m_state->footerBar);

    m_state->closeBtn = new FlatButton(
        tr("Close"),
        FlatButton::Variant::Neutral,
        32,
        [this] {
            FaustAudio::play(FaustAudio::Sound::Click);
            reject();
        },
        m_state->footerBar);
    m_state->closeBtn->setHorizontalPadding(16);

    auto triggerJoin = [this] {
        if (!m_state->parsedInvite.isJoinable()) {
            return;
        }
        const QString instId = m_state->instanceCombo->currentData().toString();
        if (instId.isEmpty()) {
            return;
        }
        FaustAudio::play(FaustAudio::Sound::Launch);
        emit joinRequested(instId, m_state->parsedInvite.host, m_state->parsedInvite.port);
        accept();
    };

    m_state->joinBtn = new FlatButton(tr("Join world"), FlatButton::Variant::Primary, 32, triggerJoin, m_state->footerBar);
    m_state->joinBtn->setHorizontalPadding(18);

    footerLayout->addWidget(m_state->footerHint, 1, Qt::AlignVCenter);
    footerLayout->addWidget(m_state->closeBtn, 0, Qt::AlignVCenter);
    footerLayout->addWidget(m_state->joinBtn, 0, Qt::AlignVCenter);
    root->addWidget(m_state->footerBar, 0);

    // Signals
    connect(m_state->joinInput, &QLineEdit::textChanged, this, [this] {
        m_state->updateJoinState();
        if (m_state->autoSelectMatchingInstance()) {
            m_state->updateJoinState();
        }
    });
    connect(m_state->joinInput, &QLineEdit::returnPressed, this, [this, triggerJoin] {
        if (m_state->joinBtn->isEnabledState()) {
            triggerJoin();
        }
    });
    connect(m_state->instanceCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, [this] { m_state->updateJoinState(); });

    if (auto* svc = FaustLan::LanShareService::instance()) {
        connect(svc, &FaustLan::LanShareService::sessionChanged, this, [this] { m_state->refreshHostView(); });
        connect(svc, &FaustLan::LanShareService::upnpStatusChanged, this, [this](bool mapped, const QString& detail) {
            m_state->upnpLastDetail = mapped ? QString() : detail;
        });
    }

    m_state->populateInstances();
    m_state->applyTokens(this, m_state->tokens);
    setTab(initialTab);
    if (!initialInvite.trimmed().isEmpty()) {
        setJoinInput(initialInvite);
    }
}

void LanShareDialog::setTab(Tab tab)
{
    const int idx = (tab == Tab::Host) ? 1 : 0;
    m_state->tabBar->setCurrentIndex(idx, isVisible());
    m_state->stack->setCurrentIndex(idx);
    m_state->joinBtn->setVisible(tab == Tab::Join);
    if (tab == Tab::Host) {
        m_state->refreshHostView();
    } else {
        m_state->updateJoinState();
    }
}

void LanShareDialog::setJoinInput(const QString& input)
{
    m_state->joinInput->setText(input.trimmed());
}

void LanShareDialog::paintEvent(QPaintEvent* /*event*/)
{
    QPainter p(this);
    p.fillRect(rect(), baseDeep(m_state->tokens));
}

bool LanShareDialog::eventFilter(QObject* watched, QEvent* event)
{
    if (m_state->hostScroll && watched == m_state->hostScroll->viewport() && event->type() == QEvent::Paint) {
        QWidget* vp = m_state->hostScroll->viewport();
        QPainter p(vp);
        p.fillRect(vp->rect(), baseDeep(m_state->tokens));
        return true;
    }
    return QDialog::eventFilter(watched, event);
}

void LanShareDialog::showEvent(QShowEvent* event)
{
    QDialog::showEvent(event);
    m_state->applyTokens(this, DesignTokens::current());
    DwmTitleBar::apply(this, baseDeep(m_state->tokens), m_state->tokens.textPrimary, m_state->tokens.isDark);
}
