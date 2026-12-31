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
#include <QFileDialog>
#include <QFileInfo>
#include <QFontComboBox>
#include <QFontMetrics>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QRadialGradient>
#include <QScrollArea>
#include <QSlider>
#include <QSpinBox>
#include <QVBoxLayout>
#include <algorithm>
#include <array>
#include <functional>

#include "Application.h"
#include "settings/SettingsObject.h"
#include "ui/shell/TransparentScrollArea.h"
#include "ui/motion/HoverGlowCard.h"
#include "ui/motion/ToastNotification.h"
#include "ui/themes/BuiltinThemes.h"
#include "ui/themes/FaustIcons.h"
#include "ui/themes/ThemeManager.h"

namespace {

constexpr int kSwatchW = 224;
constexpr int kSwatchH = 128;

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

class StudioPill : public QWidget {
   public:
    StudioPill(const QString& text, bool active, std::function<void()> onClick, QWidget* parent = nullptr, FaustIcons::Icon icon = FaustIcons::Icon::Check, bool showIcon = false)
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
            p.setBrush(m_hov ? m_tokens.surfaceHover : withAlpha(m_tokens.raisedBg, 155));
            p.setPen(QPen(m_hov ? m_tokens.borderGlow : m_tokens.borderSubtle, 1.0));
        }
        p.drawRoundedRect(r, 10.0, 10.0);

        const QColor fg = m_active ? m_tokens.accentText : (m_hov ? m_tokens.textPrimary : m_tokens.textSecondary);
        int tx = 13;
        if (m_showIcon) {
            FaustIcons::render(&p, QRectF(12.0, (height() - 14.0) * 0.5, 14.0, 14.0), m_icon, fg, 1.8);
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
    ThemeSwatchCanvas(const DesignTokens& preview, bool active, QWidget* parent = nullptr)
        : QWidget(parent), m_preview(preview), m_active(active)
    {
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
    }
   protected:
    void paintEvent(QPaintEvent* /*event*/) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);

        const QRectF full = QRectF(rect()).adjusted(4.0, 4.0, -4.0, -4.0);
        const QRectF stage(full.left(), full.top(), full.width(), full.height() - 34.0);
        const qreal sr = 12.0;

        // Clip miniature theme preview backdrop
        p.save();
        QPainterPath clip;
        clip.addRoundedRect(stage, sr, sr);
        p.setClipPath(clip);

        QLinearGradient bgGrad(stage.topLeft(), stage.bottomRight());
        bgGrad.setColorAt(0.0, m_preview.bgDeep);
        bgGrad.setColorAt(1.0, m_preview.bgMid);
        p.fillRect(stage, bgGrad);

        QRadialGradient orb1(QPointF(stage.left() + stage.width() * 0.25, stage.top() + stage.height() * 0.28), stage.width() * 0.55);
        orb1.setColorAt(0.0, withAlpha(m_preview.bgGlow1, m_preview.isDark ? 125 : 95));
        orb1.setColorAt(1.0, Qt::transparent);
        p.fillRect(stage, orb1);

        QRadialGradient orb2(QPointF(stage.right() - stage.width() * 0.18, stage.bottom() - stage.height() * 0.15), stage.width() * 0.5);
        orb2.setColorAt(0.0, withAlpha(m_preview.bgGlow2, m_preview.isDark ? 115 : 85));
        orb2.setColorAt(1.0, Qt::transparent);
        p.fillRect(stage, orb2);

        // Mini left nav rail
        p.fillRect(QRectF(stage.left(), stage.top(), 24.0, stage.height()), m_preview.surfaceGlass);
        p.setBrush(m_preview.accent);
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(QRectF(stage.left() + 6.0, stage.top() + 18.0, 12.0, 12.0), 4.0, 4.0);

        // Mini frosted card
        const QRectF miniCard(stage.left() + 34.0, stage.top() + 14.0, stage.width() - 46.0, stage.height() - 28.0);
        p.setBrush(m_preview.surfaceGlass);
        p.setPen(QPen(m_preview.borderSubtle, 1.0));
        p.drawRoundedRect(miniCard, 8.0, 8.0);

