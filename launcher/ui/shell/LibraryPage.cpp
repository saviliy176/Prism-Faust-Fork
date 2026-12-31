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

#include "LibraryPage.h"

#include <QCollator>
#include <QComboBox>
#include <QFontMetrics>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScrollArea>
#include <QVariantAnimation>
#include <QVBoxLayout>
#include <algorithm>
#include <functional>

#include "Application.h"
#include "InstanceList.h"
#include "MMCTime.h"
#include "icons/IconList.h"
#include "launch/LaunchTask.h"
#include "minecraft/MinecraftInstance.h"
#include "minecraft/PackProfile.h"
#include "ui/motion/HoverGlowCard.h"
#include "ui/motion/MotionSystem.h"
#include "ui/shell/TransparentScrollArea.h"
#include "ui/themes/FaustIcons.h"

namespace {

constexpr int kCardWidth = 228;
constexpr int kCardHeight = 176;
constexpr int kGridGap = 14;

QColor withAlpha(const QColor& c, int alpha)
{
    QColor out = c;
    out.setAlpha(std::clamp(alpha, 0, 255));
    return out;
}

struct LibMeta {
    QString mcVer;
    QString loader;
    QColor loaderColor;
    QString playtime;
    bool running = false;
    bool launching = false;
    bool hasError = false;
};

LibMeta readLibMeta(MinecraftInstance* inst, const DesignTokens& tokens)
{
    LibMeta m;
    if (!inst) {
        return m;
    }
    m.running = inst->isRunning();
    m.hasError = inst->hasVersionBroken() || inst->hasCrashed();
    if (LaunchTask* task = inst->getLaunchTask(); task && task->isRunning()) {
        m.launching = true;
    }
    if (PackProfile* profile = inst->getPackProfile()) {
        m.mcVer = profile->getComponentVersion(QStringLiteral("net.minecraft"));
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
    }
    return m;
}

class FilterChip : public QWidget {
   public:
    FilterChip(const QString& text, bool active, std::function<void()> onClick, QWidget* parent = nullptr)
        : QWidget(parent), m_text(text), m_active(active), m_onClick(std::move(onClick))
    {
        m_tokens = DesignTokens::current();
        setCursor(Qt::PointingHandCursor);
        setFixedHeight(30);
        QFont f = font();
        f.setPixelSize(12);
        f.setWeight(active ? QFont::DemiBold : QFont::Medium);
        setFixedWidth(14 + QFontMetrics(f).horizontalAdvance(text) + 14);
    }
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
        if (m_active) {
            QLinearGradient g(r.topLeft(), r.bottomRight());
            g.setColorAt(0.0, m_tokens.accent);
            g.setColorAt(1.0, m_tokens.accent2);
            p.setBrush(g);
            p.setPen(QPen(withAlpha(Qt::white, 90), 1.0));
        } else {
            p.setBrush(m_hov ? m_tokens.surfaceHover : m_tokens.surfaceGlass);
            p.setPen(QPen(m_hov ? m_tokens.borderGlow : m_tokens.borderSubtle, 1.0));
        }
        p.drawRoundedRect(r, 15.0, 15.0);

        QFont f = font();
        f.setPixelSize(12);
        f.setWeight(m_active ? QFont::DemiBold : QFont::Medium);
        p.setFont(f);
        p.setPen(m_active ? m_tokens.accentText : (m_hov ? m_tokens.textPrimary : m_tokens.textSecondary));
        p.drawText(rect(), Qt::AlignCenter, m_text);
    }
   private:
    QString m_text;
    bool m_active;
    std::function<void()> m_onClick;
    DesignTokens m_tokens;
    bool m_hov = false;
};

class LibNewBtn : public QWidget {
   public:
    explicit LibNewBtn(std::function<void()> onClick, QWidget* parent = nullptr) : QWidget(parent), m_onClick(std::move(onClick))
    {
        m_tokens = DesignTokens::current();
        setCursor(Qt::PointingHandCursor);
        setFixedHeight(36);
        setFixedWidth(138);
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
        QLinearGradient g(r.topLeft(), r.bottomRight());
        g.setColorAt(0.0, m_hov ? m_tokens.accent.lighter(112) : m_tokens.accent);
        g.setColorAt(1.0, m_hov ? m_tokens.accent2.lighter(112) : m_tokens.accent2);
        p.setBrush(g);
        p.setPen(QPen(withAlpha(Qt::white, m_hov ? 130 : 65), 1.0));
        p.drawRoundedRect(r, 12.0, 12.0);
        FaustIcons::render(&p, QRectF(14.0, (height() - 15.0) * 0.5, 15.0, 15.0), FaustIcons::Icon::Plus, m_tokens.accentText, 2.0);
        QFont f = font();
        f.setPixelSize(12);
        f.setWeight(QFont::DemiBold);
        p.setFont(f);
        p.setPen(m_tokens.accentText);
        p.drawText(QRectF(34.0, 0.0, width() - 44.0, height()), Qt::AlignLeft | Qt::AlignVCenter, QObject::tr("New Instance"));
    }
   private:
    DesignTokens m_tokens;
    std::function<void()> m_onClick;
    bool m_hov = false;
};

class LibActionBtn : public QWidget {
   public:
    enum class Style {
        Neutral,
        ActiveAccent,
        DangerSubtle,
        DangerOutline,
        DangerSolid
    };

    LibActionBtn(const QString& text,
                 FaustIcons::Icon icon,
                 bool hasIcon,
                 Style style,
                 std::function<void()> onClick,
                 int height = 34,
                 QWidget* parent = nullptr)
        : QWidget(parent)
        , m_text(text)
        , m_icon(icon)
        , m_hasIcon(hasIcon)
        , m_style(style)
        , m_onClick(std::move(onClick))
        , m_tokens(DesignTokens::current())
    {
        setAutoFillBackground(false);
        setCursor(Qt::PointingHandCursor);
        setFixedHeight(height);
        updateMetrics();
    }

    void setText(const QString& text)
    {
        if (m_text == text) {
            return;
        }
        m_text = text;
        updateMetrics();
        update();
    }

