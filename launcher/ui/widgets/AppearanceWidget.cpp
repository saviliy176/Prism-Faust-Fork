// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Prism Launcher - Minecraft Launcher
 *  Copyright (C) 2025 TheKodeToad <TheKodeToad@proton.me>
 *  Copyright (C) 2022 Tayou <git@tayou.org>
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

#include "AppearanceWidget.h"
#include "ui_AppearanceWidget.h"

#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDate>
#include <QFileDialog>
#include <QFontComboBox>
#include <QFontMetrics>
#include <QGraphicsOpacityEffect>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QSlider>
#include <QSpinBox>
#include <QTextCursor>
#include <QVBoxLayout>
#include <array>
#include <utility>

#include "Application.h"
#include "BuildConfig.h"
#include "DesktopServices.h"
#include "settings/SettingsObject.h"
#include "ui/themes/DesignTokens.h"
#include "ui/themes/ITheme.h"
#include "ui/themes/ThemeManager.h"

namespace {

struct AccentPreset {
    const char* name;
    const char* hex;
};

// Curated calm accents from DESIGN_SPEC.md Section 4.1
constexpr std::array<AccentPreset, 8> kAccentPresets{ {
    { "Brass amber", "#D49A4A" },
    { "Terracotta", "#C26142" },
    { "Cobalt slate", "#4A8AC2" },
    { "Sage moss", "#74A882" },
    { "Copper", "#C97E49" },
    { "Steel teal", "#5B9AA8" },
    { "Dusty rose", "#C47982" },
    { "Warm sand", "#B8A378" },
} };

QRectF insetRect(const QRectF& r, qreal d)
{
    return r.adjusted(d, d, -d, -d);
}

void drawKeycap(QPainter& p, const QPointF& topLeft, const QString& text, const DesignTokens& t, const QFont& baseFont, qreal* outWidth = nullptr)
{
    QFont kf = baseFont;
    if (!t.monoFontFamily.isEmpty()) {
        kf.setFamily(t.monoFontFamily);
    }
    kf.setPointSize(qMax(8, baseFont.pointSize() - 2));
    kf.setWeight(QFont::Medium);
    kf.setItalic(false);

    const QFontMetrics fm(kf);
    const qreal w = fm.horizontalAdvance(text) + 12.0;
    const qreal h = 20.0;
    const QRectF rect(topLeft.x(), topLeft.y(), w, h);
    const qreal rad = qMin(t.controlRadius(), 6);

    p.setPen(QPen(t.hairlineStrong, 1.0));
    p.setBrush(t.raisedBg);
    p.drawRoundedRect(insetRect(rect, 0.5), rad, rad);

    p.setFont(kf);
    p.setPen(t.textMuted);
    p.drawText(rect, Qt::AlignCenter, text);

    if (outWidth) {
        *outWidth = w;
    }
}

}  // namespace

// Flat matte theme swatch card painted with exact theme palette roles
class ThemeSwatchCard : public QPushButton {
    Q_OBJECT
   public:
    explicit ThemeSwatchCard(DesignTokens tokens, QWidget* parent = nullptr)
        : QPushButton(parent), m_tokens(std::move(tokens))
    {
        setCheckable(true);
        setAttribute(Qt::WA_Hover, true);
        setCursor(Qt::PointingHandCursor);
        setMinimumSize(112, 60);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        setFixedHeight(60);
        setToolTip(m_tokens.description);
    }

    QString themeId() const { return m_tokens.id; }

   protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);

        const DesignTokens& active = DesignTokens::current();
        const qreal rad = qBound(0, active.controlRadius(), 10);
        const QRectF outer = insetRect(rect(), 1.0);

        // Card outer border (accent when selected, hairlineStrong on hover)
        const bool selected = isChecked();
        const bool hovered = underMouse();
        p.setPen(QPen(selected ? active.accent : (hovered ? active.hairlineStrong : active.hairline), selected ? 2.0 : 1.0));
        p.setBrush(m_tokens.canvasBg);
        p.drawRoundedRect(outer, rad, rad);

        // Inner preview geometry clipped smoothly inside frame
        const QRectF inner = outer.adjusted(1.5, 1.5, -1.5, -1.5);
        QPainterPath clip;
        clip.addRoundedRect(inner, qMax(0.0, rad - 1.0), qMax(0.0, rad - 1.0));
        p.save();
        p.setClipPath(clip);

        // Mini sidebar rail on left
        const QRectF sidebar(inner.left(), inner.top(), 22.0, inner.height());
        p.fillRect(sidebar, m_tokens.sidebarBg);
        p.setPen(QPen(m_tokens.hairline, 1.0));
        p.drawLine(QPointF(sidebar.right(), sidebar.top()), QPointF(sidebar.right(), sidebar.bottom()));

        // Mini sidebar active bar + accent dot
        p.fillRect(QRectF(sidebar.left() + 4.0, sidebar.top() + 8.0, 2.0, 12.0), m_tokens.accent);
        p.fillRect(QRectF(sidebar.left() + 8.0, sidebar.top() + 10.0, 10.0, 4.0), m_tokens.textMuted);
        p.fillRect(QRectF(sidebar.left() + 8.0, sidebar.top() + 18.0, 8.0, 4.0), m_tokens.hairlineStrong);

        // Mini card block inside canvas
        const QRectF card(sidebar.right() + 6.0, inner.top() + 6.0, inner.width() - sidebar.width() - 12.0, 22.0);
        p.setPen(QPen(m_tokens.hairline, 1.0));
        p.setBrush(m_tokens.cardBg);
        p.drawRoundedRect(card, qMax(0.0, qMin(rad, 4.0)), qMax(0.0, qMin(rad, 4.0)));

        // Mini accent pill dot + bottom state line inside mini card
        p.setPen(Qt::NoPen);
        p.setBrush(m_tokens.accent);
        p.drawEllipse(QPointF(card.left() + 8.0, card.center().y()), 3.0, 3.0);
        p.setBrush(m_tokens.textPrimary);
        p.drawRoundedRect(QRectF(card.left() + 16.0, card.center().y() - 2.0, qMin(36.0, card.width() - 24.0), 4.0), 1.0, 1.0);
        p.fillRect(QRectF(card.left() + 1.0, card.bottom() - 2.0, (card.width() - 2.0) * 0.55, 2.0), m_tokens.accent);

        // Theme display name along bottom row
        QFont f = font();
        f.setPointSize(qMax(8, f.pointSize() - 1));
        f.setWeight(selected ? QFont::DemiBold : QFont::Medium);
        f.setItalic(false);
        p.setFont(f);
        p.setPen(m_tokens.textPrimary);

        const QRectF labelRect(sidebar.right() + 8.0, inner.bottom() - 22.0, inner.width() - sidebar.width() - 12.0, 18.0);
        const QFontMetrics fm(f);
        const QString elided = fm.elidedText(m_tokens.name, Qt::ElideRight, static_cast<int>(labelRect.width()));
        p.drawText(labelRect, Qt::AlignLeft | Qt::AlignVCenter, elided);

        p.restore();
    }

   private:
    DesignTokens m_tokens;
};

