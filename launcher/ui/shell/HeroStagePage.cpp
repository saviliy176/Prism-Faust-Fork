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

#include "HeroStagePage.h"

#include <QApplication>
#include <QClipboard>
#include <QDateTime>
#include <QDesktopServices>
#include <QFileInfo>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>
#include <QScrollArea>
#include <QStackedWidget>
#include <QUrl>
#include <QVBoxLayout>
#include <algorithm>
#include <functional>

#include "Application.h"
#include "MMCTime.h"
#include "icons/IconList.h"
#include "launch/LaunchTask.h"
#include "minecraft/MinecraftInstance.h"
#include "minecraft/PackProfile.h"
#include "ui/motion/FaustAudio.h"
#include "ui/motion/HeroPlayButton.h"
#include "ui/motion/HoverGlowCard.h"
#include "ui/motion/ToastNotification.h"
#include "ui/shell/CrashDiagnosis.h"
#include "ui/shell/JvmPresets.h"
#include "ui/shell/TransparentScrollArea.h"

namespace {

QColor withAlpha(const QColor& c, int alpha)
{
    QColor out = c;
    out.setAlpha(std::clamp(alpha, 0, 255));
    return out;
}

struct InstanceDisplayMeta {
    QString mcVersion;
    QString loader;
    QColor loaderColor;
    QString playtime;
    QString lastPlayed;
    QString statusText;
    QColor statusColor;
    bool running = false;
    bool launching = false;
    bool broken = false;
    QString subLine;
};

InstanceDisplayMeta readMeta(MinecraftInstance* inst, const DesignTokens& tokens)
{
    InstanceDisplayMeta m;
    if (!inst) {
        return m;
    }

    m.running = inst->isRunning();
    m.broken = inst->hasVersionBroken() || inst->hasCrashed();
    if (LaunchTask* task = inst->getLaunchTask(); task && task->isRunning()) {
        m.launching = true;
    }

    if (PackProfile* profile = inst->getPackProfile()) {
        m.mcVersion = profile->getComponentVersion(QStringLiteral("net.minecraft"));
        if (!profile->getComponentVersion(QStringLiteral("net.neoforged")).isEmpty()) {
            m.loader = QStringLiteral("NeoForge");
            m.loaderColor = QColor(QStringLiteral("#F97316"));
        } else if (!profile->getComponentVersion(QStringLiteral("net.minecraftforge")).isEmpty()) {
            m.loader = QStringLiteral("Forge");
            m.loaderColor = QColor(QStringLiteral("#F59E0B"));
        } else if (!profile->getComponentVersion(QStringLiteral("org.quiltmc.quilt-loader")).isEmpty()) {
            m.loader = QStringLiteral("Quilt");
            m.loaderColor = QColor(QStringLiteral("#A855F7"));
        } else if (!profile->getComponentVersion(QStringLiteral("net.fabricmc.fabric-loader")).isEmpty()) {
            m.loader = QStringLiteral("Fabric");
            m.loaderColor = QColor(QStringLiteral("#38BDF8"));
        } else {
            m.loader = QStringLiteral("Vanilla");
            m.loaderColor = tokens.positive;
        }
    }

    const int64_t played = inst->totalTimePlayed();
    if (played > 0) {
        m.playtime = Time::prettifyDuration(played, APPLICATION->settings()->get("ShowGameTimeWithoutDays").toBool());
    } else {
        m.playtime = QObject::tr("0m played");
    }

    const qint64 lastMs = inst->lastLaunch();
    if (lastMs > 0) {
        const QDateTime dt = QDateTime::fromMSecsSinceEpoch(lastMs);
        const qint64 days = dt.daysTo(QDateTime::currentDateTime());
        if (days <= 0) {
            m.lastPlayed = QObject::tr("Today");
        } else if (days == 1) {
            m.lastPlayed = QObject::tr("Yesterday");
        } else if (days < 30) {
            m.lastPlayed = QObject::tr("%1d ago").arg(days);
        } else {
            m.lastPlayed = QLocale().toString(dt.date(), QLocale::ShortFormat);
        }
    } else {
        m.lastPlayed = QObject::tr("Never played");
    }

    if (m.running) {
        m.statusText = QObject::tr("In Game");
        m.statusColor = tokens.positive;
    } else if (m.launching) {
        m.statusText = QObject::tr("Launching");
        m.statusColor = tokens.accent2;
    } else if (inst->hasVersionBroken()) {
        m.statusText = QObject::tr("Broken");
        m.statusColor = tokens.danger;
    } else if (inst->hasCrashed()) {
        m.statusText = QObject::tr("Crashed");
        m.statusColor = tokens.warning;
    } else {
        m.statusText = QObject::tr("Ready");
        m.statusColor = tokens.positive;
    }

    QStringList parts;
    if (!m.mcVersion.isEmpty()) {
        parts.append(m.mcVersion);
    }
    if (!m.loader.isEmpty()) {
        parts.append(m.loader);
    }
    m.subLine = parts.join(QStringLiteral(" · "));
    return m;
}

class PillButton : public QWidget {
   public:
    enum class Style { Glass, Gradient, Danger };

    PillButton(FaustIcons::Icon icon, const QString& text, Style style, std::function<void()> onClick, QWidget* parent = nullptr)
        : QWidget(parent), m_icon(icon), m_text(text), m_style(style), m_onClick(std::move(onClick))
    {
        m_tokens = DesignTokens::current();
        setCursor(Qt::PointingHandCursor);
        setMouseTracking(true);
        setFixedHeight(36);
        setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        updateWidth();
    }

    void applyTokens(const DesignTokens& tokens)
    {
        m_tokens = tokens;
        updateWidth();
        update();
    }

    void setCompact(bool compact)
    {
        if (m_compact == compact) {
            return;
        }
        m_compact = compact;
        setFixedHeight(compact ? 32 : 36);
        updateWidth();
        update();
    }

    void setEnabledState(bool enabled)
    {
        m_enabled = enabled;
        setCursor(enabled ? Qt::PointingHandCursor : Qt::ArrowCursor);
        update();
    }

    void setLabel(const QString& text)
    {
        m_text = text;
        updateWidth();
        update();
    }

   protected:
    void enterEvent(QEnterEvent* /*event*/) override
    {
        m_hovered = true;
        update();
    }
    void leaveEvent(QEvent* /*event*/) override
    {
        m_hovered = false;
        m_pressed = false;
        update();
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
        if (m_enabled && m_pressed && event->button() == Qt::LeftButton) {
            m_pressed = false;
            const bool inside = rect().contains(event->position().toPoint());
            update();
            if (inside && m_onClick) {
                m_onClick();
            }
            event->accept();
            return;
        }
        m_pressed = false;
        update();
        QWidget::mouseReleaseEvent(event);
    }

    void paintEvent(QPaintEvent* /*event*/) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);

        const qreal r = qMin(static_cast<qreal>(m_tokens.controlRadius()), height() * 0.5);
        const QRectF bg = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        const qreal alphaMul = m_enabled ? 1.0 : 0.45;
        p.setOpacity(alphaMul);