    void setStyleVariant(Style style)
    {
        if (m_style == style) {
            return;
        }
        m_style = style;
        update();
    }

    void setEnabledState(bool enabled)
    {
        if (isEnabled() == enabled) {
            return;
        }
        setEnabled(enabled);
        setCursor(enabled ? Qt::PointingHandCursor : Qt::ArrowCursor);
        update();
    }

    void applyTokens(const DesignTokens& tokens)
    {
        m_tokens = tokens;
        updateMetrics();
        update();
    }

   protected:
    void enterEvent(QEnterEvent* /*event*/) override
    {
        m_hov = true;
        update();
    }

    void leaveEvent(QEvent* /*event*/) override
    {
        m_hov = false;
        m_pressed = false;
        update();
    }

    void mousePressEvent(QMouseEvent* event) override
    {
        if (isEnabled() && event->button() == Qt::LeftButton) {
            m_pressed = true;
            update();
            event->accept();
            return;
        }
        QWidget::mousePressEvent(event);
    }

    void mouseReleaseEvent(QMouseEvent* event) override
    {
        const bool wasPressed = m_pressed;
        m_pressed = false;
        update();
        if (isEnabled() && wasPressed && event->button() == Qt::LeftButton && rect().contains(event->position().toPoint())) {
            if (m_onClick) {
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

        const bool en = isEnabled();
        if (!en) {
            p.setOpacity(0.45);
        }

        const qreal pressDrop = m_pressed && en ? 0.6 : 0.0;
        const QRectF r = QRectF(rect()).adjusted(0.5, 0.5 + pressDrop, -0.5, -0.5 + pressDrop);
        const qreal radius = static_cast<qreal>(qBound(8, m_tokens.controlRadius(), 14));

        QColor fg = m_tokens.textPrimary;
        QColor borderCol = m_tokens.borderSubtle;
        QColor fillCol = m_tokens.surfaceGlass;
        bool useDangerGrad = false;
        bool useAccentGrad = false;

        switch (m_style) {
            case Style::Neutral:
                fillCol = (m_hov && en) ? m_tokens.surfaceHover : m_tokens.surfaceGlass;
                borderCol = (m_hov && en) ? m_tokens.borderGlow : m_tokens.borderSubtle;
                fg = (m_hov && en) ? m_tokens.textPrimary : m_tokens.textSecondary;
                break;
            case Style::ActiveAccent:
                useAccentGrad = true;
                borderCol = withAlpha(Qt::white, (m_hov && en) ? 130 : 80);
                fg = m_tokens.accentText;
                break;
            case Style::DangerSubtle:
                fillCol = (m_hov && en) ? withAlpha(m_tokens.danger, m_tokens.isDark ? 56 : 36) : m_tokens.surfaceGlass;
                borderCol = (m_hov && en) ? withAlpha(m_tokens.danger, 175) : m_tokens.borderSubtle;
                fg = (m_hov && en) ? (m_tokens.isDark ? QColor(QStringLiteral("#FFE4E8")) : m_tokens.danger.darker(135))
                                   : m_tokens.danger;
                break;
            case Style::DangerOutline:
                fillCol = (m_hov && en) ? withAlpha(m_tokens.danger, m_tokens.isDark ? 58 : 34)
                                        : withAlpha(m_tokens.danger, m_tokens.isDark ? 24 : 16);
                borderCol = withAlpha(m_tokens.danger, (m_hov && en) ? 220 : 145);
                fg = m_tokens.isDark ? QColor(QStringLiteral("#FFD6DC")) : m_tokens.danger.darker(140);
                break;
            case Style::DangerSolid:
                useDangerGrad = true;
                borderCol = withAlpha(Qt::white, (m_hov && en) ? 120 : 65);
                fg = QColor(QStringLiteral("#FFFFFF"));
                break;
        }

        if (useDangerGrad) {
            QLinearGradient g(r.topLeft(), r.bottomRight());
            const QColor c1 = (m_hov && en) ? m_tokens.danger.lighter(112) : m_tokens.danger;
            const QColor c2 = (m_hov && en) ? m_tokens.danger.darker(104) : m_tokens.danger.darker(118);
            g.setColorAt(0.0, c1);
            g.setColorAt(1.0, c2);
            p.setBrush(g);
        } else if (useAccentGrad) {
            QLinearGradient g(r.topLeft(), r.bottomRight());
            g.setColorAt(0.0, (m_hov && en) ? m_tokens.accent.lighter(110) : m_tokens.accent);
            g.setColorAt(1.0, (m_hov && en) ? m_tokens.accent2.lighter(110) : m_tokens.accent2);
            p.setBrush(g);
        } else {
            p.setBrush(fillCol);
        }

        p.setPen(QPen(borderCol, 1.0));
        p.drawRoundedRect(r, radius, radius);

        QFont f = makeFont();
        p.setFont(f);
        p.setPen(fg);

        int textX = 12;
        if (m_hasIcon) {
            const qreal iconSize = 14.0;
            FaustIcons::render(&p, QRectF(12.0, (height() - iconSize) * 0.5 + pressDrop, iconSize, iconSize), m_icon, fg, 1.9);
            textX = 32;
        }
        p.drawText(QRectF(textX, pressDrop, width() - textX - 12.0, height()), Qt::AlignCenter, m_text);
    }

   private:
    QFont makeFont() const
    {
        QFont f = font();
        if (!m_tokens.fontFamily.isEmpty()) {
            f.setFamily(m_tokens.fontFamily);
        }
        f.setPixelSize(12);
        f.setWeight(QFont::DemiBold);
        return f;
    }

    void updateMetrics()
    {
        const QFontMetrics fm(makeFont());
        const int iconExtra = m_hasIcon ? 20 : 0;
        setFixedWidth(12 + iconExtra + fm.horizontalAdvance(m_text) + 12);
    }

    QString m_text;
    FaustIcons::Icon m_icon;
    bool m_hasIcon = false;
    Style m_style = Style::Neutral;
    std::function<void()> m_onClick;
    DesignTokens m_tokens;
    bool m_hov = false;
    bool m_pressed = false;
};

class SelectionBarWidget : public QWidget {
   public:
    explicit SelectionBarWidget(QWidget* parent = nullptr) : QWidget(parent), m_tokens(DesignTokens::current())
    {
        setAutoFillBackground(false);
        setFixedHeight(52);
    }

    void setHasSelection(bool hasSelection)
    {
        if (m_hasSelection == hasSelection) {
            return;
        }
        m_hasSelection = hasSelection;
        update();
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

        const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        const qreal radius = static_cast<qreal>(qBound(12, m_tokens.cardRadius(), 18));

        QPainterPath path;
        path.addRoundedRect(r, radius, radius);

        QColor fill = m_tokens.surfaceGlass;
        if (!fill.isValid()) {
            fill = m_tokens.surfaceSolid;
        }
        p.setPen(Qt::NoPen);
        p.setBrush(fill);
        p.drawPath(path);

        if (m_hasSelection) {
            QLinearGradient wash(r.topLeft(), r.bottomRight());
            wash.setColorAt(0.0, withAlpha(m_tokens.danger, m_tokens.isDark ? 36 : 22));
            wash.setColorAt(0.65, withAlpha(m_tokens.danger, m_tokens.isDark ? 10 : 6));
            wash.setColorAt(1.0, QColor(0, 0, 0, 0));
            p.setBrush(wash);
            p.drawPath(path);
        }

        const QColor borderCol = m_hasSelection ? withAlpha(m_tokens.danger, m_tokens.isDark ? 165 : 140)
                                                : m_tokens.borderGlow;
        p.setPen(QPen(borderCol, 1.0));
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
    }

   private:
    DesignTokens m_tokens;
    bool m_hasSelection = false;
};

class LibCardOverlay : public QWidget {
   public:
    LibCardOverlay(HoverGlowCard* owner, const QIcon& icon, const QString& title, const LibMeta& meta,
                   bool selected, bool selectMode, bool checked, const DesignTokens& tokens,
                   std::function<void()> onQuickPlay)
        : QWidget(owner)
        , m_owner(owner)
        , m_icon(icon)
        , m_title(title)
        , m_meta(meta)
        , m_selected(selected)
        , m_selectMode(selectMode)
        , m_checked(checked)
        , m_checkProgress(checked ? 1.0 : 0.0)
        , m_tokens(tokens)
        , m_onQuickPlay(std::move(onQuickPlay))
    {
        setMouseTracking(true);
        setAutoFillBackground(false);
    }

    void setSelectionState(bool selectMode, bool checked, bool selected, bool animate = true)
    {
        m_selectMode = selectMode;
        m_selected = selected;
        const bool changedCheck = (m_checked != checked);
        m_checked = checked;

        const qreal target = checked ? 1.0 : 0.0;
        if (!animate || !changedCheck) {
            if (m_checkAnim) {
                m_checkAnim->stop();
            }
            m_checkProgress = target;
            update();
            return;
        }

        const int duration = MotionSystem::durationMs(MotionKind::HoverPress);
        if (duration <= 0) {
            if (m_checkAnim) {
                m_checkAnim->stop();
            }
            m_checkProgress = target;
            update();
            return;
        }

        if (!m_checkAnim) {
            m_checkAnim = new QVariantAnimation(this);
            m_checkAnim->setEasingCurve(MotionSystem::easing());
            connect(m_checkAnim, &QVariantAnimation::valueChanged, this, [this](const QVariant& val) {
                m_checkProgress = std::clamp(val.toDouble(), 0.0, 1.0);
                update();
            });
        } else {
            m_checkAnim->stop();
        }
        m_checkAnim->setDuration(duration);
        m_checkAnim->setStartValue(m_checkProgress);
        m_checkAnim->setEndValue(target);
        m_checkAnim->start();
    }

   protected:
    QRectF quickPlayRect() const
    {
        return QRectF(width() - 46.0, 12.0, 34.0, 34.0);
    }

    QRectF checkboxRect() const
    {
        return QRectF(width() - 36.0, 12.0, 24.0, 24.0);
    }

    void mouseMoveEvent(QMouseEvent* event) override
    {
        if (m_selectMode) {
            if (m_playHov) {
                m_playHov = false;
                update();
            }
            setCursor(Qt::PointingHandCursor);
            event->ignore();
            return;
        }
        const bool over = quickPlayRect().contains(event->position());
        if (over != m_playHov) {
            m_playHov = over;
            setCursor(over ? Qt::PointingHandCursor : Qt::ArrowCursor);
            update();
        }
        event->ignore();
    }

    void leaveEvent(QEvent* event) override
    {
        m_playHov = false;
        update();
        QWidget::leaveEvent(event);
    }

    void mousePressEvent(QMouseEvent* event) override
    {
        if (!m_selectMode && event->button() == Qt::LeftButton && m_owner && m_owner->hoverProgress() > 0.15 &&
            quickPlayRect().contains(event->position())) {
            event->accept();
            return;
        }
        event->ignore();
    }

    void mouseReleaseEvent(QMouseEvent* event) override
    {
        if (!m_selectMode && event->button() == Qt::LeftButton && m_owner && m_owner->hoverProgress() > 0.15 &&
            quickPlayRect().contains(event->position())) {
            if (m_onQuickPlay) {
                m_onQuickPlay();
            }
            event->accept();
            return;
        }
        event->ignore();
    }

    void paintEvent(QPaintEvent* /*event*/) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);

        const qreal hov = m_owner ? m_owner->hoverProgress() : 0.0;
        const bool dangerActive = m_selectMode && m_checkProgress > 0.01;
        const QColor stripColor = dangerActive ? m_tokens.danger
                                               : (m_meta.loaderColor.isValid() ? m_meta.loaderColor : m_tokens.accent);

        // Subtle top accent ribbon
        QLinearGradient ribbon(QPointF(16.0, 0.0), QPointF(width() - 16.0, 0.0));
        ribbon.setColorAt(0.0, withAlpha(stripColor, (m_selected || dangerActive) ? 235 : (hov > 0.1 ? 190 : 120)));
        ribbon.setColorAt(1.0, withAlpha(dangerActive ? m_tokens.danger.darker(115) : m_tokens.accent2,
                                         (m_selected || dangerActive) ? 210 : (hov > 0.1 ? 160 : 80)));
        p.setPen(Qt::NoPen);
        p.setBrush(ribbon);
        p.drawRoundedRect(QRectF(16.0, 1.5, width() - 32.0, 3.0), 1.5, 1.5);

        // Rounded icon well
        const QRectF well(16.0, 14.0, 56.0, 56.0);
        p.setBrush(withAlpha(m_tokens.raisedBg, 190));
        p.setPen(QPen(withAlpha(stripColor, (m_selected || dangerActive) ? 180 : 85), 1.0));
        p.drawRoundedRect(well, 15.0, 15.0);
        m_icon.paint(&p, well.adjusted(8.0, 8.0, -8.0, -8.0).toRect(), Qt::AlignCenter);

        // Live status dot
        QColor dotCol = m_meta.running ? m_tokens.positive
                                       : (m_meta.launching ? m_tokens.accent2
                                                           : (m_meta.hasError ? m_tokens.danger : QColor()));
        if (dotCol.isValid()) {
            p.setBrush(dotCol);
            p.setPen(QPen(m_tokens.surfaceSolid, 1.5));
            p.drawEllipse(QPointF(well.right() - 2.0, well.top() + 4.0), 5.0, 5.0);
        }

        // Top-right control: checkbox badge in Select Mode, quick-play circle otherwise
        if (m_selectMode) {
            const QRectF cb = checkboxRect();
            const qreal r = 7.0;
            const QColor baseFill = m_tokens.isDark ? QColor(14, 18, 24, 190) : QColor(255, 255, 255, 225);
            const QColor baseBorder = hov > 0.1 ? withAlpha(m_tokens.danger, 185) : m_tokens.borderSubtle;

            // Unchecked base ring
            p.setBrush(baseFill);
            p.setPen(QPen(baseBorder, 1.5));
            p.drawRoundedRect(cb, r, r);

            // Animated checked danger badge
            if (m_checkProgress > 0.01) {
                p.save();
                p.setOpacity(m_checkProgress);
                const QPointF c = cb.center();
                const qreal scale = 0.72 + 0.28 * m_checkProgress;
                p.translate(c);
                p.scale(scale, scale);
                p.translate(-c);

                p.setBrush(m_tokens.danger);
                p.setPen(QPen(withAlpha(Qt::white, 150), 1.0));
                p.drawRoundedRect(cb, r, r);
                FaustIcons::render(&p, cb.adjusted(4.5, 4.5, -4.5, -4.5), FaustIcons::Icon::Check, QColor(Qt::white), 2.3);
                p.restore();
            }
        } else if (hov > 0.08) {
            p.save();
            p.setOpacity(std::clamp(hov * 1.2, 0.0, 1.0));
            const QRectF pr = quickPlayRect();
            QLinearGradient pg(pr.topLeft(), pr.bottomRight());
            pg.setColorAt(0.0, m_playHov ? m_tokens.accent.lighter(115) : m_tokens.accent);
            pg.setColorAt(1.0, m_playHov ? m_tokens.accent2.lighter(115) : m_tokens.accent2);
            p.setBrush(pg);
            p.setPen(QPen(withAlpha(Qt::white, m_playHov ? 180 : 90), 1.0));
            p.drawEllipse(pr);
            FaustIcons::render(&p, pr.adjusted(9.5, 9.0, -8.5, -9.0),
                               m_meta.running ? FaustIcons::Icon::Stop : FaustIcons::Icon::Play,
                               m_tokens.accentText, 1.8);
            p.restore();
        }

        // Title
        QFont tf = font();
        if (!m_tokens.fontFamily.isEmpty()) {
            tf.setFamily(m_tokens.fontFamily);
        }
        tf.setPixelSize(14);
        tf.setWeight(QFont::DemiBold);
        p.setFont(tf);
        p.setPen(m_tokens.textPrimary);
        const QRect titleRect(16, 78, width() - 32, 42);
        p.drawText(titleRect, Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
                   QFontMetrics(tf).elidedText(m_title, Qt::ElideRight, (width() - 32) * 2 - 12));

        // Chips row (Loader + MC version)
        int chipX = 16;
        const int chipY = 128;
        auto drawMiniChip = [&](const QString& label, const QColor& col) {
            if (label.isEmpty()) {
                return;
            }
            QFont cf = font();
            cf.setPixelSize(10);
            cf.setWeight(QFont::DemiBold);
            const int cw = 8 + QFontMetrics(cf).horizontalAdvance(label) + 8;
            if (chipX + cw > width() - 12) {
                return;
            }
            const QRectF cr(chipX, chipY, cw, 20.0);
            p.setBrush(withAlpha(col, m_tokens.isDark ? 48 : 30));
            p.setPen(QPen(withAlpha(col, 120), 1.0));
            p.drawRoundedRect(cr, 10.0, 10.0);
            p.setFont(cf);
            p.setPen(m_tokens.isDark ? m_tokens.textPrimary : col.darker(145));
            p.drawText(cr, Qt::AlignCenter, label);
            chipX += cw + 6;
        };

        const QColor chipLoaderColor = m_meta.loaderColor.isValid() ? m_meta.loaderColor : m_tokens.accent;
        drawMiniChip(m_meta.loader, chipLoaderColor);
        drawMiniChip(m_meta.mcVer, m_tokens.accent2);

        // Footer playtime / status line
        QFont ff = font();
        ff.setPixelSize(11);
        ff.setWeight(QFont::Normal);
        p.setFont(ff);
        QString footer = m_meta.running ? QObject::tr("In Game")
                                        : (m_meta.launching ? QObject::tr("Launching...")
                                                            : (m_meta.playtime.isEmpty() ? QObject::tr("Ready to play") : m_meta.playtime));
        p.setPen(m_meta.running ? m_tokens.positive : m_tokens.textMuted);
        const int rightReserve = (m_selectMode && m_meta.running) ? 72 : 0;
        p.drawText(QRect(16, 152, width() - 32 - rightReserve, 16), Qt::AlignLeft | Qt::AlignVCenter, footer);

        if (m_selectMode && m_meta.running) {
            QFont rf = font();
            rf.setPixelSize(10);
            rf.setWeight(QFont::DemiBold);
            const QString runLbl = QObject::tr("Running");
            const int rw = 8 + QFontMetrics(rf).horizontalAdvance(runLbl) + 8;
            const QRectF rr(width() - 16.0 - rw, 151.0, rw, 18.0);
            p.setBrush(withAlpha(m_tokens.warning, m_tokens.isDark ? 48 : 34));
            p.setPen(QPen(withAlpha(m_tokens.warning, 160), 1.0));
            p.drawRoundedRect(rr, 9.0, 9.0);
            p.setFont(rf);
            p.setPen(m_tokens.isDark ? m_tokens.warning.lighter(125) : m_tokens.warning.darker(150));
            p.drawText(rr, Qt::AlignCenter, runLbl);
        }
    }