// Live embedded workshop shelf preview updated instantaneously on every tweak
class WorkshopPreviewWidget : public QWidget {
    Q_OBJECT
   public:
    explicit WorkshopPreviewWidget(QWidget* parent = nullptr) : QWidget(parent)
    {
        setMinimumHeight(148);
        setFixedHeight(160);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }

    void refresh() { update(); }

   protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);

        const DesignTokens& t = DesignTokens::current();
        const int rPanel = qMin(t.panelRadius(), 18);
        const int rCard = qMin(t.cardRadius(), 14);
        const int rCtrl = qMin(t.controlRadius(), 12);
        const QRectF outer = insetRect(rect(), 0.5);

        // Outer workshop window canvas
        p.setPen(QPen(t.hairline, 1.0));
        p.setBrush(t.canvasBg);
        p.drawRoundedRect(outer, rPanel, rPanel);

        // Clip interior to panel radius
        QPainterPath clip;
        clip.addRoundedRect(outer.adjusted(0.5, 0.5, -0.5, -0.5), qMax(0, rPanel - 1), qMax(0, rPanel - 1));
        p.save();
        p.setClipPath(clip);

        // Left sidebar rail
        const qreal sbW = 96.0;
        const QRectF sidebar(outer.left(), outer.top(), sbW, outer.height());
        p.fillRect(sidebar, t.sidebarBg);
        p.setPen(QPen(t.hairline, 1.0));
        p.drawLine(QPointF(sidebar.right(), sidebar.top()), QPointF(sidebar.right(), sidebar.bottom()));

        QFont uiFont = font();
        uiFont.setItalic(false);
        const int basePt = qMax(9, uiFont.pointSize());

        // Sidebar brand title + mock nav items
        QFont navFont = uiFont;
        navFont.setPointSize(basePt - 1);
        navFont.setWeight(QFont::Medium);
        p.setFont(navFont);
        p.setPen(t.textPrimary);
        p.drawText(QRectF(12.0, 12.0, sbW - 20.0, 20.0), Qt::AlignLeft | Qt::AlignVCenter, QStringLiteral("Instances"));

        // Selected nav row with optional 2px accent bar
        const QRectF activeRow(8.0, 40.0, sbW - 16.0, 24.0);
        p.setPen(Qt::NoPen);
        p.setBrush(t.selectedBg);
        p.drawRoundedRect(activeRow, qMin(rCtrl, 6), qMin(rCtrl, 6));
        if (t.accentBar) {
            p.setBrush(t.accent);
            p.drawRect(QRectF(activeRow.left(), activeRow.top() + 4.0, 2.0, activeRow.height() - 8.0));
        }
        p.setPen(t.textPrimary);
        p.drawText(activeRow.adjusted(10.0, 0.0, -4.0, 0.0), Qt::AlignLeft | Qt::AlignVCenter, QStringLiteral("All packs"));

        navFont.setWeight(QFont::Normal);
        p.setFont(navFont);
        p.setPen(t.textSecondary);
        p.drawText(QRectF(18.0, 68.0, sbW - 24.0, 24.0), Qt::AlignLeft | Qt::AlignVCenter, QStringLiteral("Survival"));
        p.setPen(t.textMuted);
        p.drawText(QRectF(18.0, 96.0, sbW - 24.0, 24.0), Qt::AlignLeft | Qt::AlignVCenter, QStringLiteral("Modded"));

        // Workspace area
        const qreal pad = t.padMd();
        const QRectF work(sidebar.right() + pad, outer.top() + pad, outer.width() - sbW - pad * 2.0, outer.height() - pad * 2.0);
        const qreal cardsAreaH = work.height() - 36.0;

        auto drawBadgeIcon = [&](const QRectF& box, const QColor& bg, const QColor& mark) {
            p.setPen(QPen(t.hairline, 1.0));
            p.setBrush(bg);
            const qreal ir = qMin(rCtrl, 6);
            p.drawRoundedRect(box, ir, ir);
            p.setPen(Qt::NoPen);
            p.setBrush(mark);
            const qreal m = box.width() * 0.28;
            p.drawRoundedRect(box.adjusted(m, m, -m, -m), 2.0, 2.0);
        };

        auto drawCardLine = [&](const QRectF& card, const QColor& color, qreal frac) {
            const qreal insetX = qMax(0.0, qMin<qreal>(rCard, 6.0));
            const QRectF track(card.left() + insetX, card.bottom() - 3.0, qMax(8.0, card.width() - insetX * 2.0), 2.0);
            p.setPen(Qt::NoPen);
            p.setBrush(t.hairline);
            p.drawRect(track);
            if (frac > 0.0) {
                p.setBrush(color);
                p.drawRect(QRectF(track.left(), track.top(), track.width() * frac, track.height()));
            }
        };

        if (t.cardMode == InstanceCardMode::List) {
            const qreal rowH = 38.0;
            const qreal gap = 8.0;
            for (int i = 0; i < 2; ++i) {
                const bool sel = (i == 0);
                const QRectF row(work.left(), work.top() + i * (rowH + gap), work.width(), rowH);
                p.setPen(QPen(sel ? t.hairlineStrong : t.hairline, 1.0));
                p.setBrush(sel ? t.selectedBg : t.cardBg);
                p.drawRoundedRect(row, rCard, rCard);
                if (sel && t.accentBar) {
                    p.setPen(Qt::NoPen);
                    p.setBrush(t.accent);
                    p.drawRect(QRectF(row.left() + 1.0, row.top() + 8.0, 2.0, row.height() - 16.0));
                }

                drawBadgeIcon(QRectF(row.left() + 10.0, row.top() + 7.0, 24.0, 24.0), sel ? t.accentSoft : t.raisedBg,
                              sel ? t.accent : t.textSecondary);

                QFont titleF = uiFont;
                titleF.setPointSize(basePt - 1);
                titleF.setWeight(QFont::Medium);
                p.setFont(titleF);
                p.setPen(t.textPrimary);
                p.drawText(QRectF(row.left() + 44.0, row.top() + 2.0, 160.0, row.height() - 4.0), Qt::AlignLeft | Qt::AlignVCenter,
                           sel ? QStringLiteral("Create: Astral") : QStringLiteral("Vanilla 1.21.4"));

                QFont metaF = uiFont;
                metaF.setPointSize(qMax(8, basePt - 2));
                metaF.setWeight(QFont::Normal);
                p.setFont(metaF);
                p.setPen(t.textMuted);
                p.drawText(QRectF(row.right() - 120.0, row.top(), 92.0, row.height()), Qt::AlignRight | Qt::AlignVCenter,
                           sel ? QStringLiteral("Running  42h") : QStringLiteral("18h"));

                p.setPen(Qt::NoPen);
                p.setBrush(sel ? t.positive : t.textMuted);
                p.drawEllipse(QPointF(row.right() - 16.0, row.center().y()), 3.0, 3.0);
            }
        } else {
            const qreal gap = 12.0;
            const bool compact = (t.cardMode == InstanceCardMode::CompactGrid);
            const qreal cardW = qMin(compact ? 148.0 : 192.0, (work.width() - gap) * 0.5);
            const qreal cardH = qMin(cardsAreaH, 92.0);

            for (int i = 0; i < 2; ++i) {
                const bool sel = (i == 0);
                const QRectF card(work.left() + i * (cardW + gap), work.top(), cardW, cardH);
                p.setPen(QPen(sel ? (t.accentBar ? t.accent : t.hairlineStrong) : t.hairline, 1.0));
                p.setBrush(sel ? t.selectedBg : t.cardBg);
                p.drawRoundedRect(card, rCard, rCard);

                drawBadgeIcon(QRectF(card.left() + 12.0, card.top() + 12.0, 32.0, 32.0), sel ? t.accentSoft : t.raisedBg,
                              sel ? t.accent : t.info);

                // Status dot top-right
                p.setPen(Qt::NoPen);
                p.setBrush(sel ? t.positive : t.textMuted);
                p.drawEllipse(QPointF(card.right() - 12.0, card.top() + 16.0), 3.0, 3.0);

                QFont titleF = uiFont;
                titleF.setPointSize(basePt - 1);
                titleF.setWeight(QFont::Medium);
                p.setFont(titleF);
                p.setPen(t.textPrimary);
                const QRectF titleR(card.left() + 52.0, card.top() + 12.0, card.width() - 72.0, 20.0);
                p.drawText(titleR, Qt::AlignLeft | Qt::AlignVCenter,
                           QFontMetrics(titleF).elidedText(sel ? QStringLiteral("Create: Astral") : QStringLiteral("Vanilla 1.21.4"),
                                                           Qt::ElideRight, static_cast<int>(titleR.width())));

                QFont metaF = uiFont;
                metaF.setPointSize(qMax(8, basePt - 2));
                p.setFont(metaF);
                p.setPen(t.textSecondary);
                p.drawText(QRectF(card.left() + 52.0, card.top() + 30.0, card.width() - 60.0, 16.0), Qt::AlignLeft | Qt::AlignVCenter,
                           sel ? QStringLiteral("Fabric 1.20.1") : QStringLiteral("18h played"));

                p.setPen(t.textMuted);
                p.drawText(QRectF(card.left() + 12.0, card.bottom() - 28.0, card.width() - 24.0, 18.0), Qt::AlignLeft | Qt::AlignVCenter,
                           sel ? QStringLiteral("42h  Ready") : QStringLiteral("Idle"));

                drawCardLine(card, sel ? t.positive : t.accent, sel ? 0.72 : 0.0);
            }
        }

        // Bottom control preview strip (primary button + raised button + keycaps)
        const qreal barY = outer.bottom() - pad - 24.0;
        const QRectF launchBtn(work.left(), barY, 76.0, 24.0);
        p.setPen(Qt::NoPen);
        p.setBrush(t.accent);
        p.drawRoundedRect(launchBtn, rCtrl, rCtrl);

        QFont btnFont = uiFont;
        btnFont.setPointSize(basePt - 1);
        btnFont.setWeight(QFont::Medium);
        p.setFont(btnFont);
        p.setPen(t.accentText);
        p.drawText(launchBtn, Qt::AlignCenter, QStringLiteral("Launch"));

        const QRectF editBtn(launchBtn.right() + 8.0, barY, 64.0, 24.0);
        p.setPen(QPen(t.hairline, 1.0));
        p.setBrush(t.raisedBg);
        p.drawRoundedRect(insetRect(editBtn, 0.5), rCtrl, rCtrl);
        p.setPen(t.textPrimary);
        p.drawText(editBtn, Qt::AlignCenter, QStringLiteral("Edit"));

        if (t.showKeycaps && work.width() > 260.0) {
            qreal kw = 0.0;
            drawKeycap(p, QPointF(editBtn.right() + 16.0, barY + 2.0), QStringLiteral("Enter"), t, uiFont, &kw);
            drawKeycap(p, QPointF(editBtn.right() + 16.0 + kw + 8.0, barY + 2.0), QStringLiteral("Ctrl+F"), t, uiFont);
        }

        p.restore();
    }
};

