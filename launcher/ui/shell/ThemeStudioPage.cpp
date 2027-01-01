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

#include "ThemeStudioPage.h"

#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDialog>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontComboBox>
#include <QFontMetrics>
#include <QGridLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QLinearGradient>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QPushButton>
#include <QRadialGradient>
#include <QScreen>
#include <QScrollArea>
#include <QSlider>
#include <QTimer>
#include <QSpinBox>
#include <QVBoxLayout>
#include <algorithm>
#include <array>
#include <functional>

#include "Application.h"
#include "settings/SettingsObject.h"
#include "ui/motion/FaustAudio.h"
#include "ui/motion/HoverGlowCard.h"
#include "ui/motion/ToastNotification.h"
#include "ui/shell/DwmTitleBar.h"
#include "ui/shell/TransparentScrollArea.h"
#include "ui/themes/BuiltinThemes.h"
#include "ui/themes/FaustIcons.h"
#include "ui/themes/ThemeManager.h"

namespace {

constexpr int kSwatchW = 224;
constexpr int kSwatchH = 128;
constexpr int kCustomSwatchH = 158;

constexpr std::array<const char*, 8> kVibrantSwatches = {
    "#10B981", "#00E5FF", "#3B82F6", "#A855F7",
    "#EC4899", "#FF2EA6", "#FF6B2B", "#F59E0B"
};

QColor withAlpha(const QColor& c, int alpha)
{
    QColor out = c;
    out.setAlpha(std::clamp(alpha, 0, 255));
    return out;
}

QColor opaqueColor(const QColor& c, const QColor& fallback)
{
    QColor out = c.isValid() ? c : fallback;
    out.setAlpha(255);
    return out;
}

QColor blendRgb(const QColor& base, const QColor& overlay, double alpha)
{
    const double t = std::clamp(alpha, 0.0, 1.0);
    const double inv = 1.0 - t;
    return QColor::fromRgbF(
        static_cast<float>(base.redF() * inv + overlay.redF() * t),
        static_cast<float>(base.greenF() * inv + overlay.greenF() * t),
        static_cast<float>(base.blueF() * inv + overlay.blueF() * t),
        1.0f);
}

QColor compositeOverRgb(const QColor& base, const QColor& overlay)
{
    return blendRgb(base, overlay, overlay.alphaF());
}

void deriveCompanionTokens(DesignTokens& t)
{
    t.bgDeep = opaqueColor(t.bgDeep, t.isDark ? QColor(QStringLiteral("#0B1018")) : QColor(QStringLiteral("#F4F6FA")));
    t.bgMid = opaqueColor(t.bgMid, blendRgb(t.bgDeep, t.accent, t.isDark ? 0.14 : 0.08));
    t.surfaceSolid = opaqueColor(t.surfaceSolid, t.isDark ? QColor(QStringLiteral("#141B26")) : QColor(QStringLiteral("#FFFFFF")));
    t.accent = opaqueColor(t.accent, QColor(QStringLiteral("#10B981")));
    t.accent2 = opaqueColor(t.accent2, QColor(QStringLiteral("#00E5FF")));
    t.bgGlow1 = opaqueColor(t.bgGlow1, t.accent);
    t.bgGlow2 = opaqueColor(t.bgGlow2, t.accent2);
    t.textPrimary = opaqueColor(t.textPrimary, t.isDark ? QColor(QStringLiteral("#F2F5F9")) : QColor(QStringLiteral("#121721")));

    t.canvasBg = t.bgDeep;
    t.cardBg = t.surfaceSolid;
    t.sidebarBg = blendRgb(t.bgDeep, t.surfaceSolid, 0.55);
    t.raisedBg = blendRgb(t.surfaceSolid, t.textPrimary, t.isDark ? 0.09 : 0.05);
    t.hoverBg = blendRgb(t.surfaceSolid, t.textPrimary, t.isDark ? 0.14 : 0.08);
    t.selectedBg = blendRgb(t.surfaceSolid, t.accent, t.isDark ? 0.22 : 0.14);

    t.surfaceGlass = withAlpha(t.surfaceSolid, t.isDark ? 196 : 224);
    t.surfaceHover = withAlpha(t.hoverBg, t.isDark ? 216 : 238);
    t.borderGlow = withAlpha(t.accent, t.isDark ? 158 : 140);
    t.borderSubtle = withAlpha(t.isDark ? t.textPrimary : blendRgb(t.surfaceSolid, t.textPrimary, 0.35), t.isDark ? 46 : 68);
    t.hairline = compositeOverRgb(t.surfaceSolid, t.borderSubtle);
    t.hairlineStrong = compositeOverRgb(t.surfaceSolid, t.borderGlow);

    t.textSecondary = blendRgb(t.surfaceSolid, t.textPrimary, t.isDark ? 0.72 : 0.68);
    t.textMuted = blendRgb(t.surfaceSolid, t.textPrimary, t.isDark ? 0.48 : 0.46);

    t.accentText = DesignTokens::bestForegroundFor(t.accent, QColor(QStringLiteral("#060A14")), QColor(QStringLiteral("#FFFFFF")));
    t.accentSoft = blendRgb(t.surfaceSolid, t.accent, t.isDark ? 0.18 : 0.12);
    t.info = t.accent2;

    if (!t.positive.isValid()) {
        t.positive = QColor(QStringLiteral("#22C55E"));
    }
    if (!t.warning.isValid()) {
        t.warning = QColor(QStringLiteral("#F59E0B"));
    }
    if (!t.danger.isValid()) {
        t.danger = QColor(QStringLiteral("#EF4444"));
    }
    t.effectMode = t.defaultEffect;
}

void drawPlayPillPreview(QPainter& p, const QRectF& pillRect, const DesignTokens& preview, int fontPx)
{
    const qreal pillRadius = pillRect.height() * 0.5;
    QColor labelColor = preview.accentText;

    switch (preview.playButtonStyle) {
        case PlayButtonStyle::Solid:
            p.setBrush(preview.accent);
            p.setPen(QPen(withAlpha(Qt::white, 65), 1.0));
            break;
        case PlayButtonStyle::OutlineGlow:
            p.setBrush(withAlpha(preview.surfaceSolid, preview.isDark ? 155 : 210));
            p.setPen(QPen(preview.accent, 1.5));
            labelColor = preview.isDark ? preview.textPrimary : DesignTokens::bestForegroundFor(preview.surfaceSolid);
            break;
        case PlayButtonStyle::Gradient:
        default: {
            QLinearGradient pg(pillRect.topLeft(), pillRect.bottomRight());
            pg.setColorAt(0.0, preview.accent);
            pg.setColorAt(1.0, preview.accent2);
            p.setBrush(pg);
            p.setPen(QPen(withAlpha(Qt::white, 70), 0.9));
            break;
        }
    }

    p.drawRoundedRect(pillRect, pillRadius, pillRadius);
    p.setPen(labelColor);
    QFont pf = p.font();
    pf.setPixelSize(fontPx);
    pf.setWeight(QFont::Bold);
    p.setFont(pf);
    p.drawText(pillRect, Qt::AlignCenter, QStringLiteral("PLAY"));
}

void drawWallpaperCover(QPainter& p, const QRectF& stage, const QPixmap& wallpaper, const DesignTokens& preview)
{
    if (wallpaper.isNull()) {
        return;
    }

    const QSizeF imgSize(wallpaper.size());
    if (imgSize.isEmpty()) {
        return;
    }

    const qreal stageAspect = stage.width() / qMax(1.0, stage.height());
    const qreal imgAspect = imgSize.width() / qMax(1.0, imgSize.height());

    QRectF srcRect(QPointF(0.0, 0.0), imgSize);
    if (imgAspect > stageAspect) {
        const qreal targetW = imgSize.height() * stageAspect;
        srcRect.setLeft((imgSize.width() - targetW) * 0.5);
        srcRect.setWidth(targetW);
    } else {
        const qreal targetH = imgSize.width() / qMax(0.001, stageAspect);
        srcRect.setTop((imgSize.height() - targetH) * 0.5);
        srcRect.setHeight(targetH);
    }

    p.drawPixmap(stage, wallpaper, srcRect);

    const int dimAlpha = std::clamp(qRound((preview.backgroundDim / 100.0) * 255.0), 0, 235);
    if (dimAlpha > 0) {
        const QColor dimCol = preview.isDark ? QColor(4, 7, 14, dimAlpha) : QColor(246, 248, 252, dimAlpha);
        p.fillRect(stage, dimCol);
    }
}

void drawEffectMotif(QPainter& p, const QRectF& stage, const DesignTokens& preview)
{
    if (preview.defaultEffect == AmbientEffect::None || preview.effectIntensity <= 0) {
        return;
    }

    const double strength = std::clamp(preview.effectIntensity / 100.0, 0.0, 1.0);
    const int baseAlpha = static_cast<int>(strength * 140.0);

    p.save();
    switch (preview.defaultEffect) {
        case AmbientEffect::Starfield:
        case AmbientEffect::Frost:
        case AmbientEffect::NewYear: {
            constexpr std::array<std::pair<qreal, qreal>, 9> pts = {{
                { 0.16, 0.22 }, { 0.34, 0.14 }, { 0.56, 0.26 },
                { 0.78, 0.16 }, { 0.90, 0.34 }, { 0.28, 0.74 },
                { 0.48, 0.84 }, { 0.72, 0.78 }, { 0.86, 0.68 }
            }};
            p.setPen(Qt::NoPen);
            for (size_t i = 0; i < pts.size(); ++i) {
                const QColor dotCol = (preview.defaultEffect == AmbientEffect::NewYear && i % 2 == 1)
                                          ? preview.accent2
                                          : (preview.defaultEffect == AmbientEffect::Frost ? QColor(225, 244, 255) : Qt::white);
                p.setBrush(withAlpha(dotCol, std::clamp(baseAlpha + (static_cast<int>(i % 3) * 28), 24, 220)));
                const qreal sz = (i % 3 == 0) ? 3.2 : 2.1;
                p.drawEllipse(QPointF(stage.left() + stage.width() * pts[i].first, stage.top() + stage.height() * pts[i].second), sz, sz);
            }
            break;
        }
        case AmbientEffect::Embers: {
            constexpr std::array<std::pair<qreal, qreal>, 7> pts = {{
                { 0.20, 0.80 }, { 0.36, 0.62 }, { 0.52, 0.86 },
                { 0.66, 0.70 }, { 0.82, 0.56 }, { 0.88, 0.84 },
                { 0.44, 0.32 }
            }};
            p.setPen(Qt::NoPen);
            for (size_t i = 0; i < pts.size(); ++i) {
                p.setBrush(withAlpha(i % 2 == 0 ? preview.accent : preview.accent2, std::clamp(baseAlpha + 40, 35, 225)));
                const qreal sz = (i % 2 == 0) ? 3.0 : 2.0;
                p.drawEllipse(QPointF(stage.left() + stage.width() * pts[i].first, stage.top() + stage.height() * pts[i].second), sz, sz);
            }
            break;
        }
        case AmbientEffect::CyberGrid: {
            p.setPen(QPen(withAlpha(preview.accent, std::clamp(static_cast<int>(strength * 75.0), 10, 90)), 1.0));
            const qreal horizon = stage.top() + stage.height() * 0.62;
            for (int r = 0; r < 3; ++r) {
                const qreal y = horizon + r * (stage.height() * 0.14);
                p.drawLine(QPointF(stage.left(), y), QPointF(stage.right(), y));
            }
            for (int c = -2; c <= 2; ++c) {
                const qreal topX = stage.center().x() + c * 42.0;
                const qreal botX = stage.center().x() + c * 105.0;
                p.drawLine(QPointF(topX, horizon), QPointF(botX, stage.bottom()));
            }
            break;
        }
        case AmbientEffect::Voxels: {
            p.setBrush(withAlpha(preview.accent, std::clamp(static_cast<int>(strength * 42.0), 8, 65)));
            p.setPen(QPen(withAlpha(preview.accent2, std::clamp(static_cast<int>(strength * 85.0), 15, 115)), 1.0));
            p.drawRoundedRect(QRectF(stage.right() - 62.0, stage.top() + 18.0, 18.0, 18.0), 3.0, 3.0);
            p.drawRoundedRect(QRectF(stage.right() - 36.0, stage.top() + 34.0, 12.0, 12.0), 2.5, 2.5);
            p.drawRoundedRect(QRectF(stage.left() + 80.0, stage.bottom() - 28.0, 14.0, 14.0), 2.5, 2.5);
            break;
        }
        case AmbientEffect::Aurora: {
            QLinearGradient ribbon(QPointF(stage.left(), stage.top() + stage.height() * 0.12),
                                   QPointF(stage.right(), stage.top() + stage.height() * 0.56));
            ribbon.setColorAt(0.0, Qt::transparent);
            ribbon.setColorAt(0.35, withAlpha(preview.bgGlow1, std::clamp(static_cast<int>(strength * 90.0), 12, 110)));
            ribbon.setColorAt(0.70, withAlpha(preview.bgGlow2, std::clamp(static_cast<int>(strength * 80.0), 12, 100)));
            ribbon.setColorAt(1.0, Qt::transparent);
            p.setPen(Qt::NoPen);
            p.setBrush(ribbon);
            QPainterPath wave;
            wave.moveTo(stage.left(), stage.top() + stage.height() * 0.30);
            wave.cubicTo(stage.left() + stage.width() * 0.30, stage.top() + stage.height() * 0.04,
                         stage.left() + stage.width() * 0.65, stage.top() + stage.height() * 0.44,
                         stage.right(), stage.top() + stage.height() * 0.18);
            wave.lineTo(stage.right(), stage.top() + stage.height() * 0.38);
            wave.cubicTo(stage.left() + stage.width() * 0.65, stage.top() + stage.height() * 0.62,
                         stage.left() + stage.width() * 0.30, stage.top() + stage.height() * 0.22,
                         stage.left(), stage.top() + stage.height() * 0.46);
            wave.closeSubpath();
            p.drawPath(wave);
            break;
        }
        case AmbientEffect::None:
            break;
    }
    p.restore();
}

class StudioPill : public QWidget {
   public:
    StudioPill(const QString& text,
               bool active,
               std::function<void()> onClick,
               QWidget* parent = nullptr,
               FaustIcons::Icon icon = FaustIcons::Icon::Check,
               bool showIcon = false)
        : QWidget(parent), m_text(text), m_active(active), m_onClick(std::move(onClick)), m_icon(icon), m_showIcon(showIcon)
    {
        m_tokens = DesignTokens::current();
        setCursor(Qt::PointingHandCursor);
        setFixedHeight(32);
        QFont f = font();
        f.setPixelSize(12);
        f.setWeight(active ? QFont::DemiBold : QFont::Medium);
        const int icoW = showIcon ? 20 : 0;
        setFixedWidth(14 + icoW + QFontMetrics(f).horizontalAdvance(text) + 14);
    }