   private:
    QPointer<HoverGlowCard> m_owner;
    QIcon m_icon;
    QString m_title;
    LibMeta m_meta;
    bool m_selected;
    bool m_selectMode = false;
    bool m_checked = false;
    qreal m_checkProgress = 0.0;
    DesignTokens m_tokens;
    std::function<void()> m_onQuickPlay;
    bool m_playHov = false;
    QVariantAnimation* m_checkAnim = nullptr;
};

}  // namespace

LibraryPage::LibraryPage(QWidget* parent) : QWidget(parent)
{
    m_tokens = DesignTokens::current();
    setAutoFillBackground(false);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(28, 18, 28, 16);
    root->setSpacing(12);

    // Header bar
    {
        auto* header = new QHBoxLayout;
        header->setSpacing(8);

        m_title = new QLabel(tr("Library"), this);
        header->addWidget(m_title);

        m_countPill = new QLabel(tr("0"), this);
        m_countPill->setFixedHeight(26);
        m_countPill->setAlignment(Qt::AlignCenter);
        header->addWidget(m_countPill);

        header->addStretch(1);

        m_searchFrame = new QWidget(this);
        m_searchFrame->setFixedHeight(36);
        m_searchFrame->setMinimumWidth(160);
        m_searchFrame->setMaximumWidth(280);
        auto* sLay = new QHBoxLayout(m_searchFrame);
        sLay->setContentsMargins(12, 0, 12, 0);
        sLay->setSpacing(8);

        auto* sIcon = new QLabel(m_searchFrame);
        sIcon->setObjectName(QStringLiteral("libSearchIcon"));
        sIcon->setFixedSize(16, 16);
        sLay->addWidget(sIcon);

        m_searchEdit = new QLineEdit(m_searchFrame);
        m_searchEdit->setPlaceholderText(tr("Filter library..."));
        m_searchEdit->setClearButtonEnabled(true);
        m_searchEdit->setFrame(false);
        connect(m_searchEdit, &QLineEdit::textChanged, this, [this](const QString& text) {
            m_searchQuery = text.trimmed();
            rebuildGrid();
            updateSelectionBar();
        });
        sLay->addWidget(m_searchEdit, 1);
        header->addWidget(m_searchFrame);

        m_sortCombo = new QComboBox(this);
        m_sortCombo->addItems({ tr("Name"), tr("Last Played"), tr("Playtime"), tr("Version") });
        m_sortCombo->setFixedHeight(36);
        m_sortCombo->setMinimumWidth(116);
        connect(m_sortCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int idx) {
            m_sortMode = idx;
            rebuildGrid();
        });
        header->addWidget(m_sortCombo);

        m_selectBtn = new LibActionBtn(
            tr("Select"), FaustIcons::Icon::Check, true, LibActionBtn::Style::Neutral,
            [this] { setSelectMode(!m_selectMode); }, 36, this);
        header->addWidget(m_selectBtn);

        m_deleteTopBtn = new LibActionBtn(
            tr("Delete..."), FaustIcons::Icon::Trash, true, LibActionBtn::Style::DangerSubtle,
            [this] { emit deleteInstancesRequested(allInstanceIds(), true); }, 36, this);
        header->addWidget(m_deleteTopBtn);

        m_newBtn = new LibNewBtn([this] { emit addInstanceClicked(); }, this);
        header->addWidget(m_newBtn);

        root->addLayout(header);
    }

    // Group filter chips row
    {
        m_groupScroll = new TransparentScrollArea(this);
        m_groupScroll->setWidgetResizable(true);
        m_groupScroll->setFixedHeight(38);
        m_groupScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        m_groupScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);

        m_groupContainer = new QWidget(m_groupScroll);
        m_groupContainer->setAutoFillBackground(false);
        m_groupLayout = new QHBoxLayout(m_groupContainer);
        m_groupLayout->setContentsMargins(0, 2, 0, 2);
        m_groupLayout->setSpacing(8);
        m_groupLayout->addStretch(1);
        m_groupScroll->setWidget(m_groupContainer);
        root->addWidget(m_groupScroll);
    }

    // Floating Selection Action Bar (shown only when m_selectMode == true)
    {
        m_selectionBar = new SelectionBarWidget(this);
        auto* barLay = new QHBoxLayout(m_selectionBar);
        barLay->setContentsMargins(16, 8, 12, 8);
        barLay->setSpacing(8);

        m_selCountLabel = new QLabel(tr("None selected"), m_selectionBar);
        barLay->addWidget(m_selCountLabel);

        barLay->addStretch(1);

        m_selAllBtn = new LibActionBtn(
            tr("Select All"), FaustIcons::Icon::Check, false, LibActionBtn::Style::Neutral,
            [this] { selectAllVisible(); }, 32, m_selectionBar);
        barLay->addWidget(m_selAllBtn);

        m_selClearBtn = new LibActionBtn(
            tr("Clear"), FaustIcons::Icon::Reset, false, LibActionBtn::Style::Neutral,
            [this] { clearSelection(); }, 32, m_selectionBar);
        barLay->addWidget(m_selClearBtn);

        m_selDeleteBtn = new LibActionBtn(
            tr("Delete Selected (0)"), FaustIcons::Icon::Trash, true, LibActionBtn::Style::DangerSolid,
            [this] {
                QStringList orderedIds;
                for (const auto& ptr : m_instances) {
                    if (ptr && m_selectedIds.contains(ptr->id())) {
                        orderedIds.append(ptr->id());
                    }
                }
                if (!orderedIds.isEmpty()) {
                    emit deleteInstancesRequested(orderedIds, false);
                }
            }, 32, m_selectionBar);
        barLay->addWidget(m_selDeleteBtn);

        m_selDeleteAllBtn = new LibActionBtn(
            tr("Delete All..."), FaustIcons::Icon::Trash, false, LibActionBtn::Style::DangerOutline,
            [this] { emit deleteInstancesRequested(allInstanceIds(), true); }, 32, m_selectionBar);
        barLay->addWidget(m_selDeleteAllBtn);

        m_selDoneBtn = new LibActionBtn(
            tr("Done"), FaustIcons::Icon::Check, false, LibActionBtn::Style::Neutral,
            [this] { setSelectMode(false); }, 32, m_selectionBar);
        barLay->addWidget(m_selDoneBtn);

        m_selectionBar->setVisible(false);
        root->addWidget(m_selectionBar);
    }

    // Card grid scroll area
    {
        m_gridScroll = new TransparentScrollArea(this);
        m_gridScroll->setWidgetResizable(true);
        m_gridScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

        m_gridContainer = new QWidget(m_gridScroll);
        m_gridContainer->setAutoFillBackground(false);
        m_gridLayout = new QGridLayout(m_gridContainer);
        m_gridLayout->setContentsMargins(0, 4, 8, 20);
        m_gridLayout->setHorizontalSpacing(kGridGap);
        m_gridLayout->setVerticalSpacing(kGridGap);
        m_gridLayout->setAlignment(Qt::AlignTop | Qt::AlignLeft);

        m_gridScroll->setWidget(m_gridContainer);
        root->addWidget(m_gridScroll, 1);
    }

    applyDesignTokens(m_tokens);
}