AppearanceWidget::AppearanceWidget(bool themesOnly, QWidget* parent)
    : QWidget(parent), m_ui(new Ui::AppearanceWidget), m_themesOnly(themesOnly)
{
    m_ui->setupUi(this);

    buildCustomizationStudio();

    connect(m_ui->enableCatCheckBox, &QCheckBox::toggled, m_ui->catSettingsBox, &QWidget::setEnabled);

    m_ui->catPreview->setGraphicsEffect(new QGraphicsOpacityEffect(this));
    m_defaultFormat = QTextCharFormat(m_ui->consolePreview->currentCharFormat());

    if (themesOnly) {
        m_ui->catPackLabel->hide();
        m_ui->catPackComboBox->hide();
        m_ui->catPackFolder->hide();
        m_ui->settingsBox->hide();
        m_ui->consolePreview->hide();
        m_ui->catPreview->hide();
        m_ui->icon1->hide();
        m_ui->icon2->hide();
        m_ui->icon3->hide();
        m_ui->icon4->hide();
        m_ui->icon5->hide();
        m_ui->icon6->hide();
        m_ui->icon7->hide();
        m_ui->icon8->hide();
        m_ui->icon9->hide();
        m_ui->icon10->hide();
        m_ui->layoutMotionBox->hide();
        loadThemeSettings();
        loadCustomizationControls();
    } else {
        loadSettings();
        loadThemeSettings();
        loadCustomizationControls();
        updateConsolePreview();
        updateCatPreview();
    }

    connect(m_ui->fontSizeBox, &QSpinBox::valueChanged, this, &AppearanceWidget::updateConsolePreview);
    connect(m_ui->consoleFont, &QFontComboBox::currentFontChanged, this, &AppearanceWidget::updateConsolePreview);

    connect(m_ui->iconsComboBox, &QComboBox::currentIndexChanged, this, &AppearanceWidget::applyIconTheme);
    connect(m_ui->widgetStyleComboBox, &QComboBox::currentIndexChanged, this, &AppearanceWidget::applyWidgetTheme);
    connect(m_ui->catPackComboBox, &QComboBox::currentIndexChanged, this, &AppearanceWidget::applyCatTheme);
    connect(m_ui->catOpacitySlider, &QAbstractSlider::valueChanged, this, &AppearanceWidget::updateCatPreview);

    connect(m_ui->iconsFolder, &QPushButton::clicked, this,
            [] { DesktopServices::openPath(APPLICATION->themeManager()->getIconThemesFolder().path()); });
    connect(m_ui->widgetStyleFolder, &QPushButton::clicked, this,
            [] { DesktopServices::openPath(APPLICATION->themeManager()->getApplicationThemesFolder().path()); });
    connect(m_ui->catPackFolder, &QPushButton::clicked, this,
            [] { DesktopServices::openPath(APPLICATION->themeManager()->getCatPacksFolder().path()); });
    connect(m_ui->reloadThemesButton, &QPushButton::clicked, this, &AppearanceWidget::loadThemeSettings);
    connect(m_ui->importThemeButton, &QPushButton::clicked, this, &AppearanceWidget::importThemeFromDisk);
    connect(m_ui->exportThemeButton, &QPushButton::clicked, this, &AppearanceWidget::exportCurrentThemeToDisk);

    connect(APPLICATION->themeManager(), &ThemeManager::tokensChanged, this, [this](const DesignTokens&) {
        if (m_livePreview) {
            m_livePreview->refresh();
        }
        for (auto* card : m_swatchCards) {
            card->update();
        }
    });
}