        QColor fg = m_tokens.textPrimary;
        if (m_style == Style::Gradient) {
            QLinearGradient g(bg.topLeft(), bg.bottomRight());
            g.setColorAt(0.0, m_hovered ? m_tokens.accent.lighter(112) : m_tokens.accent);
            g.setColorAt(1.0, m_hovered ? m_tokens.accent2.lighter(112) : m_tokens.accent2);
            p.setBrush(g);
            p.setPen(QPen(withAlpha(Qt::white, m_hovered ? 120 : 60), 1.0));
            p.drawRoundedRect(bg, r, r);
            fg = m_tokens.accentText;
        } else if (m_style == Style::Danger) {
            QColor base = m_tokens.danger;
            p.setBrush(m_hovered ? withAlpha(base, 225) : withAlpha(base, 185));
            p.setPen(QPen(withAlpha(Qt::white, 90), 1.0));
            p.drawRoundedRect(bg, r, r);
            fg = QColor(QStringLiteral("#FFFFFF"));
        } else {
            p.setBrush(m_pressed ? withAlpha(m_tokens.surfaceHover, 240)
                                 : (m_hovered ? m_tokens.surfaceHover : m_tokens.surfaceGlass));
            p.setPen(QPen(m_hovered ? m_tokens.borderGlow : m_tokens.borderSubtle, 1.0));
            p.drawRoundedRect(bg, r, r);
            fg = m_hovered ? m_tokens.textPrimary : m_tokens.textSecondary;
        }

        const qreal padL = m_compact ? 10.0 : 14.0;
        const qreal iconSz = m_compact ? 14.0 : 15.0;
        const qreal gap = m_compact ? 5.0 : 7.0;
        const qreal padR = m_compact ? 11.0 : 18.0;
        const QRectF icoRect(padL, (height() - iconSz) * 0.5, iconSz, iconSz);
        FaustIcons::render(&p, icoRect, m_icon, fg, 1.85);

        QFont f = font();
        if (!m_tokens.fontFamily.isEmpty()) {
            f.setFamily(m_tokens.fontFamily);
        }
        f.setPixelSize(12);
        f.setWeight(m_style == Style::Glass ? QFont::Medium : QFont::DemiBold);
        p.setFont(f);
        p.setPen(fg);
        p.drawText(QRectF(icoRect.right() + gap, 0.0, width() - icoRect.right() - padR, height()),
                   Qt::AlignLeft | Qt::AlignVCenter, m_text);
    }

   private:
    void updateWidth()
    {
        QFont f = font();
        if (!m_tokens.fontFamily.isEmpty()) {
            f.setFamily(m_tokens.fontFamily);
        }
        f.setPixelSize(12);
        f.setWeight(m_style == Style::Glass ? QFont::Medium : QFont::DemiBold);
        const int chrome = m_compact ? (10 + 14 + 5 + 11) : (14 + 15 + 7 + 16);
        const int w = chrome + QFontMetrics(f).horizontalAdvance(m_text);
        setFixedWidth(w);
    }

    FaustIcons::Icon m_icon;
    QString m_text;
    Style m_style;
    std::function<void()> m_onClick;
    DesignTokens m_tokens;
    bool m_compact = false;
    bool m_enabled = true;
    bool m_hovered = false;
    bool m_pressed = false;
};

class ActionFlowLayout : public QLayout {
   public:
    explicit ActionFlowLayout(int hSpacing = 6, int vSpacing = 6, QWidget* parent = nullptr)
        : QLayout(parent), m_hSpace(hSpacing), m_vSpace(vSpacing)
    {
        setContentsMargins(0, 0, 0, 0);
    }
    ~ActionFlowLayout() override
    {
        while (QLayoutItem* item = takeAt(0)) {
            delete item;
        }
    }

    void addItem(QLayoutItem* item) override { m_items.append(item); }
    int count() const override { return static_cast<int>(m_items.size()); }
    QLayoutItem* itemAt(int index) const override { return m_items.value(index); }
    QLayoutItem* takeAt(int index) override
    {
        return (index >= 0 && index < m_items.size()) ? m_items.takeAt(index) : nullptr;
    }
    Qt::Orientations expandingDirections() const override { return {}; }
    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int width) const override { return doLayout(QRect(0, 0, width, 0), true); }
    void setGeometry(const QRect& rect) override
    {
        QLayout::setGeometry(rect);
        doLayout(rect, false);
    }
    QSize sizeHint() const override { return minimumSize(); }
    QSize minimumSize() const override
    {
        QSize size;
        for (const QLayoutItem* item : m_items) {
            if (item->widget() && item->widget()->isHidden()) {
                continue;
            }
            size = size.expandedTo(item->minimumSize());
        }
        const QMargins m = contentsMargins();
        return size + QSize(m.left() + m.right(), m.top() + m.bottom());
    }

   private:
    int doLayout(const QRect& rect, bool testOnly) const
    {
        const QMargins m = contentsMargins();
        const QRect eff = rect.adjusted(m.left(), m.top(), -m.right(), -m.bottom());
        int x = eff.x();
        int y = eff.y();
        int lineHeight = 0;

        for (QLayoutItem* item : m_items) {
            if (QWidget* w = item->widget(); w && w->isHidden()) {
                continue;
            }
            const QSize hint = item->sizeHint();
            int nextX = x + hint.width();
            if (nextX > eff.right() + 1 && lineHeight > 0) {
                x = eff.x();
                y = y + lineHeight + m_vSpace;
                nextX = x + hint.width();
                lineHeight = 0;
            }
            if (!testOnly) {
                item->setGeometry(QRect(QPoint(x, y), hint));
            }
            x = nextX + m_hSpace;
            lineHeight = qMax(lineHeight, hint.height());
        }
        return y + lineHeight - rect.y() + m.bottom();
    }

    QList<QLayoutItem*> m_items;
    int m_hSpace;
    int m_vSpace;
};

class PresetChipButton : public QWidget {
   public:
    PresetChipButton(JvmPresetId id, const QString& label, std::function<void(JvmPresetId)> onClick, QWidget* parent = nullptr)
        : QWidget(parent), m_id(id), m_label(label), m_onClick(std::move(onClick))
    {
        m_tokens = DesignTokens::current();
        setCursor(Qt::PointingHandCursor);
        setMouseTracking(true);
        setFixedHeight(28);
        setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        updateWidth();
    }

    JvmPresetId presetId() const { return m_id; }

    void setActive(bool active)
    {
        if (m_active == active) {
            return;
        }
        m_active = active;
        update();
    }

    void setEnabledState(bool enabled)
    {
        if (m_enabled == enabled) {
            return;
        }
        m_enabled = enabled;
        setCursor(enabled ? Qt::PointingHandCursor : Qt::ArrowCursor);
        update();
    }

    void applyTokens(const DesignTokens& tokens)
    {
        m_tokens = tokens;
        updateWidth();
        update();
    }

   protected:
    void enterEvent(QEnterEvent* /*event*/) override
    {
        m_hovered = true;
        update();
    }
    void leaveEvent(QEvent* /*event*/) override
    {
        m_hovered = false;
        m_pressed = false;
        update();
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
        if (m_enabled && m_pressed && event->button() == Qt::LeftButton) {
            m_pressed = false;
            const bool inside = rect().contains(event->position().toPoint());
            update();
            if (inside && m_onClick) {
                m_onClick(m_id);
            }
            event->accept();
            return;
        }
        m_pressed = false;
        update();
        QWidget::mouseReleaseEvent(event);
    }

