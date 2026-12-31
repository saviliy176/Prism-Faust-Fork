// SPDX-License-Identifier: GPL-3.0-only
/*
 *  PrismLaucher - Minecraft Launcher
 *  Copyright (C) 2022 Rachel Powers <508861+Ryex@users.noreply.github.com>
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
 *
 */

#include "SubTaskProgressBar.h"
#include "ui_SubTaskProgressBar.h"

#include <QEvent>
#include <QFontDatabase>
#include <QFontMetrics>
#include <QPropertyAnimation>
#include <algorithm>

#include "ui/motion/MotionSystem.h"
#include "ui/themes/DesignTokens.h"

unique_qobject_ptr<SubTaskProgressBar> SubTaskProgressBar::create(QWidget* parent)
{
    auto progress_bar = new SubTaskProgressBar(parent);
    return unique_qobject_ptr<SubTaskProgressBar>(progress_bar);
}

SubTaskProgressBar::SubTaskProgressBar(QWidget* parent) : QWidget(parent), ui(new Ui::SubTaskProgressBar)
{
    ui->setupUi(this);
    ui->progressBar->setTextVisible(false);
    ui->progressBar->setFixedHeight(6);

    connect(ui->progressBar, &QProgressBar::valueChanged, this, [this](int) { updatePercentLabel(); });

    applyTokenStyle();
    updatePercentLabel();
}

SubTaskProgressBar::~SubTaskProgressBar()
{
    if (m_valueAnim) {
        m_valueAnim->stop();
    }
    delete ui;
}

void SubTaskProgressBar::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (m_applyingStyle || !event) {
        return;
    }
    const auto type = event->type();
    if (type == QEvent::PaletteChange || type == QEvent::ApplicationPaletteChange || type == QEvent::StyleChange) {
        applyTokenStyle();
    }
}

void SubTaskProgressBar::applyTokenStyle()
{
    if (m_applyingStyle) {
        return;
    }
    m_applyingStyle = true;

    const DesignTokens& tokens = DesignTokens::current();
    const QColor track = tokens.raisedBg.isValid() ? tokens.raisedBg : palette().color(QPalette::Midlight);
    const QColor fill = tokens.accent.isValid() ? tokens.accent : palette().color(QPalette::Highlight);
    const QColor primary = tokens.textPrimary.isValid() ? tokens.textPrimary : palette().color(QPalette::Text);
    const QColor secondary = tokens.textSecondary.isValid() ? tokens.textSecondary : palette().color(QPalette::Text);
    const QColor muted = tokens.textMuted.isValid() ? tokens.textMuted : palette().color(QPalette::PlaceholderText);
    const int barRadius = (tokens.cardBg.isValid() && tokens.baseRadius == 0) ? 0 : 3;

    const QString barCss = QStringLiteral(
                               "QProgressBar { background-color: %1; border: none; border-radius: %3px; min-height: 6px; max-height: 6px; }"
                               "QProgressBar::chunk { background-color: %2; border-radius: %3px; }")
                               .arg(track.name(QColor::HexArgb), fill.name(QColor::HexArgb), QString::number(barRadius));
    if (ui->progressBar->styleSheet() != barCss) {
        ui->progressBar->setStyleSheet(barCss);
    }

    const QString secCss = QStringLiteral("color: %1;").arg(secondary.name(QColor::HexArgb));
    const QString mutedCss = QStringLiteral("color: %1;").arg(muted.name(QColor::HexArgb));
    const QString primCss = QStringLiteral("color: %1;").arg(primary.name(QColor::HexArgb));
    if (ui->statusLabel->styleSheet() != secCss) {
        ui->statusLabel->setStyleSheet(secCss);
    }
    if (ui->statusDetailsLabel->styleSheet() != mutedCss) {
        ui->statusDetailsLabel->setStyleSheet(mutedCss);
    }
    if (ui->percentLabel->styleSheet() != primCss) {
        ui->percentLabel->setStyleSheet(primCss);
    }

    QFont statusFont = font();
    statusFont.setWeight(QFont::Normal);
    statusFont.setItalic(false);
    ui->statusLabel->setFont(statusFont);
    ui->statusDetailsLabel->setFont(statusFont);

    QFont monoFont = tokens.monoFontFamily.isEmpty() ? QFontDatabase::systemFont(QFontDatabase::FixedFont) : QFont(tokens.monoFontFamily);
    if (statusFont.pointSize() > 0) {
        monoFont.setPointSize(std::max(8, statusFont.pointSize() - 1));
    }
    monoFont.setWeight(QFont::Medium);
    monoFont.setItalic(false);
    ui->percentLabel->setFont(monoFont);
    ui->percentLabel->setMinimumWidth(QFontMetrics(monoFont).horizontalAdvance(QStringLiteral("100%")) + 4);

    m_applyingStyle = false;
}

void SubTaskProgressBar::updatePercentLabel()
{
    const int minVal = ui->progressBar->minimum();
    const int maxVal = ui->progressBar->maximum();
    if (maxVal <= minVal) {
        ui->percentLabel->setVisible(false);
        return;
    }
    const double ratio =
        std::clamp(static_cast<double>(ui->progressBar->value() - minVal) / static_cast<double>(maxVal - minVal), 0.0, 1.0);
    const int pct = qRound(ratio * 100.0);
    ui->percentLabel->setText(QStringLiteral("%1%").arg(pct));
    ui->percentLabel->setVisible(true);
}

void SubTaskProgressBar::setRange(int min, int max)
{
    if (min == max) {
        if (m_valueAnim) {
            m_valueAnim->stop();
        }
    }
    ui->progressBar->setRange(min, max);
    updatePercentLabel();
}

void SubTaskProgressBar::setValue(int value)
{
    const int minVal = ui->progressBar->minimum();
    const int maxVal = ui->progressBar->maximum();
    const int clamped = (maxVal > minVal) ? std::clamp(value, minVal, maxVal) : value;

    if (m_valueAnim && m_valueAnim->state() == QAbstractAnimation::Running && m_targetValue == clamped) {
        return;
    }
    m_targetValue = clamped;

    const int duration = MotionSystem::durationMs(MotionKind::HoverPress);
    if (maxVal <= minVal || duration <= 0 || !isVisible() || ui->progressBar->value() == clamped) {
        if (m_valueAnim) {
            m_valueAnim->stop();
        }
        ui->progressBar->setValue(clamped);
        updatePercentLabel();
        return;
    }

    if (!m_valueAnim) {
        m_valueAnim = new QPropertyAnimation(ui->progressBar, "value", this);
    } else {
        m_valueAnim->stop();
    }

    m_valueAnim->setDuration(duration);
    m_valueAnim->setEasingCurve(MotionSystem::easing());
    m_valueAnim->setStartValue(ui->progressBar->value());
    m_valueAnim->setEndValue(clamped);
    m_valueAnim->start();
}

void SubTaskProgressBar::setStatus(QString status)
{
    ui->statusLabel->setText(status);
}

void SubTaskProgressBar::setDetails(QString details)
{
    ui->statusDetailsLabel->setText(details);
}