AppearanceWidget::~AppearanceWidget()
{
    delete m_ui;
}

void AppearanceWidget::buildCustomizationStudio()
{
    // Live embedded workshop preview inside previewBox
    m_livePreview = new WorkshopPreviewWidget(m_ui->previewBox);
    m_ui->livePreviewContainerLayout->addWidget(m_livePreview);

    // Style & typography controls
    auto* customGrid = new QGridLayout();
    customGrid->setHorizontalSpacing(12);
    customGrid->setVerticalSpacing(12);
    customGrid->setColumnStretch(1, 1);

    // Row 0: Accent override
    auto* accentLabel = new QLabel(tr("Accent color"), m_ui->customizationBox);
    auto* accentRow = new QHBoxLayout();
    accentRow->setSpacing(8);

    for (const auto& preset : kAccentPresets) {
        auto* btn = new QPushButton(m_ui->customizationBox);
        const QString hex = QString::fromLatin1(preset.hex);
        btn->setProperty("accentHex", hex);
        btn->setCheckable(true);
        btn->setFixedSize(24, 24);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setToolTip(QString::fromUtf8(preset.name));
        btn->setStyleSheet(QStringLiteral(
                               "QPushButton { background-color: %1; border: 1px solid rgba(128,128,128,0.45); border-radius: 6px; padding: 0; }"
                               "QPushButton:checked { border: 2px solid palette(text); }")
                               .arg(hex));
        connect(btn, &QPushButton::clicked, this, [this, hex] {
            if (m_loadingControls) {
                return;
            }
            APPLICATION->settings()->set(QStringLiteral("UiAccentOverride"), hex);
            updateAccentControls(hex);
            applyLiveCustomization();
        });
        m_accentPresetButtons.append(btn);
        accentRow->addWidget(btn);
    }

    m_accentCustomButton = new QPushButton(tr("Custom"), m_ui->customizationBox);
    connect(m_accentCustomButton, &QPushButton::clicked, this, [this] {
        const QColor current = DesignTokens::current().accent;
        const QColor chosen = QColorDialog::getColor(current, this, tr("Choose accent color"));
        if (!chosen.isValid()) {
            return;
        }
        const QString hex = chosen.name(QColor::HexRgb).toUpper();
        APPLICATION->settings()->set(QStringLiteral("UiAccentOverride"), hex);
        updateAccentControls(hex);
        applyLiveCustomization();
    });
    accentRow->addWidget(m_accentCustomButton);

    m_accentResetButton = new QPushButton(tr("Theme default"), m_ui->customizationBox);
    connect(m_accentResetButton, &QPushButton::clicked, this, [this] {
        APPLICATION->settings()->set(QStringLiteral("UiAccentOverride"), QString());
        updateAccentControls(QString());
        applyLiveCustomization();
    });
    accentRow->addWidget(m_accentResetButton);

    m_accentReadoutLabel = new QLabel(m_ui->customizationBox);
    m_accentReadoutLabel->setProperty("faustText", QStringLiteral("muted"));
    accentRow->addWidget(m_accentReadoutLabel);
    accentRow->addStretch();

    customGrid->addWidget(accentLabel, 0, 0);
    customGrid->addLayout(accentRow, 0, 1);

    // Row 1: Density
    auto* densityLabel = new QLabel(tr("UI density"), m_ui->customizationBox);
    m_densityCombo = new QComboBox(m_ui->customizationBox);
    m_densityCombo->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    m_densityCombo->addItem(tr("Compact"), QStringLiteral("compact"));
    m_densityCombo->addItem(tr("Cozy"), QStringLiteral("cozy"));
    m_densityCombo->addItem(tr("Spacious"), QStringLiteral("spacious"));
    connect(m_densityCombo, &QComboBox::currentIndexChanged, this, [this] {
        if (m_loadingControls) {
            return;
        }
        APPLICATION->settings()->set(QStringLiteral("UiDensity"), m_densityCombo->currentData().toString());
        applyLiveCustomization();
    });
    customGrid->addWidget(densityLabel, 1, 0);
    customGrid->addWidget(m_densityCombo, 1, 1);

    // Row 2: Corner radius slider + quick presets
    auto* radiusLabel = new QLabel(tr("Corner radius"), m_ui->customizationBox);
    auto* radiusRow = new QHBoxLayout();
    radiusRow->setSpacing(8);

    m_radiusSlider = new QSlider(Qt::Horizontal, m_ui->customizationBox);
    m_radiusSlider->setRange(0, 14);
    m_radiusSlider->setMaximumWidth(200);
    m_radiusValueLabel = new QLabel(QStringLiteral("8 px"), m_ui->customizationBox);
    m_radiusValueLabel->setMinimumWidth(44);
    m_radiusValueLabel->setProperty("faustText", QStringLiteral("secondary"));

    connect(m_radiusSlider, &QSlider::valueChanged, this, [this](int value) {
        m_radiusValueLabel->setText(QStringLiteral("%1 px").arg(value));
        if (m_loadingControls) {
            return;
        }
        APPLICATION->settings()->set(QStringLiteral("UiCornerRadius"), value);
        applyLiveCustomization();
    });

    radiusRow->addWidget(m_radiusSlider);
    radiusRow->addWidget(m_radiusValueLabel);

    const std::array<std::pair<const char*, int>, 4> radiusPresets{ {
        { "Sharp", 0 },
        { "Crisp", 4 },
        { "Balanced", 8 },
        { "Soft", 12 },
    } };
    for (const auto& [label, val] : radiusPresets) {
        auto* pBtn = new QPushButton(tr(label), m_ui->customizationBox);
        pBtn->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
        connect(pBtn, &QPushButton::clicked, this, [this, val] { m_radiusSlider->setValue(val); });
        radiusRow->addWidget(pBtn);
    }
    radiusRow->addStretch();

    customGrid->addWidget(radiusLabel, 2, 0);
    customGrid->addLayout(radiusRow, 2, 1);

    // Row 3: UI font family & size
    auto* fontLabel = new QLabel(tr("Interface font"), m_ui->customizationBox);
    auto* fontRow = new QHBoxLayout();
    fontRow->setSpacing(8);

    m_uiFontCombo = new QFontComboBox(m_ui->customizationBox);
    m_uiFontCombo->setMaximumWidth(220);
    m_uiFontSizeSpin = new QSpinBox(m_ui->customizationBox);
    m_uiFontSizeSpin->setRange(0, 16);
    m_uiFontSizeSpin->setSpecialValueText(tr("Auto"));
    m_uiFontSizeSpin->setSuffix(tr(" pt"));
    m_uiFontSizeSpin->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);

    m_uiFontResetButton = new QPushButton(tr("System default"), m_ui->customizationBox);
    connect(m_uiFontResetButton, &QPushButton::clicked, this, [this] {
        m_loadingControls = true;
        APPLICATION->settings()->set(QStringLiteral("UiFontFamily"), QString());
        APPLICATION->settings()->set(QStringLiteral("UiFontSize"), 0);
        m_uiFontSizeSpin->setValue(0);
        m_uiFontCombo->setCurrentFont(QApplication::font());
        m_loadingControls = false;
        applyLiveCustomization();
    });

    connect(m_uiFontCombo, &QFontComboBox::currentFontChanged, this, [this](const QFont& f) {
        if (m_loadingControls) {
            return;
        }
        APPLICATION->settings()->set(QStringLiteral("UiFontFamily"), f.family());
        applyLiveCustomization();
    });
    connect(m_uiFontSizeSpin, &QSpinBox::valueChanged, this, [this](int val) {
        if (m_loadingControls) {
            return;
        }
        const int clamped = (val <= 0) ? 0 : qBound(9, val, 16);
        if (clamped != val) {
            m_loadingControls = true;
            m_uiFontSizeSpin->setValue(clamped);
            m_loadingControls = false;
        }
        APPLICATION->settings()->set(QStringLiteral("UiFontSize"), clamped);
        applyLiveCustomization();
    });

    fontRow->addWidget(m_uiFontCombo);
    fontRow->addWidget(m_uiFontSizeSpin);
    fontRow->addWidget(m_uiFontResetButton);
    fontRow->addStretch();

    customGrid->addWidget(fontLabel, 3, 0);
    customGrid->addLayout(fontRow, 3, 1);

    m_ui->customizationLayout->addLayout(customGrid);

    // Shelf layout and motion controls
    auto* lmGrid = new QGridLayout();
    lmGrid->setHorizontalSpacing(12);
    lmGrid->setVerticalSpacing(12);
    lmGrid->setColumnStretch(1, 1);

    auto* modeLabel = new QLabel(tr("Instance layout"), m_ui->layoutMotionBox);
    m_cardModeCombo = new QComboBox(m_ui->layoutMotionBox);
    m_cardModeCombo->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    m_cardModeCombo->addItem(tr("Shelf"), QStringLiteral("shelf"));
    m_cardModeCombo->addItem(tr("Compact grid"), QStringLiteral("compact_grid"));
    m_cardModeCombo->addItem(tr("List"), QStringLiteral("list"));
    connect(m_cardModeCombo, &QComboBox::currentIndexChanged, this, [this] {
        if (m_loadingControls) {
            return;
        }
        APPLICATION->settings()->set(QStringLiteral("UiCardMode"), m_cardModeCombo->currentData().toString());
        applyLiveCustomization();
    });
    lmGrid->addWidget(modeLabel, 0, 0);
    lmGrid->addWidget(m_cardModeCombo, 0, 1);

    auto* widthLabel = new QLabel(tr("Card width"), m_ui->layoutMotionBox);
    auto* widthRow = new QHBoxLayout();
    widthRow->setSpacing(8);
    m_cardWidthSlider = new QSlider(Qt::Horizontal, m_ui->layoutMotionBox);
    m_cardWidthSlider->setRange(112, 220);
    m_cardWidthSlider->setSingleStep(4);
    m_cardWidthSlider->setPageStep(12);
    m_cardWidthSlider->setMaximumWidth(200);
    m_cardWidthValueLabel = new QLabel(QStringLiteral("148 px"), m_ui->layoutMotionBox);
    m_cardWidthValueLabel->setMinimumWidth(52);
    m_cardWidthValueLabel->setProperty("faustText", QStringLiteral("secondary"));

    connect(m_cardWidthSlider, &QSlider::valueChanged, this, [this](int rawVal) {
        const int snapped = qBound(112, ((rawVal + 2) / 4) * 4, 220);
        m_cardWidthValueLabel->setText(QStringLiteral("%1 px").arg(snapped));
        if (m_loadingControls) {
            return;
        }
        APPLICATION->settings()->set(QStringLiteral("UiCardWidth"), snapped);
        applyLiveCustomization();
    });

    widthRow->addWidget(m_cardWidthSlider);
    widthRow->addWidget(m_cardWidthValueLabel);
    widthRow->addStretch();
    lmGrid->addWidget(widthLabel, 1, 0);
    lmGrid->addLayout(widthRow, 1, 1);

    auto* speedLabel = new QLabel(tr("Animation speed"), m_ui->layoutMotionBox);
    m_animationSpeedCombo = new QComboBox(m_ui->layoutMotionBox);
    m_animationSpeedCombo->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    m_animationSpeedCombo->addItem(tr("Off (0x)"), 0.0);
    m_animationSpeedCombo->addItem(tr("Fast (0.5x)"), 0.5);
    m_animationSpeedCombo->addItem(tr("Normal (1x)"), 1.0);
    m_animationSpeedCombo->addItem(tr("Relaxed (1.5x)"), 1.5);
    connect(m_animationSpeedCombo, &QComboBox::currentIndexChanged, this, [this] {
        if (m_loadingControls) {
            return;
        }
        APPLICATION->settings()->set(QStringLiteral("UiAnimationSpeed"), m_animationSpeedCombo->currentData().toDouble());
        applyLiveCustomization();
    });
    lmGrid->addWidget(speedLabel, 2, 0);
    lmGrid->addWidget(m_animationSpeedCombo, 2, 1);

    m_ui->layoutMotionLayout->addLayout(lmGrid);

    auto* checksGrid = new QGridLayout();
    checksGrid->setHorizontalSpacing(16);
    checksGrid->setVerticalSpacing(8);

    m_showKeycapsCheck = new QCheckBox(tr("Show keycap hints"), m_ui->layoutMotionBox);
    m_compactToolbarCheck = new QCheckBox(tr("Compact toolbar"), m_ui->layoutMotionBox);
    m_accentBarCheck = new QCheckBox(tr("Sidebar accent bar"), m_ui->layoutMotionBox);
    m_reducedMotionCheck = new QCheckBox(tr("Reduced motion"), m_ui->layoutMotionBox);
    m_themeCrossfadeCheck = new QCheckBox(tr("Smooth theme crossfade"), m_ui->layoutMotionBox);

    connect(m_showKeycapsCheck, &QCheckBox::toggled, this, [this](bool on) {
        if (!m_loadingControls) {
            APPLICATION->settings()->set(QStringLiteral("UiShowKeycaps"), on);
            applyLiveCustomization();
        }
    });
    connect(m_compactToolbarCheck, &QCheckBox::toggled, this, [this](bool on) {
        if (!m_loadingControls) {
            APPLICATION->settings()->set(QStringLiteral("UiCompactToolbar"), on);
            applyLiveCustomization();
        }
    });
    connect(m_accentBarCheck, &QCheckBox::toggled, this, [this](bool on) {
        if (!m_loadingControls) {
            APPLICATION->settings()->set(QStringLiteral("UiAccentBar"), on);
            applyLiveCustomization();
        }
    });
    connect(m_reducedMotionCheck, &QCheckBox::toggled, this, [this](bool on) {
        if (!m_loadingControls) {
            APPLICATION->settings()->set(QStringLiteral("UiReducedMotion"), on);
            applyLiveCustomization();
        }
    });
    connect(m_themeCrossfadeCheck, &QCheckBox::toggled, this, [this](bool on) {
        if (!m_loadingControls) {
            APPLICATION->settings()->set(QStringLiteral("UiThemeCrossfade"), on);
            applyLiveCustomization();
        }
    });

    checksGrid->addWidget(m_showKeycapsCheck, 0, 0);
    checksGrid->addWidget(m_compactToolbarCheck, 0, 1);
    checksGrid->addWidget(m_accentBarCheck, 1, 0);
    checksGrid->addWidget(m_reducedMotionCheck, 1, 1);
    checksGrid->addWidget(m_themeCrossfadeCheck, 2, 0);

    m_ui->layoutMotionLayout->addLayout(checksGrid);
}