    void paintEvent(QPaintEvent* /*event*/) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);

        const qreal r = qMin(static_cast<qreal>(m_tokens.controlRadius()), height() * 0.5);
        const QRectF bg = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        p.setOpacity(m_enabled ? 1.0 : 0.42);

        QColor fg = m_tokens.textSecondary;
        if (m_active) {
            QLinearGradient g(bg.topLeft(), bg.bottomRight());
            g.setColorAt(0.0, m_hovered ? m_tokens.accent.lighter(112) : m_tokens.accent);
            g.setColorAt(1.0, m_hovered ? m_tokens.accent2.lighter(112) : m_tokens.accent2);
            p.setBrush(g);
            p.setPen(QPen(withAlpha(Qt::white, m_hovered ? 135 : 85), 1.0));
            p.drawRoundedRect(bg, r, r);
            fg = m_tokens.accentText;
        } else {
            p.setBrush(m_pressed ? withAlpha(m_tokens.surfaceHover, 240)
                                 : (m_hovered ? m_tokens.surfaceHover : withAlpha(m_tokens.surfaceGlass, m_tokens.isDark ? 150 : 195)));
            p.setPen(QPen(m_hovered ? m_tokens.borderGlow : m_tokens.borderSubtle, 1.0));
            p.drawRoundedRect(bg, r, r);
            fg = m_hovered ? m_tokens.textPrimary : m_tokens.textSecondary;
        }

        QFont f = font();
        if (!m_tokens.fontFamily.isEmpty()) {
            f.setFamily(m_tokens.fontFamily);
        }
        f.setPixelSize(11);
        f.setWeight(m_active ? QFont::DemiBold : QFont::Medium);
        p.setFont(f);
        p.setPen(fg);
        p.drawText(bg, Qt::AlignCenter, m_label);
    }

   private:
    void updateWidth()
    {
        QFont f = font();
        if (!m_tokens.fontFamily.isEmpty()) {
            f.setFamily(m_tokens.fontFamily);
        }
        f.setPixelSize(11);
        f.setWeight(QFont::DemiBold);
        setFixedWidth(12 + QFontMetrics(f).horizontalAdvance(m_label) + 12);
    }

    JvmPresetId m_id;
    QString m_label;
    std::function<void(JvmPresetId)> m_onClick;
    DesignTokens m_tokens;
    bool m_active = false;
    bool m_enabled = true;
    bool m_hovered = false;
    bool m_pressed = false;
};

class MetaChip : public QWidget {
   public:
    MetaChip(const QString& text, const QColor& tint, FaustIcons::Icon icon, bool hasIcon, bool hasDot, QWidget* parent = nullptr)
        : QWidget(parent), m_text(text), m_tint(tint), m_icon(icon), m_hasIcon(hasIcon), m_hasDot(hasDot)
    {
        m_tokens = DesignTokens::current();
        setFixedHeight(28);
        setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        QFont f = font();
        f.setPixelSize(12);
        f.setWeight(QFont::Medium);
        const int lead = m_hasIcon ? 19 : (m_hasDot ? 14 : 0);
        setFixedWidth(12 + lead + QFontMetrics(f).horizontalAdvance(m_text) + 12);
    }

   protected:
    void paintEvent(QPaintEvent* /*event*/) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);

        const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        p.setBrush(withAlpha(m_tint, m_tokens.isDark ? 44 : 28));
        p.setPen(QPen(withAlpha(m_tint, m_tokens.isDark ? 120 : 95), 1.0));
        p.drawRoundedRect(r, 14.0, 14.0);

        qreal x = 11.0;
        if (m_hasIcon) {
            FaustIcons::render(&p, QRectF(x, (height() - 13.0) * 0.5, 13.0, 13.0), m_icon, m_tint, 1.8);
            x += 19.0;
        } else if (m_hasDot) {
            p.setPen(Qt::NoPen);
            p.setBrush(m_tint);
            p.drawEllipse(QPointF(x + 4.0, height() * 0.5), 4.0, 4.0);
            x += 14.0;
        }

        QFont f = font();
        if (!m_tokens.fontFamily.isEmpty()) {
            f.setFamily(m_tokens.fontFamily);
        }
        f.setPixelSize(12);
        f.setWeight(QFont::Medium);
        p.setFont(f);
        p.setPen(m_tokens.isDark ? m_tokens.textPrimary : m_tint.darker(145));
        p.drawText(QRectF(x, 0.0, width() - x - 10.0, height()), Qt::AlignLeft | Qt::AlignVCenter, m_text);
    }

   private:
    QString m_text;
    QColor m_tint;
    FaustIcons::Icon m_icon;
    bool m_hasIcon;
    bool m_hasDot;
    DesignTokens m_tokens;
};

class ArtworkButton : public QWidget {
   public:
    explicit ArtworkButton(std::function<void()> onClick, QWidget* parent = nullptr)
        : QWidget(parent), m_onClick(std::move(onClick))
    {
        m_tokens = DesignTokens::current();
        setFixedSize(148, 148);
        setCursor(Qt::PointingHandCursor);
        setMouseTracking(true);
        setToolTip(QObject::tr("Click to change icon"));
    }

    void setIconData(const QIcon& icon, const DesignTokens& tokens)
    {
        m_icon = icon;
        m_tokens = tokens;
        update();
    }

   protected:
    void enterEvent(QEnterEvent* /*event*/) override { m_hovered = true; update(); }
    void leaveEvent(QEvent* /*event*/) override { m_hovered = false; update(); }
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
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);

        const QRectF frame = QRectF(rect()).adjusted(10.0, 10.0, -10.0, -10.0);
        const qreal r = 24.0;

        // Soft radiant aura halo behind icon frame
        QRadialGradient aura(frame.center(), frame.width() * 0.68);
        aura.setColorAt(0.0, withAlpha(m_tokens.accent, m_hovered ? 95 : 68));
        aura.setColorAt(0.55, withAlpha(m_tokens.accent2, m_hovered ? 48 : 28));
        aura.setColorAt(1.0, Qt::transparent);
        p.setPen(Qt::NoPen);
        p.setBrush(aura);
        p.drawEllipse(frame.center(), frame.width() * 0.68, frame.height() * 0.68);

        // Frosted glass frame
        p.setBrush(m_hovered ? m_tokens.surfaceHover : m_tokens.surfaceGlass);
        QLinearGradient rimGrad(frame.topLeft(), frame.bottomRight());
        rimGrad.setColorAt(0.0, withAlpha(m_tokens.accent, m_hovered ? 220 : 145));
        rimGrad.setColorAt(1.0, withAlpha(m_tokens.accent2, m_hovered ? 220 : 145));
        p.setPen(QPen(QBrush(rimGrad), m_hovered ? 2.0 : 1.5));
        p.drawRoundedRect(frame, r, r);

        // Crisp instance artwork
        const QRect iconRect = frame.adjusted(18.0, 18.0, -18.0, -18.0).toRect();
        m_icon.paint(&p, iconRect, Qt::AlignCenter);

        if (m_hovered) {
            p.setBrush(withAlpha(Qt::black, 115));
            p.setPen(Qt::NoPen);
            QPainterPath pill;
            pill.addRoundedRect(QRectF(frame.center().x() - 36.0, frame.bottom() - 28.0, 72.0, 20.0), 10.0, 10.0);
            p.drawPath(pill);
            p.setPen(Qt::white);
            QFont f = font();
            f.setPixelSize(10);
            f.setWeight(QFont::DemiBold);
            p.setFont(f);
            p.drawText(QRectF(frame.center().x() - 36.0, frame.bottom() - 28.0, 72.0, 20.0), Qt::AlignCenter, QObject::tr("Change"));
        }
    }

   private:
    QIcon m_icon;
    DesignTokens m_tokens;
    std::function<void()> m_onClick;
    bool m_hovered = false;
};