        // Mini text bars
        p.setPen(Qt::NoPen);
        p.setBrush(withAlpha(m_preview.textPrimary, 210));
        p.drawRoundedRect(QRectF(miniCard.left() + 10.0, miniCard.top() + 12.0, 68.0, 7.0), 3.5, 3.5);
        p.setBrush(withAlpha(m_preview.textSecondary, 140));
        p.drawRoundedRect(QRectF(miniCard.left() + 10.0, miniCard.top() + 25.0, 44.0, 5.0), 2.5, 2.5);

        // Mini gradient PLAY pill
        const QRectF miniPlay(miniCard.right() - 62.0, miniCard.bottom() - 24.0, 52.0, 16.0);
        QLinearGradient pg(miniPlay.topLeft(), miniPlay.bottomRight());
        pg.setColorAt(0.0, m_preview.accent);
        pg.setColorAt(1.0, m_preview.accent2);
        p.setBrush(pg);
        p.drawRoundedRect(miniPlay, 8.0, 8.0);
        p.setPen(m_preview.accentText);
        QFont pf = font();
        pf.setPixelSize(8);
        pf.setWeight(QFont::Bold);
        p.setFont(pf);
        p.drawText(miniPlay, Qt::AlignCenter, QStringLiteral("PLAY"));

        p.restore();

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
        p.drawText(QRectF(full.left() + 6.0, stage.bottom() + 6.0, full.width() - 78.0, 22.0),
                   Qt::AlignLeft | Qt::AlignVCenter, m_preview.name);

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
    bool m_active;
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

    // 12 Theme Swatch Grid
    auto* themeSection = new StudioSectionPanel(tr("Flagship Themes"), FaustIcons::Icon::Palette, m_content);
    m_sectionPanels.append(themeSection);
    m_themeGrid = new QGridLayout;
    m_themeGrid->setHorizontalSpacing(12);
    m_themeGrid->setVerticalSpacing(12);
    m_themeGrid->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    themeSection->bodyLayout()->addLayout(m_themeGrid);
    contentLay->addWidget(themeSection);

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

    m_updating = false;

    rebuildThemeGrid();
    rebuildDynamicControls();
}

void ThemeStudioPage::rebuildThemeGrid()
{
    clearLayout(m_themeGrid);
    const auto themes = BuiltinThemes::all();
    const int cols = themeColumns();
    m_lastThemeCols = cols;

    const QString activeId = APPLICATION->settings()->get("ApplicationTheme").toString();

    for (int i = 0; i < themes.size(); ++i) {
        const DesignTokens& preview = themes[i];
        const bool isActive = (preview.id == activeId || preview.id == m_tokens.id);

        auto* card = new HoverGlowCard(m_content);
        card->setFixedSize(kSwatchW, kSwatchH);
        card->setSelected(isActive);
        card->setAccentOverride(preview.accent, preview.accent2);
        card->applyDesignTokens(m_tokens);

        auto* lay = new QVBoxLayout(card);
        lay->setContentsMargins(0, 0, 0, 0);
        lay->addWidget(new ThemeSwatchCanvas(preview, isActive, card));

        const QString id = preview.id;
        const QString name = preview.name;
        connect(card, &HoverGlowCard::clicked, this, [this, id, name] {
            APPLICATION->settings()->set("ApplicationTheme", id);
            APPLICATION->themeManager()->setApplicationTheme(id);
            ToastNotification::showMessage(window(), tr("Theme: %1").arg(name), ToastKind::Info, 2200);
        });

        m_themeGrid->addWidget(card, i / cols, i % cols);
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
        constexpr std::array<FxItem, 8> items = {{
            { "auto", "Auto" }, { "aurora", "Aurora" }, { "voxels", "Voxels" }, { "embers", "Embers" },
            { "starfield", "Starfield" }, { "frost", "Frost" }, { "cyber_grid", "Cyber Grid" }, { "none", "None" }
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
    APPLICATION->settings()->set("UiBackgroundImage", QString());
    commitOverrides();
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
        APPLICATION->themeManager()->setApplicationTheme(id);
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