    void setTokens(const DesignTokens& tokens)
    {
        m_tokens = tokens;
        update();
    }

    void setState(const QString& text, bool active)
    {
        m_text = text;
        m_active = active;
        QFont f = font();
        f.setPixelSize(12);
        f.setWeight(active ? QFont::DemiBold : QFont::Medium);
        const int icoW = m_showIcon ? 20 : 0;
        setFixedWidth(14 + icoW + QFontMetrics(f).horizontalAdvance(text) + 14);
        update();
    }

   protected:
    void enterEvent(QEnterEvent* /*event*/) override { m_hov = true; update(); }
    void leaveEvent(QEvent* /*event*/) override { m_hov = false; update(); }
    void mousePressEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton) {
            event->accept();
            return;
        }
        QWidget::mousePressEvent(event);
    }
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
            p.setPen(QPen(withAlpha(Qt::white, m_hov ? 160 : 90), 1.0));
            p.drawRoundedRect(r, 10.0, 10.0);
            if (m_hov) {
                p.setBrush(withAlpha(Qt::white, 28));
                p.setPen(Qt::NoPen);
                p.drawRoundedRect(r, 10.0, 10.0);
            }
        } else {
            p.setBrush(m_hov ? m_tokens.surfaceHover : withAlpha(m_tokens.raisedBg, 155));
            p.setPen(QPen(m_hov ? m_tokens.borderGlow : m_tokens.borderSubtle, 1.0));
            p.drawRoundedRect(r, 10.0, 10.0);
        }

        const QColor fg = m_active ? m_tokens.accentText : (m_hov ? m_tokens.textPrimary : m_tokens.textSecondary);
        int tx = 13;
        if (m_showIcon) {
            FaustIcons::render(&p, QRectF(12.0, (height() - 14.0) * 0.5, 14.0, 14.0), m_icon, fg, 1.85);
            tx = 32;
        }
        QFont f = font();
        f.setPixelSize(12);
        f.setWeight(m_active ? QFont::DemiBold : QFont::Medium);
        p.setFont(f);
        p.setPen(fg);
        p.drawText(QRect(tx, 0, width() - tx - 10, height()), Qt::AlignLeft | Qt::AlignVCenter, m_text);
    }

   private:
    QString m_text;
    bool m_active;
    std::function<void()> m_onClick;
    FaustIcons::Icon m_icon;
    bool m_showIcon;
    DesignTokens m_tokens;
    bool m_hov = false;
};

class IconActionBtn : public QWidget {
   public:
    IconActionBtn(FaustIcons::Icon icon,
                  const QString& tooltip,
                  bool destructive,
                  std::function<void()> onClick,
                  QWidget* parent = nullptr)
        : QWidget(parent), m_icon(icon), m_destructive(destructive), m_onClick(std::move(onClick))
    {
        m_tokens = DesignTokens::current();
        setFixedSize(26, 22);
        setCursor(Qt::PointingHandCursor);
        setToolTip(tooltip);
    }

    void setTokens(const DesignTokens& tokens)
    {
        m_tokens = tokens;
        update();
    }

   protected:
    void enterEvent(QEnterEvent* /*event*/) override { m_hov = true; update(); }
    void leaveEvent(QEvent* /*event*/) override { m_hov = false; update(); }
    void mousePressEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton) {
            event->accept();
            return;
        }
        QWidget::mousePressEvent(event);
    }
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
        const QColor tone = m_destructive ? m_tokens.danger : m_tokens.accent;
        const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        p.setBrush(m_hov ? withAlpha(tone, 42) : withAlpha(m_tokens.raisedBg, 155));
        p.setPen(QPen(m_hov ? withAlpha(tone, 175) : m_tokens.borderSubtle, 1.0));
        p.drawRoundedRect(r, 6.0, 6.0);

        const QColor fg = m_hov ? tone : m_tokens.textSecondary;
        FaustIcons::render(&p, QRectF((width() - 12.0) * 0.5, (height() - 12.0) * 0.5, 12.0, 12.0), m_icon, fg, 1.8);
    }

   private:
    FaustIcons::Icon m_icon;
    bool m_destructive;
    std::function<void()> m_onClick;
    DesignTokens m_tokens;
    bool m_hov = false;
};

class ColorDotBtn : public QWidget {
   public:
    ColorDotBtn(const QColor& color, bool active, std::function<void()> onClick, QWidget* parent = nullptr)
        : QWidget(parent), m_color(color), m_active(active), m_onClick(std::move(onClick))
    {
        setFixedSize(30, 30);
        setCursor(Qt::PointingHandCursor);
        setToolTip(color.name());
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
        if (m_active || m_hov) {
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(m_active ? m_color : withAlpha(m_color, 150), 2.0));
            p.drawEllipse(QRectF(2.0, 2.0, 26.0, 26.0));
        }
        p.setBrush(m_color);
        p.setPen(QPen(withAlpha(Qt::white, 70), 1.0));
        p.drawEllipse(QRectF(5.5, 5.5, 19.0, 19.0));
        if (m_active) {
            FaustIcons::render(&p, QRectF(9.5, 9.5, 11.0, 11.0), FaustIcons::Icon::Check,
                               DesignTokens::bestForegroundFor(m_color), 2.2);
        }
    }

   private:
    QColor m_color;
    bool m_active;
    std::function<void()> m_onClick;
    bool m_hov = false;
};

class ThemeSwatchCanvas : public QWidget {
   public:
    ThemeSwatchCanvas(const DesignTokens& preview, bool active, bool showWallpaperBadge = false, QWidget* parent = nullptr)
        : QWidget(parent), m_preview(preview), m_active(active), m_showWallpaperBadge(showWallpaperBadge)
    {
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
        if (!m_preview.backgroundImagePath.isEmpty() && QFileInfo::exists(m_preview.backgroundImagePath)) {
            m_wallpaper = QPixmap(m_preview.backgroundImagePath);
        }
    }

   protected:
    void paintEvent(QPaintEvent* /*event*/) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);

        const QRectF full = QRectF(rect()).adjusted(4.0, 4.0, -4.0, -4.0);
        const QRectF stage(full.left(), full.top(), full.width(), full.height() - 34.0);
        const qreal sr = 12.0;

        p.save();
        QPainterPath clip;
        clip.addRoundedRect(stage, sr, sr);
        p.setClipPath(clip);

        QLinearGradient bgGrad(stage.topLeft(), stage.bottomRight());
        bgGrad.setColorAt(0.0, m_preview.bgDeep);
        bgGrad.setColorAt(1.0, m_preview.bgMid);
        p.fillRect(stage, bgGrad);

        const double glowScale = std::clamp(m_preview.effectIntensity / 100.0, 0.15, 1.0);
        QRadialGradient orb1(QPointF(stage.left() + stage.width() * 0.25, stage.top() + stage.height() * 0.28), stage.width() * 0.55);
        orb1.setColorAt(0.0, withAlpha(m_preview.bgGlow1, static_cast<int>((m_preview.isDark ? 125 : 95) * glowScale)));
        orb1.setColorAt(1.0, Qt::transparent);
        p.fillRect(stage, orb1);

        QRadialGradient orb2(QPointF(stage.right() - stage.width() * 0.18, stage.bottom() - stage.height() * 0.15), stage.width() * 0.5);
        orb2.setColorAt(0.0, withAlpha(m_preview.bgGlow2, static_cast<int>((m_preview.isDark ? 115 : 85) * glowScale)));
        orb2.setColorAt(1.0, Qt::transparent);
        p.fillRect(stage, orb2);

        if (!m_wallpaper.isNull()) {
            drawWallpaperCover(p, stage, m_wallpaper, m_preview);
        }

        // Mini left nav rail
        p.fillRect(QRectF(stage.left(), stage.top(), 24.0, stage.height()), m_preview.surfaceGlass);
        p.setBrush(m_preview.accent);
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(QRectF(stage.left() + 6.0, stage.top() + 18.0, 12.0, 12.0), 4.0, 4.0);

        // Mini frosted card
        const QRectF miniCard(stage.left() + 34.0, stage.top() + 14.0, stage.width() - 46.0, stage.height() - 28.0);
        const qreal miniR = qBound(2.0, static_cast<qreal>(m_preview.baseRadius) * 0.65, 11.0);
        p.setBrush(m_preview.surfaceGlass);
        p.setPen(QPen(m_preview.borderSubtle, 1.0));
        p.drawRoundedRect(miniCard, miniR, miniR);

        // Mini text bars
        p.setPen(Qt::NoPen);
        p.setBrush(withAlpha(m_preview.textPrimary, 210));
        p.drawRoundedRect(QRectF(miniCard.left() + 10.0, miniCard.top() + 12.0, 68.0, 7.0), 3.5, 3.5);
        p.setBrush(withAlpha(m_preview.textSecondary, 140));
        p.drawRoundedRect(QRectF(miniCard.left() + 10.0, miniCard.top() + 25.0, 44.0, 5.0), 2.5, 2.5);

        // Mini PLAY pill honoring style
        const QRectF miniPlay(miniCard.right() - 62.0, miniCard.bottom() - 24.0, 52.0, 16.0);
        drawPlayPillPreview(p, miniPlay, m_preview, 8);

        p.restore();

        // Optional wallpaper badge in top-left for custom themes
        if (m_showWallpaperBadge && !m_wallpaper.isNull()) {
            const QRectF wpBadge(stage.left() + 6.0, stage.top() + 6.0, 18.0, 18.0);
            p.setBrush(withAlpha(QColor(8, 12, 20), 180));
            p.setPen(QPen(withAlpha(Qt::white, 75), 1.0));
            p.drawRoundedRect(wpBadge, 5.0, 5.0);
            FaustIcons::render(&p, wpBadge.adjusted(3.5, 3.5, -3.5, -3.5), FaustIcons::Icon::Image, QColor(240, 244, 250), 1.8);
        }

        // Active check badge
        if (m_active) {
            const QRectF badge(stage.right() - 26.0, stage.top() + 6.0, 20.0, 20.0);
            QLinearGradient bg(badge.topLeft(), badge.bottomRight());
            bg.setColorAt(0.0, m_preview.accent);
            bg.setColorAt(1.0, m_preview.accent2);
            p.setBrush(bg);
            p.setPen(QPen(Qt::white, 1.2));
            p.drawEllipse(badge);
            FaustIcons::render(&p, badge.adjusted(4.5, 4.5, -4.5, -4.5), FaustIcons::Icon::Check, m_preview.accentText, 2.2);
        }

        // Theme name + effect footer
        const DesignTokens& activeTokens = DesignTokens::current();
        QFont nf = font();
        nf.setPixelSize(12);
        nf.setWeight(m_active ? QFont::Bold : QFont::DemiBold);
        p.setFont(nf);
        p.setPen(activeTokens.textPrimary);
        const QString elidedName = QFontMetrics(nf).elidedText(m_preview.name, Qt::ElideRight, qMax(40, static_cast<int>(full.width()) - 82));
        p.drawText(QRectF(full.left() + 6.0, stage.bottom() + 6.0, full.width() - 80.0, 22.0),
                   Qt::AlignLeft | Qt::AlignVCenter, elidedName);

        QFont ef = font();
        ef.setPixelSize(10);
        ef.setWeight(QFont::Medium);
        p.setFont(ef);
        p.setPen(activeTokens.textMuted);
        p.drawText(QRectF(full.right() - 72.0, stage.bottom() + 6.0, 66.0, 22.0),
                   Qt::AlignRight | Qt::AlignVCenter, DesignTokens::effectDisplayName(m_preview.defaultEffect));
    }

   private:
    DesignTokens m_preview;
    QPixmap m_wallpaper;
    bool m_active;
    bool m_showWallpaperBadge;
};

class StudioSectionPanel : public QWidget {
   public:
    explicit StudioSectionPanel(const QString& title, FaustIcons::Icon icon, QWidget* parent = nullptr)
        : QWidget(parent), m_title(title), m_icon(icon)
    {
        m_tokens = DesignTokens::current();
        setAutoFillBackground(false);
        m_bodyLayout = new QVBoxLayout(this);
        m_bodyLayout->setContentsMargins(20, 48, 20, 18);
        m_bodyLayout->setSpacing(14);
    }
    QVBoxLayout* bodyLayout() const { return m_bodyLayout; }
    void applyTokens(const DesignTokens& tokens) { m_tokens = tokens; update(); }

   protected:
    void paintEvent(QPaintEvent* /*event*/) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        const qreal r = static_cast<qreal>(m_tokens.cardRadius());
        const QRectF bg = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        p.setBrush(m_tokens.surfaceGlass);
        p.setPen(QPen(m_tokens.borderSubtle, 1.0));
        p.drawRoundedRect(bg, r, r);

        FaustIcons::render(&p, QRectF(18.0, 15.0, 18.0, 18.0), m_icon, m_tokens.accent, 1.85);
        QFont f = font();
        f.setPixelSize(14);
        f.setWeight(QFont::DemiBold);
        p.setFont(f);
        p.setPen(m_tokens.textPrimary);
        p.drawText(QRectF(44.0, 12.0, width() - 60.0, 24.0), Qt::AlignLeft | Qt::AlignVCenter, m_title);