class DockMiniIcon : public QWidget {
   public:
    explicit DockMiniIcon(QWidget* parent = nullptr) : QWidget(parent)
    {
        setFixedSize(48, 48);
        m_tokens = DesignTokens::current();
    }
    void setData(const QIcon& icon, const DesignTokens& tokens)
    {
        m_icon = icon;
        m_tokens = tokens;
        update();
    }
   protected:
    void paintEvent(QPaintEvent* /*event*/) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);
        const QRectF frame = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        p.setBrush(withAlpha(m_tokens.raisedBg, 200));
        p.setPen(QPen(m_tokens.borderSubtle, 1.0));
        p.drawRoundedRect(frame, 12.0, 12.0);
        m_icon.paint(&p, frame.adjusted(7.0, 7.0, -7.0, -7.0).toRect(), Qt::AlignCenter);
    }
   private:
    QIcon m_icon;
    DesignTokens m_tokens;
};

class AccountPill : public QWidget {
   public:
    explicit AccountPill(std::function<void()> onClick, QWidget* parent = nullptr)
        : QWidget(parent), m_onClick(std::move(onClick))
    {
        setCursor(Qt::PointingHandCursor);
        setMouseTracking(true);
        setFixedHeight(32);
        setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        m_tokens = DesignTokens::current();
    }
    void setData(const QString& name, const QPixmap& face, const QColor& statusColor, const DesignTokens& tokens)
    {
        m_name = name.isEmpty() ? QObject::tr("No Account") : name;
        m_face = face;
        m_statusColor = statusColor.isValid() ? statusColor : tokens.textMuted;
        m_tokens = tokens;
        QFont f = font();
        f.setPixelSize(12);
        f.setWeight(QFont::Medium);
        setFixedWidth(qBound(108, 10 + 20 + 8 + QFontMetrics(f).horizontalAdvance(m_name) + 16, 220));
        update();
    }
   protected:
    void enterEvent(QEnterEvent* /*event*/) override { m_hovered = true; update(); }
    void leaveEvent(QEvent* /*event*/) override { m_hovered = false; update(); }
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
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);
        const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        p.setBrush(m_hovered ? m_tokens.surfaceHover : withAlpha(m_tokens.raisedBg, 145));
        p.setPen(QPen(m_hovered ? m_tokens.borderGlow : m_tokens.borderSubtle, 1.0));
        p.drawRoundedRect(r, 16.0, 16.0);

        const QRectF faceR(6.0, 6.0, 20.0, 20.0);
        if (!m_face.isNull()) {
            p.save();
            QPainterPath clip;
            clip.addRoundedRect(faceR, 5.0, 5.0);
            p.setClipPath(clip);
            p.drawPixmap(faceR.toRect(), m_face);
            p.restore();
        } else {
            FaustIcons::render(&p, faceR.adjusted(2.0, 2.0, -2.0, -2.0), FaustIcons::Icon::User, m_tokens.textSecondary, 1.75);
        }

        p.setBrush(m_statusColor);
        p.setPen(QPen(m_tokens.surfaceSolid, 1.2));
        p.drawEllipse(QPointF(faceR.right() - 1.0, faceR.bottom() - 1.0), 3.3, 3.3);

        QFont f = font();
        if (!m_tokens.fontFamily.isEmpty()) {
            f.setFamily(m_tokens.fontFamily);
        }
        f.setPixelSize(12);
        f.setWeight(QFont::Medium);
        p.setFont(f);
        p.setPen(m_tokens.textPrimary);
        const int avail = qMax(24, width() - 44);
        p.drawText(QRectF(33.0, 0.0, avail, height()), Qt::AlignLeft | Qt::AlignVCenter,
                   QFontMetrics(f).elidedText(m_name, Qt::ElideRight, avail));
    }
   private:
    QString m_name;
    QPixmap m_face;
    QColor m_statusColor;
    DesignTokens m_tokens;
    std::function<void()> m_onClick;
    bool m_hovered = false;
};

class GlassSurfaceFrame : public QWidget {
   public:
    explicit GlassSurfaceFrame(int radiusOffset, bool topGlowEdge, QWidget* parent = nullptr)
        : QWidget(parent), m_radiusOffset(radiusOffset), m_topGlowEdge(topGlowEdge)
    {
        m_tokens = DesignTokens::current();
        setAutoFillBackground(false);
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
        const qreal r = static_cast<qreal>(m_tokens.baseRadius == 0 ? 0 : qBound(10, m_tokens.cardRadius() + m_radiusOffset, 26));
        const QRectF bg = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);

        QColor glass = m_tokens.surfaceGlass;
        if (m_topGlowEdge && glass.alpha() < 180) {
            glass.setAlpha(m_tokens.isDark ? 195 : 225);
        }
        p.setBrush(glass);
        p.setPen(QPen(m_tokens.borderSubtle, 1.0));
        p.drawRoundedRect(bg, r, r);

        if (m_topGlowEdge) {
            QLinearGradient edge(bg.topLeft(), bg.topRight());
            edge.setColorAt(0.0, Qt::transparent);
            edge.setColorAt(0.25, withAlpha(m_tokens.accent, 145));
            edge.setColorAt(0.75, withAlpha(m_tokens.accent2, 145));
            edge.setColorAt(1.0, Qt::transparent);
            p.setPen(QPen(QBrush(edge), 1.5));
            p.drawLine(QPointF(bg.left() + r, bg.top() + 0.5), QPointF(bg.right() - r, bg.top() + 0.5));
        } else {
            // Subtle radiant corner glow inside hero spotlight card
            QRadialGradient orb1(QPointF(bg.left() + bg.width() * 0.16, bg.center().y()), bg.height() * 0.95);
            orb1.setColorAt(0.0, withAlpha(m_tokens.accent, m_tokens.isDark ? 42 : 26));
            orb1.setColorAt(1.0, Qt::transparent);
            p.save();
            QPainterPath clip;
            clip.addRoundedRect(bg, r, r);
            p.setClipPath(clip);
            p.fillRect(bg, orb1);

            QRadialGradient orb2(QPointF(bg.right() - bg.width() * 0.14, bg.top() + bg.height() * 0.25), bg.height() * 0.8);
            orb2.setColorAt(0.0, withAlpha(m_tokens.accent2, m_tokens.isDark ? 36 : 22));
            orb2.setColorAt(1.0, Qt::transparent);
            p.fillRect(bg, orb2);
            p.restore();
        }
    }
   private:
    DesignTokens m_tokens;
    int m_radiusOffset;
    bool m_topGlowEdge;
};

class CarouselCardContent : public QWidget {
   public:
    explicit CarouselCardContent(QWidget* parent = nullptr) : QWidget(parent)
    {
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
        m_tokens = DesignTokens::current();
    }
    void setData(const QIcon& icon, const QString& title, const QString& sub, bool running, bool selected, const DesignTokens& tokens)
    {
        m_icon = icon;
        m_title = title;
        m_sub = sub;
        m_running = running;
        m_selected = selected;
        m_tokens = tokens;
        update();
    }
   protected:
    void paintEvent(QPaintEvent* /*event*/) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);

        const QRectF iconWell(10.0, (height() - 40.0) * 0.5, 40.0, 40.0);
        p.setBrush(withAlpha(m_tokens.raisedBg, 180));
        p.setPen(QPen(m_selected ? m_tokens.borderGlow : m_tokens.borderSubtle, 1.0));
        p.drawRoundedRect(iconWell, 10.0, 10.0);
        m_icon.paint(&p, iconWell.adjusted(5.0, 5.0, -5.0, -5.0).toRect(), Qt::AlignCenter);

        if (m_running) {
            p.setBrush(m_tokens.positive);
            p.setPen(QPen(m_tokens.surfaceSolid, 1.2));
            p.drawEllipse(QPointF(iconWell.right() - 1.0, iconWell.top() + 3.0), 4.0, 4.0);
        }

        const int textLeft = 58;
        const int textW = qMax(24, width() - textLeft - 10);

        QFont tf = font();
        if (!m_tokens.fontFamily.isEmpty()) {
            tf.setFamily(m_tokens.fontFamily);
        }
        tf.setPixelSize(12);
        tf.setWeight(m_selected ? QFont::DemiBold : QFont::Medium);
        p.setFont(tf);
        p.setPen(m_tokens.textPrimary);
        p.drawText(QRect(textLeft, 14, textW, 18), Qt::AlignLeft | Qt::AlignVCenter,
                   QFontMetrics(tf).elidedText(m_title, Qt::ElideRight, textW));

        QFont sf = font();
        sf.setPixelSize(10);
        sf.setWeight(QFont::Normal);
        p.setFont(sf);
        p.setPen(m_running ? m_tokens.positive : m_tokens.textMuted);
        p.drawText(QRect(textLeft, 34, textW, 16), Qt::AlignLeft | Qt::AlignVCenter,
                   QFontMetrics(sf).elidedText(m_running ? QObject::tr("In Game") : m_sub, Qt::ElideRight, textW));
    }
   private:
    QIcon m_icon;
    QString m_title;
    QString m_sub;
    bool m_running = false;
    bool m_selected = false;
    DesignTokens m_tokens;
};

}  // namespace