void LibraryPage::paintEvent(QPaintEvent* /*event*/) {}

void LibraryPage::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    const int cols = calculateColumns();
    if (cols != m_lastColumns) {
        rebuildGrid();
    }
}

void LibraryPage::focusSearch()
{
    if (m_searchEdit) {
        m_searchEdit->setFocus();
        m_searchEdit->selectAll();
    }
}

void LibraryPage::setSearchQuery(const QString& query)
{
    m_searchQuery = query.trimmed();
    if (m_searchEdit && m_searchEdit->text() != m_searchQuery) {
        m_searchEdit->setText(m_searchQuery);
    } else {
        rebuildGrid();
        updateSelectionBar();
    }
}

void LibraryPage::setSelectMode(bool enabled)
{
    if (m_selectMode == enabled) {
        updateSelectionBar();
        return;
    }
    m_selectMode = enabled;
    if (!m_selectMode) {
        m_selectedIds.clear();
    }
    if (m_selectionBar) {
        m_selectionBar->setVisible(m_selectMode);
    }
    if (auto* btn = dynamic_cast<LibActionBtn*>(m_selectBtn)) {
        btn->setStyleVariant(m_selectMode ? LibActionBtn::Style::ActiveAccent : LibActionBtn::Style::Neutral);
        btn->setText(m_selectMode ? tr("Selecting") : tr("Select"));
    }
    updateSelectionBar();
    updateCardsSelectionState();
}