        p.setPen(QPen(withAlpha(m_tokens.borderSubtle, 120), 1.0));
        p.drawLine(QPointF(18.0, 40.0), QPointF(width() - 18.0, 40.0));
    }

   private:
    QString m_title;
    FaustIcons::Icon m_icon;
    DesignTokens m_tokens;
    QVBoxLayout* m_bodyLayout = nullptr;
};

class ThemePreviewBanner : public QWidget {
   public:
    explicit ThemePreviewBanner(const DesignTokens& draft, QWidget* parent = nullptr)
        : QWidget(parent), m_draft(draft)
    {
        setFixedHeight(158);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        reloadWallpaperIfNeeded();
    }

    void setDraft(const DesignTokens& draft)
    {
        const bool pathChanged = (m_draft.backgroundImagePath != draft.backgroundImagePath);
        m_draft = draft;
        if (pathChanged) {
            reloadWallpaperIfNeeded();
        }
        update();
    }

   protected:
    void paintEvent(QPaintEvent* /*event*/) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);

        const QRectF stage = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        const qreal stageR = 14.0;

        p.save();
        QPainterPath clip;
        clip.addRoundedRect(stage, stageR, stageR);
        p.setClipPath(clip);

        // Backdrop gradient
        QLinearGradient bgGrad(stage.topLeft(), stage.bottomRight());
        bgGrad.setColorAt(0.0, m_draft.bgDeep);
        bgGrad.setColorAt(1.0, m_draft.bgMid);
        p.fillRect(stage, bgGrad);

        // Ambient glow orbs scaled by effectIntensity
        const double glowScale = std::clamp(m_draft.effectIntensity / 100.0, 0.08, 1.0);
        QRadialGradient orb1(QPointF(stage.left() + stage.width() * 0.24, stage.top() + stage.height() * 0.26), stage.width() * 0.42);
        orb1.setColorAt(0.0, withAlpha(m_draft.bgGlow1, static_cast<int>((m_draft.isDark ? 140 : 100) * glowScale)));
        orb1.setColorAt(1.0, Qt::transparent);
        p.fillRect(stage, orb1);

        QRadialGradient orb2(QPointF(stage.right() - stage.width() * 0.16, stage.bottom() - stage.height() * 0.14), stage.width() * 0.38);
        orb2.setColorAt(0.0, withAlpha(m_draft.bgGlow2, static_cast<int>((m_draft.isDark ? 128 : 90) * glowScale)));
        orb2.setColorAt(1.0, Qt::transparent);
        p.fillRect(stage, orb2);

        // Selected wallpaper + dim overlay
        if (!m_wallpaper.isNull()) {
            drawWallpaperCover(p, stage, m_wallpaper, m_draft);
        }

        // Effect motif preview
        drawEffectMotif(p, stage, m_draft);

        // Mock left sidebar
        const QRectF sidebar(stage.left(), stage.top(), 62.0, stage.height());
        p.fillRect(sidebar, m_draft.surfaceGlass);
        p.setPen(QPen(m_draft.borderSubtle, 1.0));
        p.drawLine(QPointF(sidebar.right(), sidebar.top()), QPointF(sidebar.right(), sidebar.bottom()));

        QLinearGradient brandGrad(QPointF(sidebar.left() + 18.0, sidebar.top() + 16.0),
                                  QPointF(sidebar.left() + 44.0, sidebar.top() + 42.0));
        brandGrad.setColorAt(0.0, m_draft.accent);
        brandGrad.setColorAt(1.0, m_draft.accent2);
        p.setBrush(brandGrad);
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(QRectF(sidebar.left() + 18.0, sidebar.top() + 16.0, 26.0, 26.0), 8.0, 8.0);

        for (int i = 0; i < 3; ++i) {
            const bool sel = (i == 0);
            p.setBrush(sel ? m_draft.accentSoft : withAlpha(m_draft.textMuted, 48));
            p.drawRoundedRect(QRectF(sidebar.left() + 16.0, sidebar.top() + 58.0 + i * 26.0, 30.0, 14.0), 5.0, 5.0);
        }

        // Mock main workspace card
        const QRectF card(stage.left() + 82.0, stage.top() + 18.0, stage.width() - 104.0, stage.height() - 36.0);
        const qreal cardR = m_draft.baseRadius == 0 ? 0.0 : qBound(2.0, static_cast<qreal>(m_draft.baseRadius) + 2.0, 20.0);
        p.setBrush(m_draft.surfaceGlass);
        p.setPen(QPen(m_draft.borderSubtle, 1.0));
        p.drawRoundedRect(card, cardR, cardR);

        // Mock instance title & subtitle
        const QString displayTitle = m_draft.name.trimmed().isEmpty() ? QStringLiteral("My Custom Theme") : m_draft.name.trimmed();
        QFont tf = font();
        tf.setPixelSize(16);
        tf.setWeight(QFont::Bold);
        p.setFont(tf);
        p.setPen(m_draft.textPrimary);
        p.drawText(QRectF(card.left() + 20.0, card.top() + 18.0, card.width() - 150.0, 24.0),
                   Qt::AlignLeft | Qt::AlignVCenter,
                   QFontMetrics(tf).elidedText(displayTitle, Qt::ElideRight, qMax(80, static_cast<int>(card.width()) - 156)));

        QFont sf = font();
        sf.setPixelSize(11);
        sf.setWeight(QFont::Medium);
        p.setFont(sf);
        p.setPen(m_draft.textSecondary);
        p.drawText(QRectF(card.left() + 20.0, card.top() + 44.0, card.width() - 150.0, 18.0),
                   Qt::AlignLeft | Qt::AlignVCenter,
                   QStringLiteral("Minecraft 1.21.4  •  Fabric  •  %1").arg(DesignTokens::effectDisplayName(m_draft.defaultEffect)));

        // Mock accent chip
        const QRectF chip(card.left() + 20.0, card.bottom() - 40.0, 92.0, 22.0);
        p.setBrush(m_draft.accentSoft);
        p.setPen(QPen(withAlpha(m_draft.accent, 110), 1.0));
        p.drawRoundedRect(chip, 11.0, 11.0);
        QFont cf = font();
        cf.setPixelSize(10);
        cf.setWeight(QFont::DemiBold);
        p.setFont(cf);
        p.setPen(m_draft.accent);
        p.drawText(chip, Qt::AlignCenter, m_draft.isDark ? QStringLiteral("DARK PALETTE") : QStringLiteral("LIGHT PALETTE"));

        // Mock wallpaper status chip if present
        if (!m_wallpaper.isNull()) {
            const QRectF wpChip(chip.right() + 8.0, card.bottom() - 40.0, 88.0, 22.0);
            p.setBrush(withAlpha(m_draft.raisedBg, 190));
            p.setPen(QPen(m_draft.borderSubtle, 1.0));
            p.drawRoundedRect(wpChip, 11.0, 11.0);
            p.setPen(m_draft.textSecondary);
            p.drawText(wpChip, Qt::AlignCenter, QStringLiteral("WALLPAPER"));
        }

        // Mock PLAY button using exact PlayButtonStyle
        const QRectF playBtn(card.right() - 122.0, card.bottom() - 48.0, 102.0, 34.0);
        drawPlayPillPreview(p, playBtn, m_draft, 12);

        // Live preview corner badge
        const QRectF tag(card.right() - 90.0, card.top() + 14.0, 72.0, 19.0);
        p.setBrush(withAlpha(m_draft.bgDeep, 170));
        p.setPen(QPen(m_draft.borderGlow, 0.9));
        p.drawRoundedRect(tag, 9.5, 9.5);
        QFont bf = font();
        bf.setPixelSize(9);
        bf.setWeight(QFont::Bold);
        p.setFont(bf);
        p.setPen(m_draft.textPrimary);
        p.drawText(tag, Qt::AlignCenter, QStringLiteral("LIVE PREVIEW"));

        p.restore();

        // Crisp outer glow hairline
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(m_draft.borderGlow, 1.2));
        p.drawRoundedRect(stage, stageR, stageR);
    }

   private:
    void reloadWallpaperIfNeeded()
    {
        if (!m_draft.backgroundImagePath.isEmpty() && QFileInfo::exists(m_draft.backgroundImagePath)) {
            m_wallpaper = QPixmap(m_draft.backgroundImagePath);
        } else {
            m_wallpaper = QPixmap();
        }
    }

    DesignTokens m_draft;
    QPixmap m_wallpaper;
};

class ColorSwatchField : public QWidget {
   public:
    ColorSwatchField(const QString& label, const QColor& initial, std::function<void(const QColor&)> onPicked, QWidget* parent = nullptr)
        : QWidget(parent), m_label(label), m_color(initial), m_onPicked(std::move(onPicked))
    {
        m_uiTokens = DesignTokens::current();
        setCursor(Qt::PointingHandCursor);
        setFixedHeight(48);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }

    void setColor(const QColor& c)
    {
        m_color = c;
        update();
    }

    void setUiTokens(const DesignTokens& ui)
    {
        m_uiTokens = ui;
        update();
    }

   protected:
    void enterEvent(QEnterEvent* /*event*/) override { m_hov = true; update(); }
    void leaveEvent(QEvent* /*event*/) override { m_hov = false; update(); }
    void mouseReleaseEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton && rect().contains(event->position().toPoint())) {
            const QColor picked = QColorDialog::getColor(m_color, window(), m_label);
            if (picked.isValid()) {
                m_color = picked;
                update();
                if (m_onPicked) {
                    m_onPicked(picked);
                }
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
        p.setBrush(m_hov ? m_uiTokens.hoverBg : m_uiTokens.raisedBg);
        p.setPen(QPen(m_hov ? m_uiTokens.borderGlow : m_uiTokens.borderSubtle, 1.0));
        p.drawRoundedRect(r, 10.0, 10.0);

        const QRectF swatch(r.left() + 10.0, r.top() + 10.0, 27.0, 27.0);
        p.setBrush(m_color);
        p.setPen(QPen(withAlpha(Qt::white, m_uiTokens.isDark ? 95 : 50), 1.0));
        p.drawRoundedRect(swatch, 7.0, 7.0);

        QFont lf = font();
        lf.setPixelSize(11);
        lf.setWeight(QFont::DemiBold);
        p.setFont(lf);
        p.setPen(m_uiTokens.textPrimary);
        p.drawText(QRectF(swatch.right() + 10.0, r.top() + 7.0, r.right() - swatch.right() - 18.0, 16.0),
                   Qt::AlignLeft | Qt::AlignVCenter, m_label);

        QFont hf = font();
        hf.setPixelSize(10);
        hf.setWeight(QFont::Medium);
        p.setFont(hf);
        p.setPen(m_uiTokens.textMuted);
        p.drawText(QRectF(swatch.right() + 10.0, r.top() + 24.0, r.right() - swatch.right() - 18.0, 15.0),
                   Qt::AlignLeft | Qt::AlignVCenter, m_color.name(QColor::HexRgb).toUpper());
    }

   private:
    QString m_label;
    QColor m_color;
    DesignTokens m_uiTokens;
    std::function<void(const QColor&)> m_onPicked;
    bool m_hov = false;
};

void clearLayout(QLayout* layout)
{
    if (!layout) {
        return;
    }
    while (QLayoutItem* item = layout->takeAt(0)) {
        if (QWidget* w = item->widget()) {
            w->deleteLater();
        }
        delete item;
    }
}