HeroStagePage::HeroStagePage(QWidget* parent) : QWidget(parent)
{
    m_tokens = DesignTokens::current();
    setAutoFillBackground(false);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(28, 16, 28, 18);
    root->setSpacing(12);

    // 1. Top Utility Strip
    {
        auto* topRow = new QHBoxLayout;
        topRow->setSpacing(12);

        m_countPill = new QLabel(tr("Ready to play"), this);
        m_countPill->setFixedHeight(32);
        m_countPill->setAlignment(Qt::AlignCenter);
        topRow->addWidget(m_countPill);

        topRow->addStretch(1);

        m_searchFrame = new QWidget(this);
        m_searchFrame->setFixedHeight(36);
        m_searchFrame->setMinimumWidth(220);
        m_searchFrame->setMaximumWidth(320);
        auto* sLay = new QHBoxLayout(m_searchFrame);
        sLay->setContentsMargins(12, 0, 12, 0);
        sLay->setSpacing(8);

        auto* sIcon = new QLabel(m_searchFrame);
        sIcon->setFixedSize(16, 16);
        sIcon->setObjectName(QStringLiteral("heroSearchIcon"));
        sLay->addWidget(sIcon);

        m_searchEdit = new QLineEdit(m_searchFrame);
        m_searchEdit->setPlaceholderText(tr("Search instances..."));
        m_searchEdit->setClearButtonEnabled(true);
        m_searchEdit->setFrame(false);
        sLay->addWidget(m_searchEdit, 1);

        connect(m_searchEdit, &QLineEdit::textChanged, this, [this](const QString& text) {
            m_searchFilter = text.trimmed();
            rebuildCarousel();
        });
        connect(m_searchEdit, &QLineEdit::returnPressed, this, [this] {
            if (!m_searchFilter.isEmpty()) {
                emit openLibraryWithSearch(m_searchFilter);
            }
        });

        topRow->addWidget(m_searchFrame);

        m_newBtn = new PillButton(FaustIcons::Icon::Plus, tr("New Instance"), PillButton::Style::Gradient,
                                  [this] { emit addInstanceClicked(); }, this);
        topRow->addWidget(m_newBtn);

        root->addLayout(topRow);
    }

    // 1b. Smart Crash Diagnosis Card (hidden when no crash or dismissed)
    {
        m_crashCard = new CrashDiagnosisCard(this);
        m_crashCard->hide();
        connect(m_crashCard, &CrashDiagnosisCard::openModsClicked, this, [this] { emit modsClicked(); });
        connect(m_crashCard, &CrashDiagnosisCard::boostRamClicked, this, [this] {
            if (!m_selected) {
                return;
            }
            int newMaxMb = 0;
            if (JvmPresets::boostMemory(m_selected.data(), 2048, &newMaxMb)) {
                FaustAudio::play(FaustAudio::Sound::Success);
                ToastNotification::showMessage(window(), tr("Memory boosted to %1 MB").arg(newMaxMb), ToastKind::Success, 2600);
                m_lastAnalyzedCrashId.clear();
                updatePresetPills();
                updateCrashCard();
            } else {
                FaustAudio::play(FaustAudio::Sound::Warning);
                ToastNotification::showMessage(window(), tr("Memory is already at the safe maximum"), ToastKind::Warning, 2400);
            }
        });
        connect(m_crashCard, &CrashDiagnosisCard::openLogClicked, this, [this] {
            if (!m_activeCrashLogPath.isEmpty() && QFileInfo::exists(m_activeCrashLogPath)) {
                QDesktopServices::openUrl(QUrl::fromLocalFile(m_activeCrashLogPath));
            } else {
                emit consoleClicked();
            }
        });
        connect(m_crashCard, &CrashDiagnosisCard::copyReportClicked, this, [this](const QString& text) {
            if (QClipboard* cb = QApplication::clipboard()) {
                cb->setText(text);
            }
            FaustAudio::play(FaustAudio::Sound::Success);
            ToastNotification::showMessage(window(), tr("Crash report copied"), ToastKind::Success, 2200);
        });
        connect(m_crashCard, &CrashDiagnosisCard::dismissClicked, this, [this] {
            if (m_selected) {
                m_dismissedCrashIds.insert(m_selected->id());
            }
            m_crashCard->hide();
        });
        root->addWidget(m_crashCard);
    }

    // 2. Center Hero Spotlight Stage
    {
        m_heroSurface = new GlassSurfaceFrame(4, false, this);
        m_heroSurface->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
        m_heroSurface->setMinimumHeight(216);

        auto* surfaceLay = new QVBoxLayout(m_heroSurface);
        surfaceLay->setContentsMargins(32, 20, 32, 20);
        surfaceLay->setSpacing(0);

        m_heroStack = new QStackedWidget(m_heroSurface);
        m_heroStack->setAutoFillBackground(false);

        // Populated hero content
        m_heroContent = new QWidget(m_heroStack);
        m_heroContent->setAutoFillBackground(false);
        auto* contentLay = new QHBoxLayout(m_heroContent);
        contentLay->setContentsMargins(0, 0, 0, 0);
        contentLay->setSpacing(28);

        m_artworkBtn = new ArtworkButton([this] { emit changeIconClicked(); }, m_heroContent);
        contentLay->addWidget(m_artworkBtn, 0, Qt::AlignVCenter);

        auto* infoCol = new QVBoxLayout;
        infoCol->setSpacing(10);
        infoCol->addStretch(1);

        m_heroTitle = new QLabel(m_heroContent);
        m_heroTitle->setWordWrap(true);
        infoCol->addWidget(m_heroTitle);

        m_chipRow = new QHBoxLayout;
        m_chipRow->setSpacing(8);
        m_chipRow->setContentsMargins(0, 0, 0, 0);
        infoCol->addLayout(m_chipRow);

        m_actionRow = new QHBoxLayout;
        m_actionRow->setSpacing(0);
        m_actionRow->setContentsMargins(0, 4, 0, 0);

        auto* actionWrap = new QWidget(m_heroContent);
        actionWrap->setAutoFillBackground(false);
        actionWrap->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
        auto* flow = new ActionFlowLayout(6, 6, actionWrap);
        auto addActionPill = [flow, actionWrap](FaustIcons::Icon icon, const QString& label, PillButton::Style style,
                                                std::function<void()> onClick) {
            auto* btn = new PillButton(icon, label, style, std::move(onClick), actionWrap);
            btn->setCompact(true);
            flow->addWidget(btn);
            return btn;
        };

        addActionPill(FaustIcons::Icon::Mods, tr("Mods"), PillButton::Style::Glass, [this] { emit modsClicked(); });
        addActionPill(FaustIcons::Icon::Edit, tr("Edit"), PillButton::Style::Glass, [this] { emit editClicked(); });
        addActionPill(FaustIcons::Icon::Folder, tr("Folder"), PillButton::Style::Glass, [this] { emit folderClicked(); });
        addActionPill(FaustIcons::Icon::Console, tr("Console"), PillButton::Style::Glass, [this] { emit consoleClicked(); });
        addActionPill(FaustIcons::Icon::Copy, tr("Copy"), PillButton::Style::Glass, [this] { emit copyClicked(); });
        addActionPill(FaustIcons::Icon::Export, tr("Export"), PillButton::Style::Glass, [this] { emit exportClicked(); });
        addActionPill(FaustIcons::Icon::Shortcut, tr("Shortcut"), PillButton::Style::Glass, [this] { emit shortcutClicked(); });
        addActionPill(FaustIcons::Icon::Trash, tr("Delete"), PillButton::Style::Glass, [this] { emit deleteClicked(); });
        m_killPill = addActionPill(FaustIcons::Icon::Kill, tr("Kill"), PillButton::Style::Danger, [this] { emit stopClicked(); });
        m_killPill->hide();

        m_actionRow->addWidget(actionWrap, 1);
        infoCol->addLayout(m_actionRow);

        // Quick JVM Performance Presets Row
        m_presetRow = new QHBoxLayout;
        m_presetRow->setSpacing(6);
        m_presetRow->setContentsMargins(0, 2, 0, 0);

        m_presetLabel = new QLabel(tr("Performance"), m_heroContent);
        m_presetRow->addWidget(m_presetLabel);
        m_presetRow->addSpacing(4);

        const double totalRamGb = static_cast<double>(JvmPresets::systemTotalRamMb()) / 1024.0;
        const QString ramLine = tr("System RAM: %1 GB").arg(QString::number(totalRamGb, 'f', 1));
        for (const auto& preset : JvmPresets::all()) {
            auto* chip = new PresetChipButton(
                preset.id, preset.label,
                [this](JvmPresetId id) {
                    if (!m_selected) {
                        return;
                    }
                    QString summary;
                    if (JvmPresets::applyPreset(m_selected.data(), id, &summary)) {
                        FaustAudio::play(FaustAudio::Sound::Click);
                        updatePresetPills();
                        ToastNotification::showMessage(window(), summary, ToastKind::Success, 2600);
                    }
                },
                m_heroContent);
            chip->setToolTip(QStringLiteral("%1\n%2").arg(preset.tooltip, ramLine));
            m_presetRow->addWidget(chip);
            m_presetBtns.append(chip);
        }
        m_presetRow->addStretch(1);
        infoCol->addLayout(m_presetRow);

        infoCol->addStretch(1);
        contentLay->addLayout(infoCol, 1);

        // Empty hero state
        m_heroEmpty = new QWidget(m_heroStack);
        m_heroEmpty->setAutoFillBackground(false);
        auto* emptyLay = new QVBoxLayout(m_heroEmpty);
        emptyLay->setSpacing(14);
        emptyLay->setAlignment(Qt::AlignCenter);

        auto* emptyTitle = new QLabel(tr("Create Your First Instance"), m_heroEmpty);
        emptyTitle->setObjectName(QStringLiteral("heroEmptyTitle"));
        emptyTitle->setAlignment(Qt::AlignCenter);
        emptyLay->addWidget(emptyTitle);

        auto* emptySub = new QLabel(tr("Launch vanilla Minecraft or install modpacks from Modrinth and CurseForge in one click."),
                                    m_heroEmpty);
        emptySub->setObjectName(QStringLiteral("heroEmptySub"));
        emptySub->setAlignment(Qt::AlignCenter);
        emptySub->setWordWrap(true);
        emptySub->setMinimumHeight(44);
        emptySub->setMaximumWidth(600);
        emptyLay->addWidget(emptySub, 0, Qt::AlignHCenter);

        m_emptyCreateBtn = new PillButton(FaustIcons::Icon::Sparkles, tr("Create Your First Instance"), PillButton::Style::Gradient,
                                          [this] { emit addInstanceClicked(); }, m_heroEmpty);
        emptyLay->addWidget(m_emptyCreateBtn, 0, Qt::AlignHCenter);

        m_heroStack->addWidget(m_heroContent);
        m_heroStack->addWidget(m_heroEmpty);
        surfaceLay->addWidget(m_heroStack);
        root->addWidget(m_heroSurface, 1);
    }

    // 3. Quick-Switch Horizontal Carousel
    {
        m_carouselLabel = new QLabel(tr("Quick Switch"), this);
        root->addWidget(m_carouselLabel);

        m_carouselScroll = new TransparentScrollArea(this);
        m_carouselScroll->setWidgetResizable(true);
        m_carouselScroll->setFixedHeight(80);
        m_carouselScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        m_carouselScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);

        m_carouselContainer = new QWidget(m_carouselScroll);
        m_carouselContainer->setAutoFillBackground(false);
        m_carouselLayout = new QHBoxLayout(m_carouselContainer);
        m_carouselLayout->setContentsMargins(0, 2, 0, 2);
        m_carouselLayout->setSpacing(10);
        m_carouselLayout->addStretch(1);

        m_carouselScroll->setWidget(m_carouselContainer);
        root->addWidget(m_carouselScroll);
    }

    // 4. HUGE Prominent Bottom Play Dock
    {
        m_playDock = new GlassSurfaceFrame(0, true, this);
        m_playDock->setFixedHeight(96);

        auto* dockLay = new QHBoxLayout(m_playDock);
        dockLay->setContentsMargins(20, 14, 20, 14);
        dockLay->setSpacing(16);

        m_dockIconWidget = new DockMiniIcon(m_playDock);
        dockLay->addWidget(m_dockIconWidget, 0, Qt::AlignVCenter);

        auto* dockTextCol = new QVBoxLayout;
        dockTextCol->setSpacing(3);
        dockTextCol->addStretch(1);
        m_dockTitle = new QLabel(tr("No Instance Selected"), m_playDock);
        dockTextCol->addWidget(m_dockTitle);
        m_dockSubtitle = new QLabel(tr("Create or choose an instance to launch"), m_playDock);
        dockTextCol->addWidget(m_dockSubtitle);
        dockTextCol->addStretch(1);
        dockLay->addLayout(dockTextCol, 1);

        m_dockAccountPill = new AccountPill([this] { emit accountClicked(); }, m_playDock);
        dockLay->addWidget(m_dockAccountPill, 0, Qt::AlignVCenter);

        m_stopBtn = new PillButton(FaustIcons::Icon::Stop, tr("STOP"), PillButton::Style::Danger,
                                   [this] { emit stopClicked(); }, m_playDock);
        m_stopBtn->setFixedHeight(48);
        m_stopBtn->hide();
        dockLay->addWidget(m_stopBtn, 0, Qt::AlignVCenter);

        m_playBtn = new HeroPlayButton(m_playDock);
        m_playBtn->setMinimumSize(268, 64);
        m_playBtn->setMaximumWidth(320);
        connect(m_playBtn, &HeroPlayButton::clicked, this, [this] { emit playClicked(); });
        dockLay->addWidget(m_playBtn, 0, Qt::AlignVCenter);

        root->addWidget(m_playDock);
    }

    applyDesignTokens(m_tokens);
}