void LibraryPage::selectAllVisible()
{
    if (!m_selectMode) {
        setSelectMode(true);
    }
    const auto visible = filteredInstances();
    for (MinecraftInstance* inst : visible) {
        if (inst) {
            m_selectedIds.insert(inst->id());
        }
    }
    updateSelectionBar();
    updateCardsSelectionState();
}

void LibraryPage::clearSelection()
{
    if (m_selectedIds.isEmpty()) {
        return;
    }
    m_selectedIds.clear();
    updateSelectionBar();
    updateCardsSelectionState();
}

void LibraryPage::selectFirstVisible(int count)
{
    if (!m_selectMode) {
        setSelectMode(true);
    }
    m_selectedIds.clear();
    const auto visible = filteredInstances();
    const int limit = std::min(std::max(0, count), static_cast<int>(visible.size()));
    for (int i = 0; i < limit; ++i) {
        if (visible[i]) {
            m_selectedIds.insert(visible[i]->id());
        }
    }
    updateSelectionBar();
    updateCardsSelectionState();
}

void LibraryPage::applyDesignTokens(const DesignTokens& tokens)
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

    m_searchFrame->setStyleSheet(
        QStringLiteral(
            "QWidget { background-color: %1; border: 1px solid %2; border-radius: 18px; }"
            "QLineEdit { background: transparent; border: none; color: %3; font-size: 12px; }"
            "QLabel#libSearchIcon { background: transparent; border: none; }")
            .arg(tokens.surfaceGlass.name(QColor::HexArgb), tokens.borderSubtle.name(QColor::HexArgb), tokens.textPrimary.name()));
    if (auto* sIcon = m_searchFrame->findChild<QLabel*>(QStringLiteral("libSearchIcon"))) {
        sIcon->setPixmap(FaustIcons::makeIcon(FaustIcons::Icon::Search, tokens.textSecondary, 16).pixmap(16, 16));
    }

    if (auto* nb = dynamic_cast<LibNewBtn*>(m_newBtn)) {
        nb->applyTokens(tokens);
    }
    if (auto* sb = dynamic_cast<LibActionBtn*>(m_selectBtn)) {
        sb->applyTokens(tokens);
    }
    if (auto* db = dynamic_cast<LibActionBtn*>(m_deleteTopBtn)) {
        db->applyTokens(tokens);
    }
    if (auto* bar = dynamic_cast<SelectionBarWidget*>(m_selectionBar)) {
        bar->applyTokens(tokens);
    }
    for (QWidget* btnPtr : { m_selAllBtn, m_selClearBtn, m_selDeleteBtn, m_selDeleteAllBtn, m_selDoneBtn }) {
        if (auto* ab = dynamic_cast<LibActionBtn*>(btnPtr)) {
            ab->applyTokens(tokens);
        }
    }

    updateSelectionBar();
    rebuildGroupPills();
    rebuildGrid();
}