class CreateThemeDialog : public QDialog {
   public:
    CreateThemeDialog(const DesignTokens& uiTokens,
                      const DesignTokens& seedTokens,
                      bool isEditing,
                      QWidget* parent = nullptr)
        : QDialog(parent), m_ui(uiTokens), m_draft(seedTokens), m_editing(isEditing)
    {
        if (!m_editing) {
            m_draft.id.clear();
            m_draft.name.clear();
            m_draft.description.clear();
            m_draft.author = QStringLiteral("Custom");
        }
        deriveCompanionTokens(m_draft);

        setWindowTitle(m_editing ? tr("Edit Custom Theme") : tr("Create Custom Theme"));
        setModal(true);

        int maxH = 700;
        if (QScreen* scr = parent && parent->screen() ? parent->screen() : QGuiApplication::primaryScreen()) {
            maxH = qMin(700, scr->availableGeometry().height() - 48);
        }
        resize(760, qMax(540, maxH));
        setMinimumSize(640, 500);

        const QString bgHex = m_ui.surfaceSolid.name();
        const QString raisedHex = m_ui.raisedBg.name();
        const QString textHex = m_ui.textPrimary.name();
        const QString mutedHex = m_ui.textMuted.name();
        const QString accentHex = m_ui.accent.name();
        const QString borderHex = m_ui.hairline.name();
        const QString strongHex = m_ui.hairlineStrong.name();

        setStyleSheet(QStringLiteral(
            "QDialog#CreateThemeDialog { background-color: %1; color: %3; }"
            "QLabel { color: %3; background: transparent; }"
            "QLineEdit, QComboBox { background-color: %2; color: %3; border: 1px solid %6; "
            "  border-radius: 8px; padding: 6px 10px; min-height: 20px; }"
            "QLineEdit:focus, QComboBox:focus { border: 1px solid %5; }"
            "QComboBox::drop-down { border: none; width: 24px; }"
            "QComboBox QAbstractItemView { background-color: %1; color: %3; border: 1px solid %7; "
            "  selection-background-color: %5; selection-color: %8; }"
            "QScrollArea#DlgScroll { background: transparent; border: none; }"
            "QWidget#DlgScrollBody { background-color: %1; }"
            "QScrollBar:vertical { background: transparent; width: 8px; margin: 2px 0; }"
            "QScrollBar::handle:vertical { background: %6; border-radius: 4px; min-height: 28px; }"
            "QScrollBar::handle:vertical:hover { background: %5; }"
            "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0px; }"
            "QSlider::groove:horizontal { height: 5px; background: %2; border-radius: 2px; }"
            "QSlider::sub-page:horizontal { background: %5; border-radius: 2px; }"
            "QSlider::handle:horizontal { background: %3; border: 2px solid %5; width: 14px; height: 14px; "
            "  margin: -5px 0; border-radius: 8px; }"
            "QLabel#SectionLbl { color: %4; font-size: 11px; font-weight: 700; }")
                          .arg(bgHex, raisedHex, textHex, mutedHex, accentHex, borderHex, strongHex, m_ui.accentText.name()));
        setObjectName(QStringLiteral("CreateThemeDialog"));

        DwmTitleBar::apply(this, m_ui.surfaceSolid, m_ui.textPrimary, m_ui.isDark);

        auto* root = new QVBoxLayout(this);
        root->setContentsMargins(20, 16, 20, 14);
        root->setSpacing(12);

        // Header
        {
            auto* header = new QVBoxLayout;
            header->setSpacing(2);
            auto* titleLbl = new QLabel(m_editing ? tr("Edit Custom Theme") : tr("Create Custom Theme"), this);
            QFont tf = font();
            tf.setPixelSize(20);
            tf.setWeight(QFont::Bold);
            titleLbl->setFont(tf);
            header->addWidget(titleLbl);

            auto* subLbl = new QLabel(tr("Tune palette, wallpaper, animated effect, and play button style with live preview."), this);
            subLbl->setStyleSheet(QStringLiteral("color: %1; font-size: 12px;").arg(m_ui.textSecondary.name()));
            header->addWidget(subLbl);
            root->addLayout(header);
        }

        // Fixed live miniature preview
        m_preview = new ThemePreviewBanner(m_draft, this);
        root->addWidget(m_preview);

        // Scrollable controls body
        auto* scroll = new QScrollArea(this);
        scroll->setObjectName(QStringLiteral("DlgScroll"));
        scroll->setWidgetResizable(true);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        scroll->setFrameShape(QFrame::NoFrame);

        auto* body = new QWidget(scroll);
        body->setObjectName(QStringLiteral("DlgScrollBody"));
        auto* bodyLay = new QVBoxLayout(body);
        bodyLay->setContentsMargins(0, 4, 8, 8);
        bodyLay->setSpacing(14);

        // Identity & Base Preset
        {
            auto* secLbl = new QLabel(tr("IDENTITY & BASE"), body);
            secLbl->setObjectName(QStringLiteral("SectionLbl"));
            bodyLay->addWidget(secLbl);

            auto* idRow = new QHBoxLayout;
            idRow->setSpacing(10);

            auto* nameCol = new QVBoxLayout;
            nameCol->setSpacing(4);
            auto* nameLbl = new QLabel(tr("Name"), body);
            nameLbl->setStyleSheet(QStringLiteral("font-size: 11px; color: %1;").arg(m_ui.textSecondary.name()));
            m_nameEdit = new QLineEdit(body);
            m_nameEdit->setPlaceholderText(tr("My Custom Theme"));
            m_nameEdit->setText(m_draft.name);
            nameCol->addWidget(nameLbl);
            nameCol->addWidget(m_nameEdit);
            idRow->addLayout(nameCol, 1);

            auto* descCol = new QVBoxLayout;
            descCol->setSpacing(4);
            auto* descLbl = new QLabel(tr("Description (optional)"), body);
            descLbl->setStyleSheet(QStringLiteral("font-size: 11px; color: %1;").arg(m_ui.textSecondary.name()));
            m_descEdit = new QLineEdit(body);
            m_descEdit->setPlaceholderText(tr("Short vibe or note"));
            m_descEdit->setText(m_draft.description);
            descCol->addWidget(descLbl);
            descCol->addWidget(m_descEdit);
            idRow->addLayout(descCol, 1);

            bodyLay->addLayout(idRow);

            connect(m_nameEdit, &QLineEdit::textChanged, this, [this](const QString& txt) {
                m_draft.name = txt;
                m_nameEdit->setStyleSheet(QString());
                if (m_validationLbl) {
                    m_validationLbl->clear();
                }
                refreshPreview();
            });
            connect(m_descEdit, &QLineEdit::textChanged, this, [this](const QString& txt) {
                m_draft.description = txt;
            });

            auto* presetRow = new QHBoxLayout;
            presetRow->setSpacing(10);
            auto* presetLbl = new QLabel(tr("Start from"), body);
            presetLbl->setFixedWidth(74);
            presetLbl->setStyleSheet(QStringLiteral("font-size: 12px; color: %1;").arg(m_ui.textSecondary.name()));
            presetRow->addWidget(presetLbl);

            m_presetCombo = new QComboBox(body);
            m_presetCombo->addItem(tr("Current Theme (%1)").arg(m_ui.name.isEmpty() ? m_ui.id : m_ui.name), QStringLiteral("__current__"));
            m_builtins = BuiltinThemes::all();
            for (const auto& bt : m_builtins) {
                m_presetCombo->addItem(bt.name, bt.id);
            }
            m_presetCombo->setMinimumWidth(220);
            if (m_editing) {
                m_presetCombo->setCurrentIndex(0);
            }
            presetRow->addWidget(m_presetCombo);

            connect(m_presetCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int idx) {
                if (idx < 0) {
                    return;
                }
                const QString key = m_presetCombo->itemData(idx).toString();
                DesignTokens preset = (key == QLatin1String("__current__")) ? m_ui : BuiltinThemes::findById(key);
                applyPreset(preset);
            });

            presetRow->addStretch(1);

            m_polarityRow = new QWidget(body);
            auto* polLay = new QHBoxLayout(m_polarityRow);
            polLay->setContentsMargins(0, 0, 0, 0);
            polLay->setSpacing(6);
            presetRow->addWidget(m_polarityRow);

            bodyLay->addLayout(presetRow);
        }

        // 8 Color Pickers (4x2 grid)
        {
            auto* secLbl = new QLabel(tr("COLOR PALETTE"), body);
            secLbl->setObjectName(QStringLiteral("SectionLbl"));
            bodyLay->addWidget(secLbl);

            auto* grid = new QGridLayout;
            grid->setHorizontalSpacing(10);
            grid->setVerticalSpacing(10);

            struct FieldDef {
                const char* label;
                QColor DesignTokens::* member;
            };
            const std::array<FieldDef, 8> defs = {{
                { "BG Deep", &DesignTokens::bgDeep },
                { "BG Mid", &DesignTokens::bgMid },
                { "Glow 1", &DesignTokens::bgGlow1 },
                { "Glow 2", &DesignTokens::bgGlow2 },
                { "Accent 1", &DesignTokens::accent },
                { "Accent 2", &DesignTokens::accent2 },
                { "Card Surface", &DesignTokens::surfaceSolid },
                { "Text Primary", &DesignTokens::textPrimary }
            }};

            for (size_t i = 0; i < defs.size(); ++i) {
                const auto member = defs[i].member;
                auto* field = new ColorSwatchField(tr(defs[i].label), m_draft.*member, [this, member](const QColor& col) {
                    m_draft.*member = opaqueColor(col, m_draft.*member);
                    deriveCompanionTokens(m_draft);
                    refreshPreview();
                }, body);
                m_colorFields[i] = { field, member };
                grid->addWidget(field, static_cast<int>(i / 4), static_cast<int>(i % 4));
            }
            bodyLay->addLayout(grid);
        }

        // Background Image (Wallpaper)
        {
            auto* secLbl = new QLabel(tr("BACKGROUND IMAGE (WALLPAPER)"), body);
            secLbl->setObjectName(QStringLiteral("SectionLbl"));
            bodyLay->addWidget(secLbl);

            auto* wpRow = new QHBoxLayout;
            wpRow->setSpacing(8);
            m_wallpaperLbl = new QLabel(body);
            m_wallpaperLbl->setStyleSheet(QStringLiteral("color: %1; font-size: 12px;").arg(m_ui.textSecondary.name()));
            wpRow->addWidget(m_wallpaperLbl, 1);
            wpRow->addWidget(new StudioPill(tr("Browse..."), false, [this] {
                const QString path = QFileDialog::getOpenFileName(this, tr("Choose Theme Wallpaper"), QString(),
                                                                  tr("Images (*.png *.jpg *.jpeg *.webp *.bmp)"));
                if (!path.isEmpty()) {
                    m_draft.backgroundImagePath = path;
                    updateWallpaperLabel();
                    refreshPreview();
                }
            }, body, FaustIcons::Icon::Image, true));
            wpRow->addWidget(new StudioPill(tr("Clear"), false, [this] {
                m_draft.backgroundImagePath.clear();
                updateWallpaperLabel();
                refreshPreview();
            }, body));
            bodyLay->addLayout(wpRow);

            auto* dimRow = new QHBoxLayout;
            dimRow->setSpacing(12);
            auto* dimLbl = new QLabel(tr("Dim"), body);
            dimLbl->setFixedWidth(74);
            dimLbl->setStyleSheet(QStringLiteral("font-size: 12px; color: %1;").arg(m_ui.textSecondary.name()));
            dimRow->addWidget(dimLbl);
            m_dimSlider = new QSlider(Qt::Horizontal, body);
            m_dimSlider->setRange(0, 90);
            m_dimSlider->setValue(m_draft.backgroundDim);
            dimRow->addWidget(m_dimSlider, 1);
            m_dimVal = new QLabel(QStringLiteral("%1%").arg(m_draft.backgroundDim), body);
            m_dimVal->setFixedWidth(44);
            m_dimVal->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
            dimRow->addWidget(m_dimVal);
            bodyLay->addLayout(dimRow);

            connect(m_dimSlider, &QSlider::valueChanged, this, [this](int val) {
                m_draft.backgroundDim = val;
                m_dimVal->setText(QStringLiteral("%1%").arg(val));
                refreshPreview();
            });
            updateWallpaperLabel();
        }

        // Animated Effect & Intensity
        {
            auto* secLbl = new QLabel(tr("ANIMATED EFFECT"), body);
            secLbl->setObjectName(QStringLiteral("SectionLbl"));
            bodyLay->addWidget(secLbl);

            m_effectGridHost = new QWidget(body);
            auto* fxGrid = new QGridLayout(m_effectGridHost);
            fxGrid->setContentsMargins(0, 0, 0, 0);
            fxGrid->setHorizontalSpacing(8);
            fxGrid->setVerticalSpacing(8);
            bodyLay->addWidget(m_effectGridHost);

            auto* intRow = new QHBoxLayout;
            intRow->setSpacing(12);
            auto* intLbl = new QLabel(tr("Intensity"), body);
            intLbl->setFixedWidth(74);
            intLbl->setStyleSheet(QStringLiteral("font-size: 12px; color: %1;").arg(m_ui.textSecondary.name()));
            intRow->addWidget(intLbl);
            m_intensitySlider = new QSlider(Qt::Horizontal, body);
            m_intensitySlider->setRange(0, 100);
            m_intensitySlider->setValue(m_draft.effectIntensity);
            intRow->addWidget(m_intensitySlider, 1);
            m_intensityVal = new QLabel(QStringLiteral("%1%").arg(m_draft.effectIntensity), body);
            m_intensityVal->setFixedWidth(44);
            m_intensityVal->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
            intRow->addWidget(m_intensityVal);
            bodyLay->addLayout(intRow);

            connect(m_intensitySlider, &QSlider::valueChanged, this, [this](int val) {
                m_draft.effectIntensity = val;
                m_intensityVal->setText(QStringLiteral("%1%").arg(val));
                refreshPreview();
            });
        }

        // Play Button Style & Corner Radius
        {
            auto* secLbl = new QLabel(tr("PLAY BUTTON & GEOMETRY"), body);
            secLbl->setObjectName(QStringLiteral("SectionLbl"));
            bodyLay->addWidget(secLbl);

            auto* pbRow = new QHBoxLayout;
            pbRow->setSpacing(10);
            auto* pbLbl = new QLabel(tr("Play Button"), body);
            pbLbl->setFixedWidth(74);
            pbLbl->setStyleSheet(QStringLiteral("font-size: 12px; color: %1;").arg(m_ui.textSecondary.name()));
            pbRow->addWidget(pbLbl);
            m_playStyleRow = new QWidget(body);
            auto* pbLay = new QHBoxLayout(m_playStyleRow);
            pbLay->setContentsMargins(0, 0, 0, 0);
            pbLay->setSpacing(8);
            pbRow->addWidget(m_playStyleRow, 1);
            bodyLay->addLayout(pbRow);

            auto* rRow = new QHBoxLayout;
            rRow->setSpacing(12);
            auto* rLbl = new QLabel(tr("Radius"), body);
            rLbl->setFixedWidth(74);
            rLbl->setStyleSheet(QStringLiteral("font-size: 12px; color: %1;").arg(m_ui.textSecondary.name()));
            rRow->addWidget(rLbl);
            m_radiusSlider = new QSlider(Qt::Horizontal, body);
            m_radiusSlider->setRange(0, 20);
            m_radiusSlider->setValue(m_draft.baseRadius);
            rRow->addWidget(m_radiusSlider, 1);
            m_radiusVal = new QLabel(QStringLiteral("%1 px").arg(m_draft.baseRadius), body);
            m_radiusVal->setFixedWidth(48);
            m_radiusVal->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
            rRow->addWidget(m_radiusVal);
            bodyLay->addLayout(rRow);

            connect(m_radiusSlider, &QSlider::valueChanged, this, [this](int val) {
                m_draft.baseRadius = val;
                m_radiusVal->setText(QStringLiteral("%1 px").arg(val));
                refreshPreview();
            });
        }

        scroll->setWidget(body);
        root->addWidget(scroll, 1);

        // Footer divider & buttons
        auto* divider = new QWidget(this);
        divider->setFixedHeight(1);
        divider->setStyleSheet(QStringLiteral("background-color: %1;").arg(m_ui.hairline.name()));
        root->addWidget(divider);

        auto* footer = new QHBoxLayout;
        footer->setSpacing(10);

        m_contrastLbl = new QLabel(this);
        m_contrastLbl->setStyleSheet(QStringLiteral("color: %1; font-size: 11px; font-weight: 600;").arg(m_ui.textSecondary.name()));
        footer->addWidget(m_contrastLbl);

        m_validationLbl = new QLabel(this);
        m_validationLbl->setStyleSheet(QStringLiteral("color: %1; font-size: 11px; font-weight: 600;").arg(m_ui.danger.name()));
        footer->addWidget(m_validationLbl);