void HeroStagePage::paintEvent(QPaintEvent* /*event*/)
{
    // Transparent so AmbientCanvas shines right through behind the hero stage
}

void HeroStagePage::focusSearch()
{
    if (m_searchEdit) {
        m_searchEdit->setFocus();
        m_searchEdit->selectAll();
    }
}

void HeroStagePage::applyDesignTokens(const DesignTokens& tokens)
{
    m_tokens = tokens;

    if (auto* heroGlass = dynamic_cast<GlassSurfaceFrame*>(m_heroSurface)) {
        heroGlass->applyTokens(tokens);
    }
    if (auto* dockGlass = dynamic_cast<GlassSurfaceFrame*>(m_playDock)) {
        dockGlass->applyTokens(tokens);
    }

    // Count pill
    m_countPill->setStyleSheet(
        QStringLiteral(
            "QLabel { background-color: %1; color: %2; border: 1px solid %3; "
            "border-radius: 16px; padding: 0px 14px; font-size: 12px; font-weight: 600; }")
            .arg(tokens.surfaceGlass.name(QColor::HexArgb), tokens.textSecondary.name(), tokens.borderSubtle.name(QColor::HexArgb)));

    // Search pill
    m_searchFrame->setStyleSheet(
        QStringLiteral(
            "QWidget { background-color: %1; border: 1px solid %2; border-radius: 18px; }"
            "QLineEdit { background: transparent; border: none; color: %3; font-size: 12px; selection-background-color: %4; }"
            "QLabel#heroSearchIcon { background: transparent; border: none; }")
            .arg(tokens.surfaceGlass.name(QColor::HexArgb), tokens.borderSubtle.name(QColor::HexArgb),
                 tokens.textPrimary.name(), tokens.accent.name()));
    if (auto* sIcon = m_searchFrame->findChild<QLabel*>(QStringLiteral("heroSearchIcon"))) {
        sIcon->setPixmap(FaustIcons::makeIcon(FaustIcons::Icon::Search, tokens.textSecondary, 16).pixmap(16, 16));
    }

    // Hero title typography
    QFont tf = font();
    if (!tokens.fontFamily.isEmpty()) {
        tf.setFamily(tokens.fontFamily);
    }
    tf.setPixelSize(34);
    tf.setWeight(QFont::Bold);
    m_heroTitle->setFont(tf);
    m_heroTitle->setStyleSheet(QStringLiteral("color: %1; background: transparent;").arg(tokens.textPrimary.name()));

    if (auto* et = m_heroEmpty->findChild<QLabel*>(QStringLiteral("heroEmptyTitle"))) {
        QFont ef = tf;
        ef.setPixelSize(28);
        et->setFont(ef);
        et->setStyleSheet(QStringLiteral("color: %1; background: transparent;").arg(tokens.textPrimary.name()));
    }
    if (auto* es = m_heroEmpty->findChild<QLabel*>(QStringLiteral("heroEmptySub"))) {
        es->setStyleSheet(QStringLiteral("color: %1; font-size: 14px; background: transparent;").arg(tokens.textSecondary.name()));
    }

    m_carouselLabel->setStyleSheet(
        QStringLiteral("color: %1; font-size: 12px; font-weight: 600; background: transparent;").arg(tokens.textSecondary.name()));

    QFont dtFont = font();
    if (!tokens.fontFamily.isEmpty()) {
        dtFont.setFamily(tokens.fontFamily);
    }
    dtFont.setPixelSize(16);
    dtFont.setWeight(QFont::DemiBold);
    m_dockTitle->setFont(dtFont);
    m_dockTitle->setStyleSheet(QStringLiteral("color: %1; background: transparent;").arg(tokens.textPrimary.name()));
    m_dockSubtitle->setStyleSheet(QStringLiteral("color: %1; font-size: 12px; background: transparent;").arg(tokens.textSecondary.name()));

    if (auto* nb = dynamic_cast<PillButton*>(m_newBtn)) {
        nb->applyTokens(tokens);
    }
    if (auto* eb = dynamic_cast<PillButton*>(m_emptyCreateBtn)) {
        eb->applyTokens(tokens);
    }
    if (auto* sb = dynamic_cast<PillButton*>(m_stopBtn)) {
        sb->applyTokens(tokens);
    }
    if (auto* kp = dynamic_cast<PillButton*>(m_killPill)) {
        kp->applyTokens(tokens);
    }
    if (m_actionRow->count() > 0 && m_actionRow->itemAt(0)->widget() && m_actionRow->itemAt(0)->widget()->layout()) {
        QLayout* flow = m_actionRow->itemAt(0)->widget()->layout();
        for (int i = 0; i < flow->count(); ++i) {
            if (auto* pb = dynamic_cast<PillButton*>(flow->itemAt(i)->widget())) {
                pb->applyTokens(tokens);
            }
        }
        flow->invalidate();
        flow->activate();
    }

    if (m_crashCard) {
        m_crashCard->applyDesignTokens(tokens);
    }

    if (m_presetLabel) {
        QFont pf = font();
        if (!tokens.fontFamily.isEmpty()) {
            pf.setFamily(tokens.fontFamily);
        }
        pf.setPixelSize(11);
        pf.setWeight(QFont::Medium);
        m_presetLabel->setFont(pf);
        m_presetLabel->setStyleSheet(QStringLiteral("color: %1; background: transparent;").arg(tokens.textMuted.name()));
    }
    for (QWidget* w : m_presetBtns) {
        if (auto* chip = dynamic_cast<PresetChipButton*>(w)) {
            chip->applyTokens(tokens);
        }
    }

    m_playBtn->applyDesignTokens(tokens);
    if (auto* ap = dynamic_cast<AccountPill*>(m_dockAccountPill)) {
        ap->setData(m_accountName, m_accountFace, m_accountStatusColor, tokens);
    }

    updateHeroContent();
    rebuildCarousel();
    updatePlayDock();
    update();
}