void AppearanceWidget::rebuildThemeSwatchGrid(const QString& currentThemeId)
{
    QLayoutItem* item = nullptr;
    while ((item = m_ui->themeSwatchGridLayout->takeAt(0)) != nullptr) {
        delete item->widget();
        delete item;
    }
    m_swatchCards.clear();

    ThemeManager* tm = APPLICATION->themeManager();
    const auto themes = tm->getValidApplicationThemes();
    constexpr int kColumns = 4;
    int cell = 0;

    for (ITheme* theme : themes) {
        if (!tm->isFaustTheme(theme->id())) {
            continue;
        }
        const DesignTokens base = tm->baseTokensForTheme(theme->id());
        auto* card = new ThemeSwatchCard(base, m_ui->themingBox);
        card->setChecked(theme->id() == currentThemeId);
        connect(card, &QPushButton::clicked, this, [this, id = theme->id()] { applyWidgetThemeById(id); });
        m_ui->themeSwatchGridLayout->addWidget(card, cell / kColumns, cell % kColumns);
        m_swatchCards.append(card);
        ++cell;
    }
}

void AppearanceWidget::updateSwatchSelection(const QString& currentThemeId)
{
    for (auto* card : m_swatchCards) {
        card->setChecked(card->themeId() == currentThemeId);
    }
}