        footer->addStretch(1);
        footer->addWidget(new StudioPill(tr("Cancel"), false, [this] { reject(); }, this));
        footer->addWidget(new StudioPill(tr("Save & Apply"), true, [this] { submit(); }, this, FaustIcons::Icon::Check, true));
        root->addLayout(footer);

        rebuildPolarityPills();
        rebuildEffectPills();
        rebuildPlayStylePills();
        refreshPreview();
    }

    const DesignTokens& tokens() const { return m_draft; }

   private:
    void applyPreset(const DesignTokens& preset)
    {
        m_draft.isDark = preset.isDark;
        m_draft.bgDeep = preset.bgDeep;
        m_draft.bgMid = preset.bgMid;
        m_draft.bgGlow1 = preset.bgGlow1;
        m_draft.bgGlow2 = preset.bgGlow2;
        m_draft.accent = preset.accent;
        m_draft.accent2 = preset.accent2;
        m_draft.surfaceSolid = preset.surfaceSolid;
        m_draft.textPrimary = preset.textPrimary;
        m_draft.positive = preset.positive;
        m_draft.warning = preset.warning;
        m_draft.danger = preset.danger;
        m_draft.defaultEffect = preset.defaultEffect;
        m_draft.effectIntensity = preset.effectIntensity;
        m_draft.playButtonStyle = preset.playButtonStyle;
        m_draft.baseRadius = preset.baseRadius;
        deriveCompanionTokens(m_draft);

        for (auto& entry : m_colorFields) {
            entry.field->setColor(m_draft.*(entry.member));
        }
        m_intensitySlider->setValue(m_draft.effectIntensity);
        m_radiusSlider->setValue(m_draft.baseRadius);
        rebuildPolarityPills();
        rebuildEffectPills();
        rebuildPlayStylePills();
        refreshPreview();
    }

    void rebuildPolarityPills()
    {
        auto* lay = static_cast<QHBoxLayout*>(m_polarityRow->layout());
        clearLayout(lay);
        lay->addWidget(new StudioPill(tr("Dark"), m_draft.isDark, [this] {
            if (!m_draft.isDark) {
                m_draft.isDark = true;
                deriveCompanionTokens(m_draft);
                rebuildPolarityPills();
                refreshPreview();
            }
        }, m_polarityRow));
        lay->addWidget(new StudioPill(tr("Light"), !m_draft.isDark, [this] {
            if (m_draft.isDark) {
                m_draft.isDark = false;
                deriveCompanionTokens(m_draft);
                rebuildPolarityPills();
                refreshPreview();
            }
        }, m_polarityRow));
    }

    void rebuildEffectPills()
    {
        auto* grid = static_cast<QGridLayout*>(m_effectGridHost->layout());
        clearLayout(grid);

        constexpr std::array<AmbientEffect, 8> effects = {{
            AmbientEffect::NewYear, AmbientEffect::Aurora, AmbientEffect::Voxels, AmbientEffect::Embers,
            AmbientEffect::Starfield, AmbientEffect::Frost, AmbientEffect::CyberGrid, AmbientEffect::None
        }};
        for (size_t i = 0; i < effects.size(); ++i) {
            const AmbientEffect fx = effects[i];
            auto* pill = new StudioPill(DesignTokens::effectDisplayName(fx), m_draft.defaultEffect == fx, [this, fx] {
                m_draft.defaultEffect = fx;
                m_draft.effectMode = fx;
                rebuildEffectPills();
                refreshPreview();
            }, m_effectGridHost);
            grid->addWidget(pill, static_cast<int>(i / 4), static_cast<int>(i % 4), Qt::AlignLeft);
        }
        grid->setColumnStretch(4, 1);
    }

    void rebuildPlayStylePills()
    {
        auto* lay = static_cast<QHBoxLayout*>(m_playStyleRow->layout());
        clearLayout(lay);
        struct PbDef { PlayButtonStyle style; const char* label; };
        constexpr std::array<PbDef, 3> styles = {{
            { PlayButtonStyle::Gradient, "Gradient" },
            { PlayButtonStyle::Solid, "Solid Glow" },
            { PlayButtonStyle::OutlineGlow, "Glass Rim" }
        }};
        for (const auto& def : styles) {
            lay->addWidget(new StudioPill(tr(def.label), m_draft.playButtonStyle == def.style, [this, s = def.style] {
                m_draft.playButtonStyle = s;
                rebuildPlayStylePills();
                refreshPreview();
            }, m_playStyleRow));
        }
        lay->addStretch(1);
    }

    void updateWallpaperLabel()
    {
        if (m_draft.backgroundImagePath.isEmpty()) {
            m_wallpaperLbl->setText(tr("No wallpaper selected"));
            m_wallpaperLbl->setToolTip(QString());
        } else {
            const QFileInfo info(m_draft.backgroundImagePath);
            m_wallpaperLbl->setText(info.fileName());
            m_wallpaperLbl->setToolTip(m_draft.backgroundImagePath);
        }
    }

    void refreshPreview()
    {
        m_preview->setDraft(m_draft);
        const double ratio = DesignTokens::contrastRatio(m_draft.accentText, m_draft.accent);
        const bool pass = ratio >= 4.5;
        m_contrastLbl->setText(tr("Accent contrast %1:1").arg(QString::number(ratio, 'f', 1)));
        m_contrastLbl->setStyleSheet(
            QStringLiteral("color: %1; font-size: 11px; font-weight: 600;")
                .arg(pass ? m_ui.positive.name() : m_ui.warning.name()));
    }

    void submit()
    {
        const QString cleanName = m_nameEdit->text().trimmed();
        if (cleanName.isEmpty()) {
            m_validationLbl->setText(tr("Please enter a theme name."));
            m_nameEdit->setStyleSheet(QStringLiteral("border: 1px solid %1;").arg(m_ui.danger.name()));
            m_nameEdit->setFocus();
            return;
        }
        m_draft.name = cleanName;
        m_draft.description = m_descEdit->text().trimmed();
        deriveCompanionTokens(m_draft);
        accept();
    }

    struct ColorFieldEntry {
        ColorSwatchField* field = nullptr;
        QColor DesignTokens::* member = nullptr;
    };

    DesignTokens m_ui;
    DesignTokens m_draft;
    bool m_editing = false;
    QList<DesignTokens> m_builtins;

    ThemePreviewBanner* m_preview = nullptr;
    QLineEdit* m_nameEdit = nullptr;
    QLineEdit* m_descEdit = nullptr;
    QComboBox* m_presetCombo = nullptr;
    QWidget* m_polarityRow = nullptr;
    std::array<ColorFieldEntry, 8> m_colorFields{};

    QLabel* m_wallpaperLbl = nullptr;
    QSlider* m_dimSlider = nullptr;
    QLabel* m_dimVal = nullptr;

    QWidget* m_effectGridHost = nullptr;
    QSlider* m_intensitySlider = nullptr;
    QLabel* m_intensityVal = nullptr;

    QWidget* m_playStyleRow = nullptr;
    QSlider* m_radiusSlider = nullptr;
    QLabel* m_radiusVal = nullptr;

    QLabel* m_contrastLbl = nullptr;
    QLabel* m_validationLbl = nullptr;
};

}  // namespace