void LibraryPage::setInstances(const QList<MinecraftInstance*>& instances, MinecraftInstance* selected)
{
    m_instances.clear();
    m_instances.reserve(instances.size());
    QSet<QString> validIds;
    for (auto* inst : instances) {
        if (inst) {
            m_instances.append(inst);
            validIds.insert(inst->id());
        }
    }

    // Automatically prune IDs that no longer exist
    for (auto it = m_selectedIds.begin(); it != m_selectedIds.end();) {
        if (!validIds.contains(*it)) {
            it = m_selectedIds.erase(it);
        } else {
            ++it;
        }
    }

    m_selected = selected;
    m_countPill->setText(QString::number(m_instances.size()));
    updateSelectionBar();
    rebuildGroupPills();
    rebuildGrid();
}

QStringList LibraryPage::allInstanceIds() const
{
    QStringList ids;
    ids.reserve(m_instances.size());
    for (const auto& ptr : m_instances) {
        if (ptr) {
            ids.append(ptr->id());
        }
    }
    return ids;
}

QList<MinecraftInstance*> LibraryPage::filteredInstances() const
{
    QList<MinecraftInstance*> filtered;
    for (const auto& ptr : m_instances) {
        MinecraftInstance* inst = ptr.data();
        if (!inst) {
            continue;
        }
        if (!m_filterAll) {
            const QString grp = APPLICATION->instances()->getInstanceGroup(inst->id());
            if (grp != m_activeGroup) {
                continue;
            }
        }
        if (!m_searchQuery.isEmpty() && !inst->name().contains(m_searchQuery, Qt::CaseInsensitive)) {
            continue;
        }
        filtered.append(inst);
    }

    QCollator collator;
    collator.setNumericMode(true);
    collator.setCaseSensitivity(Qt::CaseInsensitive);

    std::sort(filtered.begin(), filtered.end(), [&](MinecraftInstance* a, MinecraftInstance* b) {
        if (m_sortMode == 1) {
            if (a->lastLaunch() != b->lastLaunch()) {
                return a->lastLaunch() > b->lastLaunch();
            }
        } else if (m_sortMode == 2) {
            if (a->totalTimePlayed() != b->totalTimePlayed()) {
                return a->totalTimePlayed() > b->totalTimePlayed();
            }
        } else if (m_sortMode == 3) {
            const QString va = a->getPackProfile() ? a->getPackProfile()->getComponentVersion(QStringLiteral("net.minecraft")) : QString();
            const QString vb = b->getPackProfile() ? b->getPackProfile()->getComponentVersion(QStringLiteral("net.minecraft")) : QString();
            const int cmp = collator.compare(vb, va);
            if (cmp != 0) {
                return cmp < 0;
            }
        }
        return collator.compare(a->name(), b->name()) < 0;
    });

    return filtered;
}