void HeroStagePage::setInstances(const QList<MinecraftInstance*>& instances, MinecraftInstance* selected)
{
    m_instances.clear();
    m_instances.reserve(instances.size());
    for (auto* inst : instances) {
        m_instances.append(inst);
    }
    m_selected = selected;

    const int n = static_cast<int>(instances.size());
    m_countPill->setText(n == 1 ? tr("1 instance") : tr("%1 instances").arg(n));

    updateHeroContent();
    rebuildCarousel();
    updatePlayDock();
}

void HeroStagePage::setAccountSummary(const QString& displayName, const QPixmap& face, const QColor& statusColor)
{
    m_accountName = displayName;
    m_accountFace = face;
    m_accountStatusColor = statusColor;
    if (auto* ap = dynamic_cast<AccountPill*>(m_dockAccountPill)) {
        ap->setData(m_accountName, m_accountFace, m_accountStatusColor, m_tokens);
    }
}

void HeroStagePage::refreshSelectedState()
{
    updateHeroContent();
    updatePlayDock();
    rebuildCarousel();
}

void HeroStagePage::updateHeroContent()
{
    if (!m_selected || m_instances.isEmpty()) {
        m_heroStack->setCurrentWidget(m_heroEmpty);
        updateActionButtons();
        updatePresetPills();
        updateCrashCard();
        return;
    }

    m_heroStack->setCurrentWidget(m_heroContent);
    const InstanceDisplayMeta meta = readMeta(m_selected.data(), m_tokens);

    const QIcon icon = APPLICATION->icons()->getIcon(m_selected->iconKey());
    if (auto* ab = dynamic_cast<ArtworkButton*>(m_artworkBtn)) {
        ab->setIconData(icon, m_tokens);
    }
    m_heroTitle->setText(m_selected->name());

    // Rebuild metadata chips cleanly
    while (QLayoutItem* item = m_chipRow->takeAt(0)) {
        if (QWidget* w = item->widget()) {
            w->deleteLater();
        }
        delete item;
    }

    if (!meta.loader.isEmpty()) {
        m_chipRow->addWidget(new MetaChip(meta.loader, meta.loaderColor, FaustIcons::Icon::Layers, true, false, m_heroContent));
    }
    if (!meta.mcVersion.isEmpty()) {
        m_chipRow->addWidget(new MetaChip(meta.mcVersion, m_tokens.accent2, FaustIcons::Icon::Cpu, true, false, m_heroContent));
    }
    m_chipRow->addWidget(new MetaChip(meta.playtime, m_tokens.textSecondary, FaustIcons::Icon::Clock, true, false, m_heroContent));
    m_chipRow->addWidget(new MetaChip(meta.lastPlayed, m_tokens.textSecondary, FaustIcons::Icon::Calendar, true, false, m_heroContent));
    m_chipRow->addWidget(new MetaChip(meta.statusText, meta.statusColor, FaustIcons::Icon::Check, false, true, m_heroContent));
    m_chipRow->addStretch(1);

    updateActionButtons();
    updatePresetPills();
    updateCrashCard();
}