ThemeStudioPage::ThemeStudioPage(QWidget* parent) : QWidget(parent)
{
    m_tokens = DesignTokens::current();
    setAutoFillBackground(false);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(28, 18, 28, 16);
    root->setSpacing(12);

    // Header
    {
        auto* header = new QHBoxLayout;
        header->setSpacing(10);

        m_title = new QLabel(tr("Themes & Effects"), this);
        header->addWidget(m_title);

        m_activePill = new QLabel(this);
        m_activePill->setFixedHeight(26);
        m_activePill->setAlignment(Qt::AlignCenter);
        header->addWidget(m_activePill);

        header->addStretch(1);

        header->addWidget(new StudioPill(tr("Create Theme"), true, [this] { openCreateThemeDialog(); }, this, FaustIcons::Icon::Plus, true));
        header->addWidget(new StudioPill(tr("Import JSON"), false, [this] { importJsonTheme(); }, this, FaustIcons::Icon::Download, true));
        header->addWidget(new StudioPill(tr("Export JSON"), false, [this] { exportJsonTheme(); }, this, FaustIcons::Icon::Export, true));
        header->addWidget(new StudioPill(tr("Reset"), false, [this] { resetCustomizations(); }, this, FaustIcons::Icon::Reset, true));
        root->addLayout(header);
    }

    // Main scroll area
    m_scroll = new TransparentScrollArea(this);
    m_scroll->setWidgetResizable(true);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    m_content = new QWidget(m_scroll);
    m_content->setAutoFillBackground(false);
    auto* contentLay = new QVBoxLayout(m_content);
    contentLay->setContentsMargins(0, 4, 10, 24);
    contentLay->setSpacing(16);

    // Flagship Theme Swatch Grid
    auto* themeSection = new StudioSectionPanel(tr("Flagship Themes"), FaustIcons::Icon::Palette, m_content);
    m_sectionPanels.append(themeSection);
    m_themeGrid = new QGridLayout;
    m_themeGrid->setHorizontalSpacing(12);
    m_themeGrid->setVerticalSpacing(12);
    m_themeGrid->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    themeSection->bodyLayout()->addLayout(m_themeGrid);
    contentLay->addWidget(themeSection);

    // My Custom Themes Section
    auto* customSection = new StudioSectionPanel(tr("My Custom Themes"), FaustIcons::Icon::Sparkles, m_content);
    m_sectionPanels.append(customSection);
    {
        m_customEmptyWidget = new QWidget(customSection);
        auto* emptyLay = new QHBoxLayout(m_customEmptyWidget);
        emptyLay->setContentsMargins(2, 4, 2, 4);
        emptyLay->setSpacing(12);
        auto* hintLbl = new QLabel(tr("Create your own theme with custom colors, wallpaper, and animated effects."), m_customEmptyWidget);
        hintLbl->setWordWrap(true);
        emptyLay->addWidget(hintLbl, 1);
        emptyLay->addWidget(new StudioPill(tr("Create Theme"), true, [this] { openCreateThemeDialog(); },
                                           m_customEmptyWidget, FaustIcons::Icon::Plus, true));
        customSection->bodyLayout()->addWidget(m_customEmptyWidget);

        m_customGridWidget = new QWidget(customSection);
        m_customGrid = new QGridLayout(m_customGridWidget);
        m_customGrid->setContentsMargins(0, 0, 0, 0);
        m_customGrid->setHorizontalSpacing(12);
        m_customGrid->setVerticalSpacing(12);
        m_customGrid->setAlignment(Qt::AlignLeft | Qt::AlignTop);
        customSection->bodyLayout()->addWidget(m_customGridWidget);
    }
    contentLay->addWidget(customSection);

    // Colors & Accents
    auto* colorSection = new StudioSectionPanel(tr("Colors & Accents"), FaustIcons::Icon::Sparkles, m_content);
    m_sectionPanels.append(colorSection);
    {
        auto* row1 = new QHBoxLayout;
        row1->setSpacing(10);
        auto* l1 = new QLabel(tr("Primary Accent"), colorSection);
        l1->setFixedWidth(132);
        row1->addWidget(l1);
        m_accent1Row = new QWidget(colorSection);
        m_accent1Row->setLayout(new QHBoxLayout);
        m_accent1Row->layout()->setContentsMargins(0, 0, 0, 0);
        m_accent1Row->layout()->setSpacing(8);
        row1->addWidget(m_accent1Row, 1);
        colorSection->bodyLayout()->addLayout(row1);

        auto* row2 = new QHBoxLayout;
        row2->setSpacing(10);
        auto* l2 = new QLabel(tr("Secondary Accent"), colorSection);
        l2->setFixedWidth(132);
        row2->addWidget(l2);
        m_accent2Row = new QWidget(colorSection);
        m_accent2Row->setLayout(new QHBoxLayout);
        m_accent2Row->layout()->setContentsMargins(0, 0, 0, 0);
        m_accent2Row->layout()->setSpacing(8);
        row2->addWidget(m_accent2Row, 1);
        colorSection->bodyLayout()->addLayout(row2);
    }
    contentLay->addWidget(colorSection);

    // Background Effects & Wallpaper
    auto* fxSection = new StudioSectionPanel(tr("Animated Background & Wallpaper"), FaustIcons::Icon::Flame, m_content);
    m_sectionPanels.append(fxSection);
    {
        m_effectRow = new QWidget(fxSection);
        m_effectRow->setLayout(new QHBoxLayout);
        m_effectRow->layout()->setContentsMargins(0, 0, 0, 0);
        m_effectRow->layout()->setSpacing(8);
        fxSection->bodyLayout()->addWidget(m_effectRow);

        auto* intRow = new QHBoxLayout;
        intRow->setSpacing(12);
        auto* il = new QLabel(tr("Effect Intensity"), fxSection);
        il->setFixedWidth(132);
        intRow->addWidget(il);
        m_intensitySlider = new QSlider(Qt::Horizontal, fxSection);
        m_intensitySlider->setRange(0, 100);
        intRow->addWidget(m_intensitySlider, 1);
        m_intensityVal = new QLabel(QStringLiteral("75%"), fxSection);
        m_intensityVal->setFixedWidth(44);
        m_intensityVal->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        intRow->addWidget(m_intensityVal);
        fxSection->bodyLayout()->addLayout(intRow);

        connect(m_intensitySlider, &QSlider::valueChanged, this, [this](int val) {
            m_intensityVal->setText(QStringLiteral("%1%").arg(val));
            if (!m_updating) {
                APPLICATION->settings()->set("UiEffectIntensity", val);
                commitOverrides();
            }
        });

        auto* wpRow = new QHBoxLayout;
        wpRow->setSpacing(10);
        auto* wl = new QLabel(tr("Wallpaper"), fxSection);
        wl->setFixedWidth(132);
        wpRow->addWidget(wl);
        m_wallpaperLbl = new QLabel(tr("None"), fxSection);
        wpRow->addWidget(m_wallpaperLbl, 1);
        wpRow->addWidget(new StudioPill(tr("Browse..."), false, [this] { pickWallpaper(); }, fxSection, FaustIcons::Icon::Image, true));
        wpRow->addWidget(new StudioPill(tr("Clear"), false, [this] { clearWallpaper(); }, fxSection));
        fxSection->bodyLayout()->addLayout(wpRow);

        auto* dimRow = new QHBoxLayout;
        dimRow->setSpacing(12);
        auto* dl = new QLabel(tr("Wallpaper Dim"), fxSection);
        dl->setFixedWidth(132);
        dimRow->addWidget(dl);
        m_dimSlider = new QSlider(Qt::Horizontal, fxSection);
        m_dimSlider->setRange(0, 90);
        dimRow->addWidget(m_dimSlider, 1);
        m_dimVal = new QLabel(QStringLiteral("45%"), fxSection);
        m_dimVal->setFixedWidth(44);
        m_dimVal->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        dimRow->addWidget(m_dimVal);
        fxSection->bodyLayout()->addLayout(dimRow);

        connect(m_dimSlider, &QSlider::valueChanged, this, [this](int val) {
            m_dimVal->setText(QStringLiteral("%1%").arg(val));
            if (!m_updating) {
                APPLICATION->settings()->set("UiBackgroundDim", val);
                commitOverrides();
            }
        });
    }
    contentLay->addWidget(fxSection);

    // Style, Typography & Motion
    auto* styleSection = new StudioSectionPanel(tr("Style, Motion & Shell"), FaustIcons::Icon::Sliders, m_content);
    m_sectionPanels.append(styleSection);
    {
        auto* pbRow = new QHBoxLayout;
        pbRow->setSpacing(10);
        auto* pl = new QLabel(tr("Play Button Style"), styleSection);
        pl->setFixedWidth(132);
        pbRow->addWidget(pl);
        m_playStyleRow = new QWidget(styleSection);
        m_playStyleRow->setLayout(new QHBoxLayout);
        m_playStyleRow->layout()->setContentsMargins(0, 0, 0, 0);
        m_playStyleRow->layout()->setSpacing(8);
        pbRow->addWidget(m_playStyleRow, 1);
        styleSection->bodyLayout()->addLayout(pbRow);

        auto* rRow = new QHBoxLayout;
        rRow->setSpacing(12);
        auto* rl = new QLabel(tr("Corner Radius"), styleSection);
        rl->setFixedWidth(132);
        rRow->addWidget(rl);
        m_radiusSlider = new QSlider(Qt::Horizontal, styleSection);
        m_radiusSlider->setRange(0, 20);
        rRow->addWidget(m_radiusSlider, 1);
        m_radiusVal = new QLabel(QStringLiteral("12 px"), styleSection);
        m_radiusVal->setFixedWidth(48);
        m_radiusVal->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        rRow->addWidget(m_radiusVal);
        styleSection->bodyLayout()->addLayout(rRow);

        connect(m_radiusSlider, &QSlider::valueChanged, this, [this](int val) {
            m_radiusVal->setText(QStringLiteral("%1 px").arg(val));
            if (!m_updating) {
                APPLICATION->settings()->set("UiCornerRadius", val);
                commitOverrides();
            }
        });

        auto* spRow = new QHBoxLayout;
        spRow->setSpacing(10);
        auto* sl = new QLabel(tr("Animation Speed"), styleSection);
        sl->setFixedWidth(132);
        spRow->addWidget(sl);
        m_speedRow = new QWidget(styleSection);
        m_speedRow->setLayout(new QHBoxLayout);
        m_speedRow->layout()->setContentsMargins(0, 0, 0, 0);
        m_speedRow->layout()->setSpacing(8);
        spRow->addWidget(m_speedRow, 1);
        styleSection->bodyLayout()->addLayout(spRow);

        auto* dRow = new QHBoxLayout;
        dRow->setSpacing(10);
        auto* dl = new QLabel(tr("UI Density"), styleSection);
        dl->setFixedWidth(132);
        dRow->addWidget(dl);
        m_densityRow = new QWidget(styleSection);
        m_densityRow->setLayout(new QHBoxLayout);
        m_densityRow->layout()->setContentsMargins(0, 0, 0, 0);
        m_densityRow->layout()->setSpacing(8);
        dRow->addWidget(m_densityRow, 1);
        styleSection->bodyLayout()->addLayout(dRow);

        auto* fontRow = new QHBoxLayout;
        fontRow->setSpacing(10);
        auto* fl = new QLabel(tr("UI Font"), styleSection);
        fl->setFixedWidth(132);
        fontRow->addWidget(fl);
        m_fontCombo = new QFontComboBox(styleSection);
        m_fontCombo->setMaximumWidth(260);
        fontRow->addWidget(m_fontCombo);
        m_fontSizeSpin = new QSpinBox(styleSection);
        m_fontSizeSpin->setRange(0, 16);
        m_fontSizeSpin->setSpecialValueText(tr("Auto"));
        m_fontSizeSpin->setSuffix(tr(" pt"));
        m_fontSizeSpin->setFixedWidth(112);
        fontRow->addWidget(m_fontSizeSpin);
        fontRow->addStretch(1);
        styleSection->bodyLayout()->addLayout(fontRow);

        connect(m_fontCombo, &QFontComboBox::currentFontChanged, this, [this](const QFont& f) {
            if (!m_updating) {
                APPLICATION->settings()->set("UiFontFamily", f.family());
                commitOverrides();
            }
        });
        connect(m_fontSizeSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int val) {
            if (!m_updating) {
                APPLICATION->settings()->set("UiFontSize", val);
                commitOverrides();
            }
        });

        auto* toggleRow = new QHBoxLayout;
        toggleRow->setSpacing(20);
        m_reducedMotionChk = new QCheckBox(tr("Reduced Motion"), styleSection);
        m_crossfadeChk = new QCheckBox(tr("Theme Crossfade"), styleSection);
        m_navExpandedChk = new QCheckBox(tr("Expanded Sidebar"), styleSection);
        m_showKeycapsChk = new QCheckBox(tr("Show Keycaps"), styleSection);
        toggleRow->addWidget(m_reducedMotionChk);
        toggleRow->addWidget(m_crossfadeChk);
        toggleRow->addWidget(m_navExpandedChk);
        toggleRow->addWidget(m_showKeycapsChk);
        toggleRow->addStretch(1);
        styleSection->bodyLayout()->addLayout(toggleRow);

        connect(m_reducedMotionChk, &QCheckBox::toggled, this, [this](bool on) {
            if (!m_updating) {
                APPLICATION->settings()->set("UiReducedMotion", on);
                commitOverrides();
            }
        });
        connect(m_crossfadeChk, &QCheckBox::toggled, this, [this](bool on) {
            if (!m_updating) {
                APPLICATION->settings()->set("UiThemeCrossfade", on);
                commitOverrides();
            }
        });
        connect(m_navExpandedChk, &QCheckBox::toggled, this, [this](bool on) {
            if (!m_updating) {
                APPLICATION->settings()->set("UiNavExpanded", on);
                commitOverrides();
            }
        });
        connect(m_showKeycapsChk, &QCheckBox::toggled, this, [this](bool on) {
            if (!m_updating) {
                APPLICATION->settings()->set("UiShowKeycaps", on);
                commitOverrides();
            }
        });

        auto* footerBtns = new QHBoxLayout;
        footerBtns->setSpacing(10);
        footerBtns->addWidget(new StudioPill(tr("Open Classic Settings"), false, [this] { emit openSettingsClicked(); },
                                             styleSection, FaustIcons::Icon::Settings, true));
        footerBtns->addWidget(new StudioPill(tr("Switch to Classic Prism UI"), false, [this] { emit toggleLegacyModeClicked(); },
                                             styleSection, FaustIcons::Icon::Keyboard, true));
        footerBtns->addStretch(1);
        styleSection->bodyLayout()->addLayout(footerBtns);
    }
    contentLay->addWidget(styleSection);

    // 6. Dedicated Sound Studio (stereo polyphonic synth + per-event mixer + custom WAV)
    auto* soundSection = new StudioSectionPanel(tr("Sound Studio"), FaustIcons::Icon::Sliders, m_content);
    soundSection->setObjectName(QStringLiteral("faustSoundStudioSection"));
    m_sectionPanels.append(soundSection);
    {
        auto* body = soundSection->bodyLayout();

        auto* masterRow = new QHBoxLayout;
        masterRow->setSpacing(12);
        auto* soundsChk = new QCheckBox(tr("Enable UI Sounds"), soundSection);
        soundsChk->setObjectName(QStringLiteral("faustUiSoundsChk"));
        soundsChk->setChecked(FaustAudio::isEnabled());
        masterRow->addWidget(soundsChk);
        masterRow->addStretch(1);

        auto* previewAllBtn = new StudioPill(
            tr("Preview Launch"), false,
            [] { FaustAudio::playPreview(FaustAudio::Sound::Launch); },
            soundSection, FaustIcons::Icon::Play, true);
        masterRow->addWidget(previewAllBtn);

        auto* resetAudioBtn = new StudioPill(
            tr("Reset Audio"), false,
            [this] {
                FaustAudio::resetDefaults();
                applyDesignTokens(m_tokens);
                FaustAudio::playPreview(FaustAudio::Sound::ThemeSwitch);
                ToastNotification::showMessage(window(), tr("Sound settings reset"), ToastKind::Info, 2200);
            },
            soundSection, FaustIcons::Icon::Reset, true);
        masterRow->addWidget(resetAudioBtn);
        body->addLayout(masterRow);

        auto* soundControls = new QWidget(soundSection);
        soundControls->setObjectName(QStringLiteral("faustSoundControls"));
        soundControls->setAutoFillBackground(false);
        soundControls->setEnabled(FaustAudio::isEnabled());
        auto* scLay = new QVBoxLayout(soundControls);
        scLay->setContentsMargins(0, 4, 0, 0);
        scLay->setSpacing(10);

        // Pack selector row
        auto* packRow = new QHBoxLayout;
        packRow->setSpacing(8);
        auto* packLbl = new QLabel(tr("Sound Pack"), soundControls);
        packLbl->setFixedWidth(132);
        packRow->addWidget(packLbl);

        auto* packBtnsHost = new QWidget(soundControls);
        packBtnsHost->setAutoFillBackground(false);
        auto* packBtnsLay = new QHBoxLayout(packBtnsHost);
        packBtnsLay->setContentsMargins(0, 0, 0, 0);
        packBtnsLay->setSpacing(6);
        auto rebuildPackPills = [this, packBtnsHost, packBtnsLay]() {
            clearLayout(packBtnsLay);
            const QString activeId = FaustAudio::packId();
            for (const auto& pk : FaustAudio::packs()) {
                auto* pill = new StudioPill(
                    pk.label,
                    pk.id == activeId,
                    [this, id = pk.id, packBtnsHost]() {
                        FaustAudio::setPackId(id);
                        FaustAudio::playPreview(FaustAudio::Sound::ThemeSwitch);
                        // Rebuild selection visuals cleanly
                        QTimer::singleShot(0, this, [this] { applyDesignTokens(m_tokens); });
                        Q_UNUSED(packBtnsHost);
                    },
                    packBtnsHost, FaustIcons::Icon::Sparkles, false);
                pill->setToolTip(pk.description);
                packBtnsLay->addWidget(pill);
            }
            packBtnsLay->addStretch(1);
        };
        packBtnsHost->setObjectName(QStringLiteral("faustSoundPackHost"));
        rebuildPackPills();
        packRow->addWidget(packBtnsHost, 1);
        scLay->addLayout(packRow);

        auto makeShapingRow = [this, scLay, soundControls](const QString& labelText,
                                                           const QString& objPrefix,
                                                           int minVal,
                                                           int maxVal,
                                                           int initial,
                                                           std::function<QString(int)> fmt,
                                                           std::function<void(int)> onChange) {
            auto* row = new QHBoxLayout;
            row->setSpacing(10);
            auto* lbl = new QLabel(labelText, soundControls);
            lbl->setFixedWidth(132);
            row->addWidget(lbl);

            auto* slider = new QSlider(Qt::Horizontal, soundControls);
            slider->setObjectName(objPrefix + QStringLiteral("Slider"));
            slider->setRange(minVal, maxVal);
            slider->setValue(initial);
            row->addWidget(slider, 1);

            auto* valLbl = new QLabel(fmt(initial), soundControls);
            valLbl->setObjectName(objPrefix + QStringLiteral("Val"));
            valLbl->setFixedWidth(58);
            valLbl->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
            row->addWidget(valLbl);

            scLay->addLayout(row);

            connect(slider, &QSlider::valueChanged, this, [this, valLbl, fmt, onChange](int val) {
                valLbl->setText(fmt(val));
                if (!m_updating && onChange) {
                    onChange(val);
                }
            });
        };

        makeShapingRow(
            tr("Master Volume"), QStringLiteral("faustUiSoundVol"), 0, 100, FaustAudio::volume(),
            [](int v) { return QStringLiteral("%1%").arg(v); },
            [](int v) { FaustAudio::setVolume(v); });
        makeShapingRow(
            tr("Pitch Shift"), QStringLiteral("faustUiSoundPitch"), -12, 12, FaustAudio::pitchSemitones(),
            [](int v) { return v > 0 ? QStringLiteral("+%1 st").arg(v) : QStringLiteral("%1 st").arg(v); },
            [](int v) { FaustAudio::setPitchSemitones(v); });
        makeShapingRow(
            tr("Tone / Warmth"), QStringLiteral("faustUiSoundWarmth"), 0, 100, FaustAudio::warmth(),
            [](int v) { return QStringLiteral("%1%").arg(v); },
            [](int v) { FaustAudio::setWarmth(v); });
        makeShapingRow(
            tr("Space / Reverb"), QStringLiteral("faustUiSoundReverb"), 0, 100, FaustAudio::reverb(),
            [](int v) { return QStringLiteral("%1%").arg(v); },
            [](int v) { FaustAudio::setReverb(v); });

        // Per-event mixer header
        auto* mixerHeader = new QLabel(tr("Per-Event Mixer — toggle, trim volume, preview, or pick a custom .wav file"), soundControls);
        mixerHeader->setObjectName(QStringLiteral("faustSoundMixerHeader"));
        scLay->addSpacing(4);
        scLay->addWidget(mixerHeader);

        // Per-event mixer rows
        for (const auto& ev : FaustAudio::events()) {
            const FaustAudio::Sound sound = ev.sound;
            auto* evRow = new QHBoxLayout;
            evRow->setSpacing(10);

            auto* chk = new QCheckBox(ev.label, soundControls);
            chk->setObjectName(QStringLiteral("faustEvChk_") + ev.key);
            chk->setFixedWidth(152);
            chk->setChecked(FaustAudio::isEventEnabled(sound));
            evRow->addWidget(chk);

            auto* gainSlider = new QSlider(Qt::Horizontal, soundControls);
            gainSlider->setObjectName(QStringLiteral("faustEvVol_") + ev.key);
            gainSlider->setRange(0, 150);
            gainSlider->setValue(FaustAudio::eventVolume(sound));
            gainSlider->setEnabled(chk->isChecked());
            evRow->addWidget(gainSlider, 1);

            auto* gainVal = new QLabel(QStringLiteral("%1%").arg(FaustAudio::eventVolume(sound)), soundControls);
            gainVal->setObjectName(QStringLiteral("faustEvVal_") + ev.key);
            gainVal->setFixedWidth(44);
            gainVal->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
            evRow->addWidget(gainVal);

            auto* playBtn = new StudioPill(
                tr("Play"), false,
                [sound] { FaustAudio::playPreview(sound); },
                soundControls, FaustIcons::Icon::Play, true);
            evRow->addWidget(playBtn);

            const QString curPath = FaustAudio::customSoundPath(sound);
            auto* wavBtn = new StudioPill(
                curPath.isEmpty() ? tr("WAV...") : tr("Custom"),
                !curPath.isEmpty(),
                [this, sound]() {
                    const QString picked = QFileDialog::getOpenFileName(
                        window(), tr("Choose Custom WAV Sound"), QString(), tr("WAV Audio (*.wav)"));
                    if (!picked.isEmpty()) {
                        FaustAudio::setCustomSoundPath(sound, picked);
                        FaustAudio::playPreview(sound);
                        QTimer::singleShot(0, this, [this] { applyDesignTokens(m_tokens); });
                    }
                },
                soundControls, FaustIcons::Icon::Folder, true);
            wavBtn->setObjectName(QStringLiteral("faustEvWav_") + ev.key);
            wavBtn->setToolTip(curPath.isEmpty() ? tr("Load a custom .wav file (max 8s)") : curPath);
            evRow->addWidget(wavBtn);

            auto* clrBtn = new StudioPill(
                tr("Clear"), false,
                [this, sound]() {
                    FaustAudio::setCustomSoundPath(sound, QString());
                    QTimer::singleShot(0, this, [this] { applyDesignTokens(m_tokens); });
                },
                soundControls, FaustIcons::Icon::Reset, true);
            clrBtn->setObjectName(QStringLiteral("faustEvClr_") + ev.key);
            clrBtn->setVisible(!curPath.isEmpty());
            evRow->addWidget(clrBtn);

            scLay->addLayout(evRow);

            connect(chk, &QCheckBox::toggled, this, [this, sound, gainSlider](bool on) {
                gainSlider->setEnabled(on);
                if (!m_updating) {
                    FaustAudio::setEventEnabled(sound, on);
                    if (on) {
                        FaustAudio::playPreview(sound);
                    }
                }
            });
            connect(gainSlider, &QSlider::valueChanged, this, [this, sound, gainVal](int val) {
                gainVal->setText(QStringLiteral("%1%").arg(val));
                if (!m_updating) {
                    FaustAudio::setEventVolume(sound, val);
                }
            });
        }

        body->addWidget(soundControls);

        connect(soundsChk, &QCheckBox::toggled, this, [this, soundControls](bool on) {
            soundControls->setEnabled(on);
            if (!m_updating) {
                FaustAudio::setEnabled(on);
                if (on) {
                    FaustAudio::playPreview(FaustAudio::Sound::Toggle);
                }
            }
        });
    }
    contentLay->addWidget(soundSection);

    m_scroll->setWidget(m_content);
    root->addWidget(m_scroll, 1);

    applyDesignTokens(m_tokens);
}