void AppearanceWidget::updateAccentControls(const QString& accentHex)
{
    const QString normalized = accentHex.trimmed().toUpper();
    for (auto* btn : m_accentPresetButtons) {
        btn->setChecked(!normalized.isEmpty() && btn->property("accentHex").toString().toUpper() == normalized);
    }
    if (normalized.isEmpty()) {
        m_accentReadoutLabel->setText(tr("Default"));
    } else {
        m_accentReadoutLabel->setText(normalized);
    }
}

void AppearanceWidget::loadCustomizationControls()
{
    SettingsObject* settings = APPLICATION->settings();
    m_loadingControls = true;

    updateAccentControls(settings->get(QStringLiteral("UiAccentOverride")).toString());

    const QString density = settings->get(QStringLiteral("UiDensity")).toString().toLower();
    const int dIdx = m_densityCombo->findData(density);
    m_densityCombo->setCurrentIndex(dIdx >= 0 ? dIdx : 1);

    const int radius = qBound(0, settings->get(QStringLiteral("UiCornerRadius")).toInt(), 14);
    m_radiusSlider->setValue(radius);
    m_radiusValueLabel->setText(QStringLiteral("%1 px").arg(radius));

    const QString uiFontFamily = settings->get(QStringLiteral("UiFontFamily")).toString().trimmed();
    if (!uiFontFamily.isEmpty()) {
        m_uiFontCombo->setCurrentFont(QFont(uiFontFamily));
    } else {
        m_uiFontCombo->setCurrentFont(QApplication::font());
    }
    const int uiFontSize = settings->get(QStringLiteral("UiFontSize")).toInt();
    m_uiFontSizeSpin->setValue(uiFontSize >= 9 && uiFontSize <= 16 ? uiFontSize : 0);

    const QString cardMode = settings->get(QStringLiteral("UiCardMode")).toString().toLower();
    const int mIdx = m_cardModeCombo->findData(cardMode);
    m_cardModeCombo->setCurrentIndex(mIdx >= 0 ? mIdx : 0);

    const int cardWidth = qBound(112, settings->get(QStringLiteral("UiCardWidth")).toInt(), 220);
    m_cardWidthSlider->setValue(cardWidth);
    m_cardWidthValueLabel->setText(QStringLiteral("%1 px").arg(((cardWidth + 2) / 4) * 4));

    m_showKeycapsCheck->setChecked(settings->get(QStringLiteral("UiShowKeycaps")).toBool());
    m_compactToolbarCheck->setChecked(settings->get(QStringLiteral("UiCompactToolbar")).toBool());
    m_accentBarCheck->setChecked(settings->get(QStringLiteral("UiAccentBar")).toBool());

    const double speed = settings->get(QStringLiteral("UiAnimationSpeed")).toDouble();
    int bestSpeedIdx = 2;
    double bestDiff = 99.0;
    for (int i = 0; i < m_animationSpeedCombo->count(); ++i) {
        const double diff = qAbs(m_animationSpeedCombo->itemData(i).toDouble() - speed);
        if (diff < bestDiff) {
            bestDiff = diff;
            bestSpeedIdx = i;
        }
    }
    m_animationSpeedCombo->setCurrentIndex(bestSpeedIdx);

    m_reducedMotionCheck->setChecked(settings->get(QStringLiteral("UiReducedMotion")).toBool());
    m_themeCrossfadeCheck->setChecked(settings->get(QStringLiteral("UiThemeCrossfade")).toBool());

    m_loadingControls = false;
    if (m_livePreview) {
        m_livePreview->refresh();
    }
}