void HeroStagePage::updateCrashCard()
{
    if (!m_crashCard) {
        return;
    }
    if (!m_selected || !m_selected->hasCrashed() || m_dismissedCrashIds.contains(m_selected->id())) {
        m_activeCrashLogPath.clear();
        m_lastAnalyzedCrashId.clear();
        m_crashCard->clearReport();
        m_crashCard->hide();
        return;
    }

    const QString id = m_selected->id();
    if (m_lastAnalyzedCrashId != id || !m_crashCard->hasReport()) {
        const CrashReportInfo report = CrashAnalyzer::analyzeInstance(m_selected.data());
        m_lastAnalyzedCrashId = id;
        if (report.valid) {
            m_activeCrashLogPath = report.logPath;
            m_crashCard->setReport(report);
            m_crashCard->show();
        } else {
            m_activeCrashLogPath.clear();
            m_crashCard->clearReport();
            m_crashCard->hide();
        }
    }
}

void HeroStagePage::updatePresetPills()
{
    const bool hasSel = (m_selected != nullptr);
    const JvmPresetId activeId = hasSel ? JvmPresets::detectPreset(m_selected.data()) : JvmPresetId::Default;
    for (QWidget* w : m_presetBtns) {
        if (auto* chip = dynamic_cast<PresetChipButton*>(w)) {
            chip->setEnabledState(hasSel);
            chip->setActive(hasSel && chip->presetId() == activeId);
        }
    }
}

void HeroStagePage::updateActionButtons()
{
    const bool hasSel = (m_selected != nullptr);
    const bool running = hasSel && m_selected->isRunning();
    if (m_actionRow->count() > 0 && m_actionRow->itemAt(0)->widget() && m_actionRow->itemAt(0)->widget()->layout()) {
        QLayout* flow = m_actionRow->itemAt(0)->widget()->layout();
        for (int i = 0; i < flow->count(); ++i) {
            if (auto* pb = dynamic_cast<PillButton*>(flow->itemAt(i)->widget())) {
                if (pb == m_killPill) {
                    pb->setVisible(running);
                    pb->setEnabledState(running);
                } else {
                    pb->setEnabledState(hasSel);
                }
            }
        }
        flow->invalidate();
        flow->activate();
    }
}

void HeroStagePage::rebuildCarousel()
{
    while (QLayoutItem* item = m_carouselLayout->takeAt(0)) {
        if (QWidget* w = item->widget()) {
            w->deleteLater();
        }
        delete item;
    }
    m_carouselCards.clear();

    for (const auto& instPtr : m_instances) {
        MinecraftInstance* inst = instPtr.data();
        if (!inst) {
            continue;
        }
        if (!m_searchFilter.isEmpty() && !inst->name().contains(m_searchFilter, Qt::CaseInsensitive)) {
            continue;
        }

        const InstanceDisplayMeta meta = readMeta(inst, m_tokens);
        const bool isSelected = (m_selected == inst);

        auto* card = new HoverGlowCard(m_carouselContainer);
        card->setFixedSize(184, 64);
        card->setCornerRadiusOverride(qMin(m_tokens.cardRadius(), 14));
        card->setSelected(isSelected);
        card->applyDesignTokens(m_tokens);

        auto* cLay = new QHBoxLayout(card);
        cLay->setContentsMargins(0, 0, 0, 0);
        auto* content = new CarouselCardContent(card);
        content->setData(APPLICATION->icons()->getIcon(inst->iconKey()), inst->name(), meta.subLine, meta.running, isSelected, m_tokens);
        cLay->addWidget(content);

        const QString id = inst->id();
        connect(card, &HoverGlowCard::clicked, this, [this, id] { emit instanceSelected(id); });
        connect(card, &HoverGlowCard::doubleClicked, this, [this, id] {
            emit instanceSelected(id);
            emit playClicked();
        });
        connect(card, &HoverGlowCard::contextMenuRequested, this, [this, id](const QPoint& globalPos) {
            emit instanceContextMenuRequested(id, globalPos);
        });

        m_carouselLayout->addWidget(card);
        m_carouselCards.append(card);
    }

    m_carouselLayout->addStretch(1);
}

void HeroStagePage::updatePlayDock()
{
    if (!m_selected) {
        if (auto* di = dynamic_cast<DockMiniIcon*>(m_dockIconWidget)) {
            di->setData(APPLICATION->icons()->getIcon(QStringLiteral("default")), m_tokens);
        }
        m_dockTitle->setText(tr("No Instance Selected"));
        m_dockSubtitle->setText(tr("Create or choose an instance to launch"));
        m_stopBtn->hide();
        m_playBtn->setState(HeroPlayButton::State::Disabled);
        m_playBtn->setLabel(tr("PLAY"));
        m_playBtn->setSubLabel(QString());
        return;
    }

    const InstanceDisplayMeta meta = readMeta(m_selected.data(), m_tokens);
    if (auto* di = dynamic_cast<DockMiniIcon*>(m_dockIconWidget)) {
        di->setData(APPLICATION->icons()->getIcon(m_selected->iconKey()), m_tokens);
    }
    m_dockTitle->setText(m_selected->name());
    m_dockSubtitle->setText(meta.subLine.isEmpty() ? meta.statusText : QStringLiteral("%1 · %2").arg(meta.subLine, meta.statusText));

    m_stopBtn->setVisible(meta.running);
    if (meta.running) {
        m_playBtn->setState(HeroPlayButton::State::Running);
        m_playBtn->setLabel(tr("IN GAME"));
        m_playBtn->setSubLabel(meta.subLine);
    } else if (meta.launching) {
        m_playBtn->setState(HeroPlayButton::State::Launching);
        m_playBtn->setLabel(tr("LAUNCHING"));
        m_playBtn->setSubLabel(meta.subLine);
    } else if (!m_selected->canLaunch()) {
        m_playBtn->setState(HeroPlayButton::State::Disabled);
        m_playBtn->setLabel(tr("UNAVAILABLE"));
        m_playBtn->setSubLabel(meta.statusText);
    } else {
        m_playBtn->setState(HeroPlayButton::State::Ready);
        m_playBtn->setLabel(tr("PLAY"));
        m_playBtn->setSubLabel(meta.subLine);
    }
}