void ThemeStudioPage::paintEvent(QPaintEvent* /*event*/) {}

void ThemeStudioPage::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    const int cols = themeColumns();
    if (cols != m_lastThemeCols) {
        rebuildThemeGrid();
        rebuildCustomThemeGrid();
    }
}

int ThemeStudioPage::themeColumns() const
{
    const int avail = qMax(kSwatchW, width() - 108);
    return qMax(1, (avail + 12) / (kSwatchW + 12));
}

void ThemeStudioPage::applyDesignTokens(const DesignTokens& tokens)
{
    m_updating = true;
    m_tokens = tokens;

    QFont tf = font();
    if (!tokens.fontFamily.isEmpty()) {
        tf.setFamily(tokens.fontFamily);
    }
    tf.setPixelSize(26);
    tf.setWeight(QFont::Bold);
    m_title->setFont(tf);
    m_title->setStyleSheet(QStringLiteral("color: %1; background: transparent;").arg(tokens.textPrimary.name()));

    m_activePill->setText(tokens.name.isEmpty() ? tokens.id : tokens.name);
    m_activePill->setStyleSheet(
        QStringLiteral(
            "QLabel { background-color: %1; color: %2; border: 1px solid %3; "
            "border-radius: 13px; padding: 0px 12px; font-size: 11px; font-weight: 600; }")
            .arg(tokens.surfaceGlass.name(QColor::HexArgb), tokens.accent.name(), tokens.borderGlow.name(QColor::HexArgb)));

    for (auto* panelWidget : m_sectionPanels) {
        if (auto* sp = dynamic_cast<StudioSectionPanel*>(panelWidget)) {
            sp->applyTokens(tokens);
        }
    }

    // Keep header & empty-state pills tinted with the active theme
    for (auto* w : findChildren<QWidget*>()) {
        if (auto* pill = dynamic_cast<StudioPill*>(w)) {
            pill->setTokens(tokens);
        }
    }

    if (m_customEmptyWidget) {
        if (auto* hint = m_customEmptyWidget->findChild<QLabel*>()) {
            hint->setStyleSheet(QStringLiteral("color: %1; background: transparent; font-size: 12px;").arg(tokens.textSecondary.name()));
        }
    }

    m_intensitySlider->setValue(tokens.effectIntensity);
    m_intensityVal->setText(QStringLiteral("%1%").arg(tokens.effectIntensity));
    m_dimSlider->setValue(tokens.backgroundDim);
    m_dimVal->setText(QStringLiteral("%1%").arg(tokens.backgroundDim));
    m_wallpaperLbl->setText(tokens.backgroundImagePath.isEmpty() ? tr("None") : QFileInfo(tokens.backgroundImagePath).fileName());
    m_radiusSlider->setValue(tokens.baseRadius);
    m_radiusVal->setText(QStringLiteral("%1 px").arg(tokens.baseRadius));

    m_reducedMotionChk->setChecked(tokens.reducedMotion);
    m_crossfadeChk->setChecked(tokens.themeCrossfade);
    m_navExpandedChk->setChecked(tokens.navExpanded);
    m_showKeycapsChk->setChecked(tokens.showKeycaps);
    m_fontSizeSpin->setValue(tokens.fontSize);

    if (auto* soundsChk = findChild<QCheckBox*>(QStringLiteral("faustUiSoundsChk"))) {
        const bool enabled = FaustAudio::isEnabled();
        soundsChk->setChecked(enabled);
        if (auto* controls = findChild<QWidget*>(QStringLiteral("faustSoundControls"))) {
            controls->setEnabled(enabled);
        }
        auto syncSlider = [this](const QString& prefix, int value, const QString& text) {
            if (auto* s = findChild<QSlider*>(prefix + QStringLiteral("Slider"))) {
                s->setValue(value);
            }
            if (auto* l = findChild<QLabel*>(prefix + QStringLiteral("Val"))) {
                l->setText(text);
            }
        };
        const int vol = FaustAudio::volume();
        const int pitch = FaustAudio::pitchSemitones();
        const int warmth = FaustAudio::warmth();
        const int reverb = FaustAudio::reverb();
        syncSlider(QStringLiteral("faustUiSoundVol"), vol, QStringLiteral("%1%").arg(vol));
        syncSlider(QStringLiteral("faustUiSoundPitch"), pitch,
                   pitch > 0 ? QStringLiteral("+%1 st").arg(pitch) : QStringLiteral("%1 st").arg(pitch));
        syncSlider(QStringLiteral("faustUiSoundWarmth"), warmth, QStringLiteral("%1%").arg(warmth));
        syncSlider(QStringLiteral("faustUiSoundReverb"), reverb, QStringLiteral("%1%").arg(reverb));

        if (auto* mh = findChild<QLabel*>(QStringLiteral("faustSoundMixerHeader"))) {
            mh->setStyleSheet(QStringLiteral("color: %1; font-size: 11px; font-weight: 600; background: transparent;")
                                  .arg(tokens.textMuted.name()));
        }

        if (auto* packHost = findChild<QWidget*>(QStringLiteral("faustSoundPackHost")); packHost && packHost->layout()) {
            clearLayout(packHost->layout());
            const QString activeId = FaustAudio::packId();
            for (const auto& pk : FaustAudio::packs()) {
                auto* pill = new StudioPill(
                    pk.label,
                    pk.id == activeId,
                    [this, id = pk.id]() {
                        FaustAudio::setPackId(id);
                        FaustAudio::playPreview(FaustAudio::Sound::ThemeSwitch);
                        QTimer::singleShot(0, this, [this] { applyDesignTokens(m_tokens); });
                    },
                    packHost, FaustIcons::Icon::Sparkles, false);
                pill->setToolTip(pk.description);
                packHost->layout()->addWidget(pill);
            }
            static_cast<QHBoxLayout*>(packHost->layout())->addStretch(1);
        }

        for (const auto& ev : FaustAudio::events()) {
            const bool evOn = FaustAudio::isEventEnabled(ev.sound);
            const int evVol = FaustAudio::eventVolume(ev.sound);
            const QString evPath = FaustAudio::customSoundPath(ev.sound);
            if (auto* chk = findChild<QCheckBox*>(QStringLiteral("faustEvChk_") + ev.key)) {
                chk->setChecked(evOn);
            }
            if (auto* gs = findChild<QSlider*>(QStringLiteral("faustEvVol_") + ev.key)) {
                gs->setValue(evVol);
                gs->setEnabled(evOn);
            }
            if (auto* gv = findChild<QLabel*>(QStringLiteral("faustEvVal_") + ev.key)) {
                gv->setText(QStringLiteral("%1%").arg(evVol));
            }
            if (auto* wb = dynamic_cast<StudioPill*>(findChild<QWidget*>(QStringLiteral("faustEvWav_") + ev.key))) {
                wb->setState(evPath.isEmpty() ? tr("WAV...") : tr("Custom"), !evPath.isEmpty());
                wb->setToolTip(evPath.isEmpty() ? tr("Load a custom .wav file (max 8s)") : evPath);
            }
            if (auto* cb = findChild<QWidget*>(QStringLiteral("faustEvClr_") + ev.key)) {
                cb->setVisible(!evPath.isEmpty());
            }
        }
    }

    m_updating = false;

    rebuildThemeGrid();
    rebuildCustomThemeGrid();
    rebuildDynamicControls();
}

void ThemeStudioPage::rebuildThemeGrid()
{
    clearLayout(m_themeGrid);
    const auto themes = BuiltinThemes::all();
    const int cols = themeColumns();
    m_lastThemeCols = cols;

    for (int i = 0; i < themes.size(); ++i) {
        const DesignTokens& preview = themes[i];
        const bool isActive = (preview.id == m_tokens.id);

        auto* card = new HoverGlowCard(m_content);
        card->setFixedSize(kSwatchW, kSwatchH);
        card->setSelected(isActive);
        card->setAccentOverride(preview.accent, preview.accent2);
        card->applyDesignTokens(m_tokens);

        auto* lay = new QVBoxLayout(card);
        lay->setContentsMargins(0, 0, 0, 0);
        lay->addWidget(new ThemeSwatchCanvas(preview, isActive, false, card));

        const QString id = preview.id;
        const QString name = preview.name;
        connect(card, &HoverGlowCard::clicked, this, [this, id, name] {
            APPLICATION->settings()->set("ApplicationTheme", id);
            APPLICATION->themeManager()->setApplicationTheme(id);
            FaustAudio::play(FaustAudio::Sound::ThemeSwitch);
            ToastNotification::showMessage(window(), tr("Theme: %1").arg(name), ToastKind::Info, 2200);
        });

        m_themeGrid->addWidget(card, i / cols, i % cols);
    }
}