void AppearanceWidget::applyLiveCustomization()
{
    APPLICATION->themeManager()->applyCustomizationOverrides();
    if (m_livePreview) {
        m_livePreview->refresh();
    }
    if (!m_themesOnly) {
        updateConsolePreview();
    }
}

void AppearanceWidget::applySettings()
{
    SettingsObject* settings = APPLICATION->settings();
    const QString consoleFontFamily = m_ui->consoleFont->currentFont().family();
    settings->set(QStringLiteral("ConsoleFont"), consoleFontFamily);
    settings->set(QStringLiteral("ConsoleFontSize"), m_ui->fontSizeBox->value());
    const bool catEnabled = m_ui->enableCatCheckBox->isChecked();
    settings->set(QStringLiteral("EnableCat"), catEnabled);
    if (!catEnabled) {
        settings->set(QStringLiteral("TheCat"), false);
    }
    settings->set(QStringLiteral("CatOpacity"), m_ui->catOpacitySlider->value());
    const int catFit = m_ui->catFitComboBox->currentIndex();
    settings->set(QStringLiteral("CatFit"), catFit == 0 ? QStringLiteral("fit") : catFit == 1 ? QStringLiteral("fill") : QStringLiteral("strech"));
}

void AppearanceWidget::loadSettings()
{
    SettingsObject* settings = APPLICATION->settings();
    const QString fontFamily = settings->get(QStringLiteral("ConsoleFont")).toString();
    m_ui->consoleFont->setCurrentFont(QFont(fontFamily));

    bool conversionOk = true;
    int fontSize = settings->get(QStringLiteral("ConsoleFontSize")).toInt(&conversionOk);
    if (!conversionOk) {
        fontSize = 11;
    }
    m_ui->fontSizeBox->setValue(fontSize);

    m_ui->enableCatCheckBox->setChecked(settings->get(QStringLiteral("EnableCat")).toBool());
    m_ui->catOpacitySlider->setValue(settings->get(QStringLiteral("CatOpacity")).toInt());

    const QString catFit = settings->get(QStringLiteral("CatFit")).toString();
    m_ui->catFitComboBox->setCurrentIndex(catFit == QLatin1String("fit") ? 0 : catFit == QLatin1String("fill") ? 1 : 2);
}

void AppearanceWidget::retranslateUi()
{
    m_ui->retranslateUi(this);
}

void AppearanceWidget::applyIconTheme(int index)
{
    auto* settings = APPLICATION->settings();
    const QString originalIconTheme = settings->get(QStringLiteral("IconTheme")).toString();
    const QString newIconTheme = m_ui->iconsComboBox->itemData(index).toString();
    if (originalIconTheme != newIconTheme) {
        settings->set(QStringLiteral("IconTheme"), newIconTheme);
        APPLICATION->themeManager()->applyCurrentlySelectedTheme();
    }
}

void AppearanceWidget::applyWidgetTheme(int index)
{
    const QString newAppTheme = m_ui->widgetStyleComboBox->itemData(index).toString();
    applyWidgetThemeById(newAppTheme);
}

void AppearanceWidget::applyWidgetThemeById(const QString& themeId)
{
    if (themeId.isEmpty()) {
        return;
    }

    auto* settings = APPLICATION->settings();
    const QString originalAppTheme = settings->get(QStringLiteral("ApplicationTheme")).toString();
    if (originalAppTheme != themeId) {
        settings->set(QStringLiteral("ApplicationTheme"), themeId);
        APPLICATION->themeManager()->applyCurrentlySelectedTheme();
    }

    m_ui->widgetStyleComboBox->blockSignals(true);
    const int comboIdx = m_ui->widgetStyleComboBox->findData(themeId);
    if (comboIdx >= 0) {
        m_ui->widgetStyleComboBox->setCurrentIndex(comboIdx);
    }
    m_ui->widgetStyleComboBox->blockSignals(false);

    updateSwatchSelection(themeId);
    if (m_livePreview) {
        m_livePreview->refresh();
    }
    if (!m_themesOnly) {
        updateConsolePreview();
    }
}