void LibraryPage::updateSelectionBar()
{
    const int totalCount = static_cast<int>(m_instances.size());
    const int selCount = static_cast<int>(m_selectedIds.size());
    const int visibleCount = static_cast<int>(filteredInstances().size());

    if (auto* topDel = dynamic_cast<LibActionBtn*>(m_deleteTopBtn)) {
        topDel->setEnabledState(totalCount > 0);
    }

    if (auto* bar = dynamic_cast<SelectionBarWidget*>(m_selectionBar)) {
        bar->setHasSelection(selCount > 0);
    }

    if (m_selCountLabel) {
        QFont cf = font();
        if (!m_tokens.fontFamily.isEmpty()) {
            cf.setFamily(m_tokens.fontFamily);
        }
        cf.setPixelSize(13);
        cf.setWeight(QFont::DemiBold);
        m_selCountLabel->setFont(cf);

        if (selCount == 0) {
            m_selCountLabel->setText(tr("None selected"));
            m_selCountLabel->setStyleSheet(QStringLiteral("color: %1; background: transparent; border: none;")
                                               .arg(m_tokens.textSecondary.name()));
        } else {
            m_selCountLabel->setText(tr("%1 of %2 selected").arg(selCount).arg(totalCount));
            const QColor col = m_tokens.isDark ? QColor(QStringLiteral("#FFE4E8")) : m_tokens.danger.darker(135);
            m_selCountLabel->setStyleSheet(QStringLiteral("color: %1; background: transparent; border: none;")
                                               .arg(col.name()));
        }
    }

    if (auto* allBtn = dynamic_cast<LibActionBtn*>(m_selAllBtn)) {
        allBtn->setEnabledState(visibleCount > 0);
    }
    if (auto* clrBtn = dynamic_cast<LibActionBtn*>(m_selClearBtn)) {
        clrBtn->setEnabledState(selCount > 0);
    }
    if (auto* delBtn = dynamic_cast<LibActionBtn*>(m_selDeleteBtn)) {
        delBtn->setText(tr("Delete Selected (%1)").arg(selCount));
        delBtn->setEnabledState(selCount > 0);
    }
    if (auto* delAllBtn = dynamic_cast<LibActionBtn*>(m_selDeleteAllBtn)) {
        delAllBtn->setEnabledState(totalCount > 0);
    }
}