void ThemeStudioPage::rebuildCustomThemeGrid()
{
    if (!m_customGrid || !m_customEmptyWidget || !m_customGridWidget) {
        return;
    }

    clearLayout(m_customGrid);
    const QList<DesignTokens> customThemes = APPLICATION->themeManager()->customFaustThemes();
    const bool hasCustom = !customThemes.isEmpty();

    m_customEmptyWidget->setVisible(!hasCustom);
    m_customGridWidget->setVisible(hasCustom);
    if (!hasCustom) {
        return;
    }

    const int cols = themeColumns();
    m_lastThemeCols = cols;

    for (int i = 0; i < customThemes.size(); ++i) {
        const DesignTokens preview = customThemes[i];
        const bool isActive = (preview.id == m_tokens.id);

        auto* card = new HoverGlowCard(m_customGridWidget);
        card->setFixedSize(kSwatchW, kCustomSwatchH);
        card->setSelected(isActive);
        card->setAccentOverride(preview.accent, preview.accent2);
        card->applyDesignTokens(m_tokens);

        auto* lay = new QVBoxLayout(card);
        lay->setContentsMargins(0, 0, 0, 6);
        lay->setSpacing(2);

        auto* swatch = new ThemeSwatchCanvas(preview, isActive, true, card);
        swatch->setFixedHeight(kSwatchH);
        lay->addWidget(swatch);

        auto* actionRow = new QHBoxLayout;
        actionRow->setContentsMargins(10, 0, 10, 0);
        actionRow->setSpacing(6);

        auto* modeTag = new QLabel(preview.isDark ? tr("Dark") : tr("Light"), card);
        modeTag->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        modeTag->setStyleSheet(
            QStringLiteral("color: %1; background: transparent; font-size: 10px; font-weight: 600;").arg(m_tokens.textMuted.name()));
        actionRow->addWidget(modeTag);

        actionRow->addStretch(1);

        auto* editBtn = new IconActionBtn(FaustIcons::Icon::Edit, tr("Edit %1").arg(preview.name), false, [this, preview] {
            openCreateThemeDialog(&preview);
        }, card);
        editBtn->setTokens(m_tokens);
        actionRow->addWidget(editBtn);

        const QString id = preview.id;
        const QString name = preview.name;
        auto* deleteBtn = new IconActionBtn(FaustIcons::Icon::Trash, tr("Delete %1").arg(name), true, [this, id, name] {
            confirmDeleteCustomTheme(id, name);
        }, card);
        deleteBtn->setTokens(m_tokens);
        actionRow->addWidget(deleteBtn);

        lay->addLayout(actionRow);

        connect(card, &HoverGlowCard::clicked, this, [this, id, name] {
            APPLICATION->settings()->set("ApplicationTheme", id);
            APPLICATION->settings()->set("UiBackgroundImage", QString());
            APPLICATION->themeManager()->setApplicationTheme(id);
            FaustAudio::play(FaustAudio::Sound::ThemeSwitch);
            ToastNotification::showMessage(window(), tr("Theme: %1").arg(name), ToastKind::Info, 2200);
        });

        m_customGrid->addWidget(card, i / cols, i % cols);
    }
}

void ThemeStudioPage::rebuildDynamicControls()
{
    auto* settings = APPLICATION->settings();

    // Accent 1 swatches
    {
        auto* lay = static_cast<QHBoxLayout*>(m_accent1Row->layout());
        clearLayout(lay);
        const QString cur = settings->get("UiAccentOverride").toString();
        for (const char* hex : kVibrantSwatches) {
            const QColor col{ QLatin1String(hex) };
            const bool active = (!cur.isEmpty() && QColor(cur).name().compare(col.name(), Qt::CaseInsensitive) == 0);
            lay->addWidget(new ColorDotBtn(col, active, [this, col] {
                APPLICATION->settings()->set("UiAccentOverride", col.name());
                commitOverrides();
            }, m_accent1Row));
        }
        lay->addWidget(new StudioPill(tr("Custom"), false, [this] { pickCustomAccent(false); }, m_accent1Row));
        lay->addWidget(new StudioPill(tr("Default"), cur.isEmpty(), [this] {
            APPLICATION->settings()->set("UiAccentOverride", QString());
            commitOverrides();
        }, m_accent1Row));
        lay->addStretch(1);
    }

    // Accent 2 swatches
    {
        auto* lay = static_cast<QHBoxLayout*>(m_accent2Row->layout());
        clearLayout(lay);
        const QString cur = settings->get("UiAccent2Override").toString();
        for (const char* hex : kVibrantSwatches) {
            const QColor col{ QLatin1String(hex) };
            const bool active = (!cur.isEmpty() && QColor(cur).name().compare(col.name(), Qt::CaseInsensitive) == 0);
            lay->addWidget(new ColorDotBtn(col, active, [this, col] {
                APPLICATION->settings()->set("UiAccent2Override", col.name());
                commitOverrides();
            }, m_accent2Row));
        }
        lay->addWidget(new StudioPill(tr("Custom"), false, [this] { pickCustomAccent(true); }, m_accent2Row));
        lay->addWidget(new StudioPill(tr("Default"), cur.isEmpty(), [this] {
            APPLICATION->settings()->set("UiAccent2Override", QString());
            commitOverrides();
        }, m_accent2Row));
        lay->addStretch(1);
    }

    // Effect mode pills
    {
        auto* lay = static_cast<QHBoxLayout*>(m_effectRow->layout());
        clearLayout(lay);
        const QString cur = settings->get("UiEffectMode").toString().toLower();
        struct FxItem { const char* id; const char* label; };
        constexpr std::array<FxItem, 9> items = {{
            { "auto", "Auto" }, { "aurora", "Aurora" }, { "voxels", "Voxels" }, { "embers", "Embers" },
            { "starfield", "Starfield" }, { "frost", "Frost" }, { "cyber_grid", "Cyber Grid" },
            { "new_year", "New Year" }, { "none", "None" }
        }};
        for (const auto& item : items) {
            const QString id = QString::fromLatin1(item.id);
            const bool active = (cur == id || (cur.isEmpty() && id == QStringLiteral("auto")));
            lay->addWidget(new StudioPill(tr(item.label), active, [this, id] {
                APPLICATION->settings()->set("UiEffectMode", id);
                commitOverrides();
            }, m_effectRow));
        }
        lay->addStretch(1);
    }

    // Play button style
    {
        auto* lay = static_cast<QHBoxLayout*>(m_playStyleRow->layout());
        clearLayout(lay);
        const QString cur = settings->get("UiPlayButtonStyle").toString().toLower();
        struct PbItem { const char* id; const char* label; };
        constexpr std::array<PbItem, 3> items = {{
            { "gradient", "Gradient" }, { "solid", "Solid Glow" }, { "outline_glow", "Glass Rim" }
        }};
        for (const auto& item : items) {
            const QString id = QString::fromLatin1(item.id);
            const bool active = (cur == id || (cur.isEmpty() && id == QStringLiteral("gradient")));
            lay->addWidget(new StudioPill(tr(item.label), active, [this, id] {
                APPLICATION->settings()->set("UiPlayButtonStyle", id);
                commitOverrides();
            }, m_playStyleRow));
        }
        lay->addStretch(1);
    }

    // Animation speed
    {
        auto* lay = static_cast<QHBoxLayout*>(m_speedRow->layout());
        clearLayout(lay);
        const double cur = settings->get("UiAnimationSpeed").toDouble();
        constexpr std::array<std::pair<double, const char*>, 5> speeds = {{
            { 0.0, "Off" }, { 0.5, "0.5x" }, { 1.0, "1.0x" }, { 1.5, "1.5x" }, { 2.0, "2.0x" }
        }};
        for (const auto& s : speeds) {
            const bool active = qAbs(cur - s.first) < 0.05;
            lay->addWidget(new StudioPill(QString::fromLatin1(s.second), active, [this, val = s.first] {
                APPLICATION->settings()->set("UiAnimationSpeed", val);
                commitOverrides();
            }, m_speedRow));
        }
        lay->addStretch(1);
    }

    // Density
    {
        auto* lay = static_cast<QHBoxLayout*>(m_densityRow->layout());
        clearLayout(lay);
        const QString cur = settings->get("UiDensity").toString().toLower();
        struct DItem { const char* id; const char* label; };
        constexpr std::array<DItem, 3> items = {{
            { "compact", "Compact" }, { "cozy", "Cozy" }, { "spacious", "Spacious" }
        }};
        for (const auto& item : items) {
            const QString id = QString::fromLatin1(item.id);
            const bool active = (cur == id || (cur.isEmpty() && id == QStringLiteral("cozy")));
            lay->addWidget(new StudioPill(tr(item.label), active, [this, id] {
                APPLICATION->settings()->set("UiDensity", id);
                commitOverrides();
            }, m_densityRow));
        }
        lay->addStretch(1);
    }
}

void ThemeStudioPage::openCreateThemeDialog(const DesignTokens* editTokens)
{
    const bool isEditing = (editTokens != nullptr);
    const DesignTokens seed = isEditing ? *editTokens : m_tokens;

    CreateThemeDialog dlg(m_tokens, seed, isEditing, window());
    if (dlg.exec() != QDialog::Accepted) {
        return;
    }

    const DesignTokens result = dlg.tokens();
    QString savedId;
    QString err;
    if (!APPLICATION->themeManager()->saveCustomTheme(result, &savedId, &err)) {
        ToastNotification::showMessage(window(), err.isEmpty() ? tr("Failed to save custom theme") : err, ToastKind::Error, 3200);
        return;
    }

    auto* s = APPLICATION->settings();
    s->set("ApplicationTheme", savedId);
    s->set("UiAccentOverride", QString());
    s->set("UiAccent2Override", QString());
    s->set("UiEffectMode", QStringLiteral("auto"));
    s->set("UiEffectIntensity", result.effectIntensity);
    s->set("UiPlayButtonStyle", DesignTokens::playButtonStyleToString(result.playButtonStyle));
    s->set("UiBackgroundImage", QString());
    s->set("UiBackgroundDim", result.backgroundDim);
    s->set("UiCornerRadius", result.baseRadius);
    APPLICATION->themeManager()->setApplicationTheme(savedId);

    rebuildCustomThemeGrid();
    ToastNotification::showMessage(window(),
                                   isEditing ? tr("Updated theme: %1").arg(result.name) : tr("Created theme: %1").arg(result.name),
                                   ToastKind::Success, 2600);
}

void ThemeStudioPage::confirmDeleteCustomTheme(const QString& themeId, const QString& themeName)
{
    const auto reply = QMessageBox::question(
        window(),
        tr("Delete Custom Theme"),
        tr("Delete '%1'?\n\nThis removes the saved JSON theme file from disk.").arg(themeName),
        QMessageBox::Yes | QMessageBox::No,
        QMessageBox::No);
    if (reply != QMessageBox::Yes) {
        return;
    }

    QString err;
    if (!APPLICATION->themeManager()->deleteCustomTheme(themeId, &err)) {
        ToastNotification::showMessage(window(), err.isEmpty() ? tr("Failed to delete theme") : err, ToastKind::Error, 3200);
        return;
    }

    rebuildThemeGrid();
    rebuildCustomThemeGrid();
    ToastNotification::showMessage(window(), tr("Deleted theme: %1").arg(themeName), ToastKind::Info, 2400);
}

void ThemeStudioPage::commitOverrides()
{
    APPLICATION->themeManager()->applyCustomizationOverrides();
}

void ThemeStudioPage::pickCustomAccent(bool secondary)
{
    const QColor initial = secondary ? m_tokens.accent2 : m_tokens.accent;
    const QColor picked = QColorDialog::getColor(initial, this, secondary ? tr("Pick Secondary Accent") : tr("Pick Primary Accent"));
    if (picked.isValid()) {
        APPLICATION->settings()->set(secondary ? "UiAccent2Override" : "UiAccentOverride", picked.name());
        commitOverrides();
    }
}

void ThemeStudioPage::pickWallpaper()
{
    const QString path = QFileDialog::getOpenFileName(this, tr("Choose Wallpaper Image"), QString(),
                                                      tr("Images (*.png *.jpg *.jpeg *.webp *.bmp)"));
    if (!path.isEmpty()) {
        APPLICATION->settings()->set("UiBackgroundImage", path);
        commitOverrides();
    }
}

void ThemeStudioPage::clearWallpaper()
{
    const DesignTokens base = APPLICATION->themeManager()->baseTokensForTheme(m_tokens.id);
    APPLICATION->settings()->set("UiBackgroundImage", QString());
    commitOverrides();
    if (!base.backgroundImagePath.isEmpty()) {
        ToastNotification::showMessage(window(), tr("Global wallpaper cleared (showing theme wallpaper)"), ToastKind::Info, 2600);
    }
}

void ThemeStudioPage::importJsonTheme()
{
    const QString path = QFileDialog::getOpenFileName(this, tr("Import Theme JSON"), QString(), tr("Theme JSON (*.json)"));
    if (path.isEmpty()) {
        return;
    }
    QString id;
    QString err;
    if (APPLICATION->themeManager()->importThemeJson(path, &id, &err)) {
        APPLICATION->settings()->set("ApplicationTheme", id);
        APPLICATION->settings()->set("UiBackgroundImage", QString());
        APPLICATION->themeManager()->setApplicationTheme(id);
        rebuildCustomThemeGrid();
        ToastNotification::showMessage(window(), tr("Imported theme: %1").arg(id), ToastKind::Success, 2600);
    } else {
        ToastNotification::showMessage(window(), err.isEmpty() ? tr("Failed to import theme") : err, ToastKind::Error, 3200);
    }
}

void ThemeStudioPage::exportJsonTheme()
{
    const QString path = QFileDialog::getSaveFileName(this, tr("Export Theme JSON"), m_tokens.id + QStringLiteral(".json"),
                                                      tr("Theme JSON (*.json)"));
    if (path.isEmpty()) {
        return;
    }
    QString err;
    if (APPLICATION->themeManager()->exportThemeJson(m_tokens.id, path, &err)) {
        ToastNotification::showMessage(window(), tr("Exported theme JSON"), ToastKind::Success, 2400);
    } else {
        ToastNotification::showMessage(window(), err.isEmpty() ? tr("Failed to export theme") : err, ToastKind::Error, 3200);
    }
}

void ThemeStudioPage::resetCustomizations()
{
    auto* s = APPLICATION->settings();
    s->set("UiAccentOverride", QString());
    s->set("UiAccent2Override", QString());
    s->set("UiEffectMode", QStringLiteral("auto"));
    s->set("UiEffectIntensity", 75);
    s->set("UiPlayButtonStyle", QStringLiteral("gradient"));
    s->set("UiBackgroundImage", QString());
    s->set("UiBackgroundDim", 45);
    s->set("UiCornerRadius", 12);
    s->set("UiAnimationSpeed", 1.0);
    s->set("UiReducedMotion", false);
    s->set("UiThemeCrossfade", true);
    s->set("UiDensity", QStringLiteral("cozy"));
    s->set("UiFontFamily", QString());
    s->set("UiFontSize", 0);
    s->set("UiShowKeycaps", true);
    commitOverrides();
    ToastNotification::showMessage(window(), tr("Customizations reset"), ToastKind::Info, 2200);
}