void AppearanceWidget::applyCatTheme(int index)
{
    auto* settings = APPLICATION->settings();
    const QString originalCat = settings->get(QStringLiteral("BackgroundCat")).toString();
    const QString newCat = m_ui->catPackComboBox->itemData(index).toString();
    if (originalCat != newCat) {
        settings->set(QStringLiteral("BackgroundCat"), newCat);
    }

    APPLICATION->currentCatChanged(index);
    updateCatPreview();
}

void AppearanceWidget::loadThemeSettings()
{
    APPLICATION->themeManager()->refresh();

    m_ui->iconsComboBox->blockSignals(true);
    m_ui->widgetStyleComboBox->blockSignals(true);
    m_ui->catPackComboBox->blockSignals(true);

    m_ui->iconsComboBox->clear();
    m_ui->widgetStyleComboBox->clear();
    m_ui->catPackComboBox->clear();

    SettingsObject* settings = APPLICATION->settings();

    const QString currentIconTheme = settings->get(QStringLiteral("IconTheme")).toString();
    const auto iconThemes = APPLICATION->themeManager()->getValidIconThemes();

    for (int i = 0; i < iconThemes.count(); ++i) {
        const IconTheme* theme = iconThemes[i];
        const QIcon iconForComboBox(theme->path() + QStringLiteral("/scalable/settings"));
        m_ui->iconsComboBox->addItem(iconForComboBox, theme->name(), theme->id());
        if (currentIconTheme == theme->id()) {
            m_ui->iconsComboBox->setCurrentIndex(i);
        }
    }

    const QString currentTheme = settings->get(QStringLiteral("ApplicationTheme")).toString();
    const auto themes = APPLICATION->themeManager()->getValidApplicationThemes();
    for (int i = 0; i < themes.count(); ++i) {
        ITheme* theme = themes[i];
        m_ui->widgetStyleComboBox->addItem(theme->name(), theme->id());
        if (!theme->tooltip().isEmpty()) {
            m_ui->widgetStyleComboBox->setItemData(i, theme->tooltip(), Qt::ToolTipRole);
        }
        if (currentTheme == theme->id()) {
            m_ui->widgetStyleComboBox->setCurrentIndex(i);
        }
    }

    rebuildThemeSwatchGrid(currentTheme);

    if (!m_themesOnly) {
        const QString currentCat = settings->get(QStringLiteral("BackgroundCat")).toString();
        const auto cats = APPLICATION->themeManager()->getValidCatPacks();
        for (int i = 0; i < cats.count(); ++i) {
            const CatPack* cat = cats[i];
            const QIcon catIcon(cat->path());
            m_ui->catPackComboBox->addItem(catIcon, cat->name(), cat->id());
            if (currentCat == cat->id()) {
                m_ui->catPackComboBox->setCurrentIndex(i);
            }
        }
    }

    m_ui->iconsComboBox->blockSignals(false);
    m_ui->widgetStyleComboBox->blockSignals(false);
    m_ui->catPackComboBox->blockSignals(false);
}

void AppearanceWidget::importThemeFromDisk()
{
    const QString path = QFileDialog::getOpenFileName(this, tr("Import theme JSON"), QString(), tr("Theme JSON (*.json)"));
    if (path.isEmpty()) {
        return;
    }

    QString importedId;
    QString err;
    if (!APPLICATION->themeManager()->importThemeJson(path, &importedId, &err)) {
        QMessageBox::warning(this, tr("Import failed"), err.isEmpty() ? tr("Could not import the selected theme file.") : err);
        return;
    }

    loadThemeSettings();
    applyWidgetThemeById(importedId);
}

void AppearanceWidget::exportCurrentThemeToDisk()
{
    const QString currentThemeId = APPLICATION->settings()->get(QStringLiteral("ApplicationTheme")).toString();
    const QString suggestedName = (currentThemeId.isEmpty() ? QStringLiteral("faust_theme") : currentThemeId) + QStringLiteral(".json");
    const QString path = QFileDialog::getSaveFileName(this, tr("Export theme JSON"), suggestedName, tr("Theme JSON (*.json)"));
    if (path.isEmpty()) {
        return;
    }

    QString err;
    if (!APPLICATION->themeManager()->exportThemeJson(currentThemeId, path, &err)) {
        QMessageBox::warning(this, tr("Export failed"), err.isEmpty() ? tr("Could not export the current theme.") : err);
    }
}

void AppearanceWidget::updateConsolePreview()
{
    const LogColors& colors = APPLICATION->themeManager()->getLogColors();

    const int fontSize = m_ui->fontSizeBox->value();
    const QString fontFamily = m_ui->consoleFont->currentFont().family();
    m_ui->consolePreview->clear();
    m_defaultFormat.setFont(QFont(fontFamily, fontSize));

    auto print = [this, &colors](const QString& message, MessageLevel level) {
        QTextCharFormat format(m_defaultFormat);

        const QColor bg = colors.background.value(level);
        const QColor fg = colors.foreground.value(level);

        if (bg.isValid()) {
            format.setBackground(bg);
        }
        if (fg.isValid()) {
            format.setForeground(fg);
        }

        auto workCursor = m_ui->consolePreview->textCursor();
        workCursor.movePosition(QTextCursor::End);
        workCursor.insertText(message, format);
        workCursor.insertBlock();
    };

    print(QStringLiteral("%1 version: %2").arg(BuildConfig.LAUNCHER_DISPLAYNAME, BuildConfig.printableVersionString()),
          MessageLevel::Launcher);
    print(tr("[INFO] Instance ready for launch"), MessageLevel::Info);
    print(tr("[WARN] Optional update available"), MessageLevel::Warning);
    print(tr("[ERROR] Sample error message"), MessageLevel::Error);
    print(tr("[DEBUG] Loaded design tokens"), MessageLevel::Debug);
    print(tr("[FATAL] Sample fatal message"), MessageLevel::Fatal);
}

void AppearanceWidget::updateCatPreview()
{
    const QIcon catPackIcon(APPLICATION->themeManager()->getCatPack());
    m_ui->catPreview->setIcon(catPackIcon);

    auto* effect = dynamic_cast<QGraphicsOpacityEffect*>(m_ui->catPreview->graphicsEffect());
    if (effect) {
        effect->setOpacity(m_ui->catOpacitySlider->value() / 100.0);
    }
}

#include "AppearanceWidget.moc"