void LibraryPage::updateCardsSelectionState()
{
    const QString selectedId = m_selected ? m_selected->id() : QString();
    for (const auto& entry : m_cardEntries) {
        if (!entry.card || !entry.overlay) {
            continue;
        }
        const bool isChecked = m_selectMode && m_selectedIds.contains(entry.id);
        const bool isSelected = !m_selectMode && (entry.id == selectedId);

        entry.card->setSelected(isSelected || isChecked);
        if (isChecked) {
            entry.card->setAccentOverride(m_tokens.danger, m_tokens.danger.darker(115));
        } else if (entry.loaderColor.isValid()) {
            entry.card->setAccentOverride(entry.loaderColor, m_tokens.accent2);
        } else {
            entry.card->clearAccentOverride();
        }

        if (auto* overlay = static_cast<LibCardOverlay*>(entry.overlay.data())) {
            overlay->setSelectionState(m_selectMode, isChecked, isSelected, true);
        }
    }
}

void LibraryPage::toggleSelectedId(const QString& id)
{
    if (m_selectedIds.contains(id)) {
        m_selectedIds.remove(id);
    } else {
        m_selectedIds.insert(id);
    }
    updateSelectionBar();
    updateCardsSelectionState();
}

void LibraryPage::rebuildGroupPills()
{
    while (QLayoutItem* item = m_groupLayout->takeAt(0)) {
        if (QWidget* w = item->widget()) {
            w->deleteLater();
        }
        delete item;
    }

    m_groupLayout->addWidget(new FilterChip(tr("All"), m_filterAll, [this] {
        m_filterAll = true;
        m_activeGroup.clear();
        rebuildGroupPills();
        rebuildGrid();
        updateSelectionBar();
    }, m_groupContainer));

    const QStringList groups = APPLICATION->instances()->getGroups();
    for (const QString& g : groups) {
        const QString label = g.isEmpty() ? tr("Ungrouped") : g;
        const bool isActive = (!m_filterAll && m_activeGroup == g);
        m_groupLayout->addWidget(new FilterChip(label, isActive, [this, g] {
            m_filterAll = false;
            m_activeGroup = g;
            rebuildGroupPills();
            rebuildGrid();
            updateSelectionBar();
        }, m_groupContainer));
    }

    // Check if there are ungrouped instances when named groups exist
    if (!groups.isEmpty() && !groups.contains(QString())) {
        bool hasUngrouped = false;
        for (const auto& instPtr : m_instances) {
            if (instPtr && APPLICATION->instances()->getInstanceGroup(instPtr->id()).isEmpty()) {
                hasUngrouped = true;
                break;
            }
        }
        if (hasUngrouped) {
            const bool isActive = (!m_filterAll && m_activeGroup.isEmpty());
            m_groupLayout->addWidget(new FilterChip(tr("Ungrouped"), isActive, [this] {
                m_filterAll = false;
                m_activeGroup.clear();
                rebuildGroupPills();
                rebuildGrid();
                updateSelectionBar();
            }, m_groupContainer));
        }
    }

    m_groupLayout->addStretch(1);
}

int LibraryPage::calculateColumns() const
{
    const int avail = qMax(kCardWidth, width() - 68);
    return qMax(1, (avail + kGridGap) / (kCardWidth + kGridGap));
}

void LibraryPage::rebuildGrid()
{
    m_cardEntries.clear();
    while (QLayoutItem* item = m_gridLayout->takeAt(0)) {
        if (QWidget* w = item->widget()) {
            w->deleteLater();
        }
        delete item;
    }

    const QList<MinecraftInstance*> filtered = filteredInstances();

    const int cols = calculateColumns();
    m_lastColumns = cols;

    if (filtered.isEmpty()) {
        auto* emptyLbl = new QLabel(m_instances.isEmpty() ? tr("No instances yet. Click \"New Instance\" to get started.")
                                                          : tr("No instances match your current filter."),
                                    m_gridContainer);
        emptyLbl->setStyleSheet(QStringLiteral("color: %1; font-size: 14px; padding: 36px 8px; background: transparent;")
                                    .arg(m_tokens.textSecondary.name()));
        m_gridLayout->addWidget(emptyLbl, 0, 0, 1, cols);
        return;
    }

    m_cardEntries.reserve(filtered.size());
    for (int i = 0; i < filtered.size(); ++i) {
        MinecraftInstance* inst = filtered[i];
        const LibMeta meta = readLibMeta(inst, m_tokens);
        const QString id = inst->id();
        const bool isChecked = m_selectMode && m_selectedIds.contains(id);
        const bool selected = !m_selectMode && (m_selected == inst);

        auto* card = new HoverGlowCard(m_gridContainer);
        card->setFixedSize(kCardWidth, kCardHeight);
        card->setSelected(selected || isChecked);
        if (isChecked) {
            card->setAccentOverride(m_tokens.danger, m_tokens.danger.darker(115));
        } else if (meta.loaderColor.isValid()) {
            card->setAccentOverride(meta.loaderColor, m_tokens.accent2);
        }
        card->applyDesignTokens(m_tokens);

        auto* lay = new QVBoxLayout(card);
        lay->setContentsMargins(0, 0, 0, 0);

        auto* overlay = new LibCardOverlay(card, APPLICATION->icons()->getIcon(inst->iconKey()), inst->name(), meta, selected,
                                           m_selectMode, isChecked, m_tokens,
                                           [this, id] { emit instanceQuickPlay(id); });
        lay->addWidget(overlay);

        connect(card, &HoverGlowCard::clicked, this, [this, id] {
            if (m_selectMode) {
                toggleSelectedId(id);
            } else {
                emit instanceSelected(id);
            }
        });
        connect(card, &HoverGlowCard::doubleClicked, this, [this, id] {
            if (!m_selectMode) {
                emit instanceActivated(id);
            }
        });
        connect(card, &HoverGlowCard::contextMenuRequested, this, [this, id](const QPoint& globalPos) {
            if (!m_selectMode) {
                emit instanceContextMenuRequested(id, globalPos);
            }
        });

        m_cardEntries.append(CardEntry{ id, card, overlay, meta.loaderColor });
        m_gridLayout->addWidget(card, i / cols, i % cols);
    }
}
