// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Prism Launcher - Minecraft Launcher
 *  Copyright (C) 2022 Sefa Eyeoglu <contact@scrumplex.net>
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
 * This file incorporates work covered by the following copyright and
 * permission notice:
 *
 *      Copyright 2013-2021 MultiMC Contributors
 *
 *      Licensed under the Apache License, Version 2.0 (the "License");
 *      you may not use this file except in compliance with the License.
 *      You may obtain a copy of the License at
 *
 *          http://www.apache.org/licenses/LICENSE-2.0
 *
 *      Unless required by applicable law or agreed to in writing, software
 *      distributed under the License is distributed on an "AS IS" BASIS,
 *      WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 *      See the License for the specific language governing permissions and
 *      limitations under the License.
 */

#include "InstanceDelegate.h"

#include <QApplication>
#include <QDateTime>
#include <QFontMetrics>
#include <QIcon>
#include <QKeyEvent>
#include <QLocale>
#include <QPainter>
#include <QPainterPath>
#include <QTextEdit>
#include <QTextLayout>
#include <QTextOption>
#include <QtMath>
#include <algorithm>

#include "BaseInstance.h"
#include "InstanceList.h"
#include "MMCTime.h"
#include "launch/LaunchTask.h"
#include "minecraft/MinecraftInstance.h"
#include "minecraft/PackProfile.h"
#include "ui/themes/DesignTokens.h"

namespace {

int snapTo4(int value)
{
    return ((value + 2) / 4) * 4;
}

QColor blendColors(const QColor& from, const QColor& to, qreal t)
{
    const qreal clamped = std::clamp(t, 0.0, 1.0);
    if (clamped <= 0.0) {
        return from;
    }
    if (clamped >= 1.0) {
        return to;
    }
    const qreal inv = 1.0 - clamped;
    return QColor::fromRgbF(
        static_cast<float>(from.redF() * inv + to.redF() * clamped),
        static_cast<float>(from.greenF() * inv + to.greenF() * clamped),
        static_cast<float>(from.blueF() * inv + to.blueF() * clamped),
        static_cast<float>(from.alphaF() * inv + to.alphaF() * clamped));
}

struct InstanceMetaInfo {
    QString loaderAndVersion;
    QString playtime;
    QString lastPlayed;
    bool running = false;
    bool launching = false;
    qreal progressRatio = -1.0;  // 0..1 when determinate, -1 when indeterminate/idle
    bool hasError = false;
};

QString detectLoaderLabel(PackProfile* profile)
{
    if (!profile) {
        return {};
    }
    if (!profile->getComponentVersion(QStringLiteral("net.neoforged")).isEmpty()) {
        return QStringLiteral("NeoForge");
    }
    if (!profile->getComponentVersion(QStringLiteral("net.minecraftforge")).isEmpty()) {
        return QStringLiteral("Forge");
    }
    if (!profile->getComponentVersion(QStringLiteral("org.quiltmc.quilt-loader")).isEmpty()) {
        return QStringLiteral("Quilt");
    }
    if (!profile->getComponentVersion(QStringLiteral("net.fabricmc.fabric-loader")).isEmpty()) {
        return QStringLiteral("Fabric");
    }
    if (!profile->getComponentVersion(QStringLiteral("org.ornithemc.fabric-loader")).isEmpty()) {
        return QStringLiteral("Ornithe");
    }
    if (!profile->getComponentVersion(QStringLiteral("org.babric.fabric-loader")).isEmpty()) {
        return QStringLiteral("Babric");
    }
    if (!profile->getComponentVersion(QStringLiteral("com.mumfrey.liteloader")).isEmpty()) {
        return QStringLiteral("LiteLoader");
    }
    return {};
}

QString formatShortPlaytime(int64_t seconds)
{
    if (seconds <= 0) {
        return {};
    }
    if (seconds < 60) {
        return QObject::tr("%1s").arg(seconds);
    }
    const int64_t minutes = seconds / 60;
    if (minutes < 60) {
        return QObject::tr("%1m").arg(minutes);
    }
    const int64_t hours = minutes / 60;
    const int64_t remMinutes = minutes % 60;
    if (remMinutes == 0 || hours >= 100) {
        return QObject::tr("%1h").arg(hours);
    }
    return QObject::tr("%1h %2m").arg(hours).arg(remMinutes);
}

QString formatShortLastPlayed(qint64 lastLaunchMs)
{
    if (lastLaunchMs <= 0) {
        return {};
    }
    const QDateTime dt = QDateTime::fromMSecsSinceEpoch(lastLaunchMs);
    if (!dt.isValid()) {
        return {};
    }
    const qint64 daysAgo = dt.daysTo(QDateTime::currentDateTime());
    if (daysAgo <= 0) {
        return QObject::tr("Today");
    }
    if (daysAgo == 1) {
        return QObject::tr("Yesterday");
    }
    if (daysAgo < 30) {
        return QObject::tr("%1d ago").arg(daysAgo);
    }
    return QLocale().toString(dt.date(), QLocale::ShortFormat);
}

InstanceMetaInfo gatherInstanceMeta(BaseInstance* instance)
{
    InstanceMetaInfo info;
    if (!instance) {
        return info;
    }

    info.running = instance->isRunning();
    info.hasError = instance->hasCrashed() || instance->hasVersionBroken();

    if (LaunchTask* launchTask = instance->getLaunchTask(); launchTask && launchTask->isRunning()) {
        info.launching = true;
        const int64_t total = launchTask->getTotalProgress();
        const int64_t current = launchTask->getProgress();
        if (total > 0) {
            info.progressRatio = std::clamp(static_cast<qreal>(current) / static_cast<qreal>(total), 0.0, 1.0);
        } else {
            info.progressRatio = -1.0;
        }
    }

    info.playtime = formatShortPlaytime(instance->totalTimePlayed());
    info.lastPlayed = formatShortLastPlayed(instance->lastLaunch());

    if (auto* mcInst = qobject_cast<MinecraftInstance*>(instance)) {
        if (PackProfile* profile = mcInst->getPackProfile()) {
            const QString mcVer = profile->getComponentVersion(QStringLiteral("net.minecraft"));
            const QString loader = detectLoaderLabel(profile);
            if (!mcVer.isEmpty() && !loader.isEmpty()) {
                info.loaderAndVersion = QStringLiteral("%1 · %2").arg(mcVer, loader);
            } else if (!mcVer.isEmpty()) {
                info.loaderAndVersion = mcVer;
            } else if (!loader.isEmpty()) {
                info.loaderAndVersion = loader;
            }
        }
    }

    if (info.loaderAndVersion.isEmpty() && instance->isManagedPack()) {
        const QString packVer = instance->getManagedPackVersionName();
        if (!packVer.isEmpty()) {
            info.loaderAndVersion = packVer;
        }
    }

    return info;
}

QFont makeTitleFont(const QFont& base, const DesignTokens& tokens)
{
    QFont font = base;
    if (!tokens.fontFamily.isEmpty()) {
        font.setFamily(tokens.fontFamily);
    }
    if (tokens.fontSize >= 9 && tokens.fontSize <= 16) {
        font.setPointSize(tokens.fontSize);
    }
    font.setWeight(QFont::Medium);
    font.setItalic(false);
    return font;
}

QFont makeMetaFont(const QFont& base, const DesignTokens& tokens, bool tabularMono = false)
{
    QFont font = base;
    if (tabularMono && !tokens.monoFontFamily.isEmpty()) {
        font.setFamily(tokens.monoFontFamily);
    } else if (!tokens.fontFamily.isEmpty()) {
        font.setFamily(tokens.fontFamily);
    }
    const int basePt = (tokens.fontSize >= 9 && tokens.fontSize <= 16) ? tokens.fontSize : base.pointSize();
    if (basePt > 0) {
        font.setPointSize(qMax(9, basePt - 1));
    } else {
        font.setPixelSize(11);
    }
    font.setWeight(QFont::Normal);
    font.setItalic(false);
    return font;
}

void layoutUpToTwoLines(const QString& text, const QFont& font, int maxWidth, QString& outLine1, QString& outLine2)
{
    outLine1.clear();
    outLine2.clear();
    if (maxWidth <= 4 || text.isEmpty()) {
        return;
    }

    QTextOption textOpt;
    textOpt.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);

    QTextLayout layout(text, font);
    layout.setTextOption(textOpt);
    layout.beginLayout();

    QTextLine line1 = layout.createLine();
    if (line1.isValid()) {
        line1.setLineWidth(maxWidth);
        const int len1 = line1.textLength();
        const int start1 = line1.textStart();
        outLine1 = text.mid(start1, len1).trimmed();

        if (start1 + len1 < text.length()) {
            QTextLine line2 = layout.createLine();
            if (line2.isValid()) {
                line2.setLineWidth(maxWidth);
                const int start2 = line2.textStart();
                const QString remaining = text.mid(start2).trimmed();
                const QFontMetrics fm(font);
                outLine2 = fm.elidedText(remaining, Qt::ElideRight, maxWidth);
            }
        }
    }

    layout.endLayout();
}

void drawStatusDot(QPainter* painter, const QPointF& center, const QColor& color, const QColor& ringColor)
{
    constexpr qreal dotRadius = 3.0;  // 6px diameter
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setPen(QPen(ringColor, 1.0));
    painter->setBrush(color);
    painter->drawEllipse(center, dotRadius, dotRadius);
    painter->restore();
}

void drawStateLineAndAccent(QPainter* painter,
                            const QRectF& cardRect,
                            qreal cardRadius,
                            const DesignTokens& tokens,
                            const InstanceMetaInfo& meta,
                            bool selected)
{
    QColor lineColor;
    qreal fillRatio = 1.0;

    if (meta.launching) {
        lineColor = tokens.info;
        fillRatio = (meta.progressRatio >= 0.0) ? std::clamp(meta.progressRatio, 0.08, 1.0) : 0.35;
    } else if (meta.running) {
        lineColor = tokens.positive;
        fillRatio = 1.0;
    } else if (meta.hasError) {
        lineColor = tokens.danger;
        fillRatio = 1.0;
    } else if (selected) {
        lineColor = tokens.accent;
        fillRatio = 1.0;
    }

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    QPainterPath clipPath;
    clipPath.addRoundedRect(cardRect.adjusted(0.5, 0.5, -0.5, -0.5), cardRadius, cardRadius);
    painter->setClipPath(clipPath);

    // Subtle 2px left accent bar when selected and enabled
    if (selected && tokens.accentBar) {
        const QRectF leftBar(cardRect.left(), cardRect.top(), 2.5, cardRect.height());
        painter->fillRect(leftBar, meta.running ? tokens.positive : tokens.accent);
    }

    // Signature thin 2px state / progress line along bottom edge
    if (lineColor.isValid()) {
        const qreal barH = 2.0;
        const QRectF trackRect(cardRect.left(), cardRect.bottom() - barH, cardRect.width(), barH);
        if (meta.launching) {
            painter->fillRect(trackRect, tokens.hairline);
        }
        const qreal fillW = cardRect.width() * fillRatio;
        painter->fillRect(QRectF(cardRect.left(), cardRect.bottom() - barH, fillW, barH), lineColor);
    }

    painter->restore();
}

QColor resolveDotColor(const DesignTokens& tokens, const InstanceMetaInfo& meta, bool selected)
{
    if (meta.launching) {
        return tokens.info;
    }
    if (meta.running) {
        return tokens.positive;
    }
    if (meta.hasError) {
        return tokens.danger;
    }
    if (selected) {
        return tokens.accent;
    }
    return QColor();
}

int cardWidthForMode(const DesignTokens& tokens)
{
    const int base = snapTo4(qBound(112, tokens.cardWidth, 220));
    if (tokens.cardMode == InstanceCardMode::CompactGrid) {
        return snapTo4(qMax(108, base - 20));
    }
    return base;
}

int listRowHeight(const DesignTokens& tokens)
{
    switch (tokens.density) {
        case UiDensity::Compact:
            return 44;
        case UiDensity::Spacious:
            return 52;
        case UiDensity::Cozy:
        default:
            return 48;
    }
}

void drawCardSurface(QPainter* painter,
                     const QRectF& cardRect,
                     qreal radius,
                     const DesignTokens& tokens,
                     bool selected,
                     qreal hoverT)
{
    QColor bg = tokens.cardBg;
    QColor border = tokens.hairline;

    if (selected) {
        bg = blendColors(tokens.selectedBg, tokens.hoverBg, hoverT * 0.35);
        border = tokens.accentBar ? tokens.hairlineStrong : tokens.accent;
    } else if (hoverT > 0.0) {
        bg = blendColors(tokens.cardBg, tokens.hoverBg, hoverT);
        border = blendColors(tokens.hairline, tokens.hairlineStrong, hoverT);
    }

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setBrush(bg);
    painter->setPen(QPen(border, 1.0));
    painter->drawRoundedRect(cardRect.adjusted(0.5, 0.5, -0.5, -0.5), radius, radius);
    painter->restore();
}

}  // namespace

ListViewDelegate::ListViewDelegate(QObject* parent) : QStyledItemDelegate(parent) {}

void ListViewDelegate::setHoverProgress(const QModelIndex& index, qreal progress)
{
    if (!index.isValid()) {
        return;
    }
    const QPersistentModelIndex persistent(index);
    const qreal clamped = std::clamp(progress, 0.0, 1.0);
    if (clamped <= 0.001) {
        m_hoverProgress.remove(persistent);
    } else {
        m_hoverProgress.insert(persistent, clamped);
    }
}

qreal ListViewDelegate::hoverProgress(const QModelIndex& index) const
{
    if (!index.isValid()) {
        return 0.0;
    }
    return m_hoverProgress.value(QPersistentModelIndex(index), 0.0);
}

void ListViewDelegate::clearHoverProgress()
{
    m_hoverProgress.clear();
}

void ListViewDelegate::paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const
{
    QStyleOptionViewItem opt = option;
    initStyleOption(&opt, index);

    const DesignTokens& tokens = DesignTokens::current();
    const bool selected = (opt.state & QStyle::State_Selected) != 0;
    const bool hoveredFlag = (opt.state & QStyle::State_MouseOver) != 0;
    const bool enabled = (opt.state & QStyle::State_Enabled) != 0;
    const qreal animHover = hoverProgress(index);
    const qreal hoverT = (animHover > 0.0) ? animHover : (hoveredFlag ? 1.0 : 0.0);

    auto* baseInstance = static_cast<BaseInstance*>(index.data(InstanceList::InstancePointerRole).value<void*>());
    const InstanceMetaInfo meta = gatherInstanceMeta(baseInstance);

    const QString title = index.data(Qt::DisplayRole).toString();
    const QIcon::Mode iconMode = !enabled ? QIcon::Disabled : (selected ? QIcon::Selected : QIcon::Normal);
    const QIcon::State iconState = (opt.state & QStyle::State_Open) ? QIcon::On : QIcon::Off;

    const qreal cardR = static_cast<qreal>(tokens.cardRadius());
    const qreal innerR = tokens.cardRadius() == 0 ? 0.0 : static_cast<qreal>(qMax(2, tokens.cardRadius() - 4));
    const QRectF cardRect = opt.rect;

    const QFont titleFont = makeTitleFont(opt.font, tokens);
    const QFont metaFont = makeMetaFont(opt.font, tokens, false);
    const QFont tabularFont = makeMetaFont(opt.font, tokens, true);
    const QFontMetrics titleFm(titleFont);
    const QFontMetrics metaFm(metaFont);

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setRenderHint(QPainter::SmoothPixmapTransform, true);
    painter->setClipRect(opt.rect);

    drawCardSurface(painter, cardRect, cardR, tokens, selected, hoverT);

    const QColor dotColor = resolveDotColor(tokens, meta, selected);
    const QColor titleColor = enabled ? tokens.textPrimary : tokens.textMuted;
    const QColor metaColor = enabled ? tokens.textSecondary : tokens.textMuted;

    if (tokens.cardMode == InstanceCardMode::List) {
        // Horizontal row: [icon well]  [name]  [version · loader]  [playtime]  [status dot]
        const int padX = tokens.padMd();
        const int iconWellSize = (tokens.density == UiDensity::Compact) ? 28 : 32;
        const int iconDrawSize = (tokens.density == UiDensity::Compact) ? 20 : 24;

        const int centerY = qRound(cardRect.center().y());
        const QRect iconWell(qRound(cardRect.left()) + padX, centerY - iconWellSize / 2, iconWellSize, iconWellSize);

        painter->setPen(QPen(tokens.hairline, 1.0));
        painter->setBrush(tokens.raisedBg);
        painter->drawRoundedRect(QRectF(iconWell).adjusted(0.5, 0.5, -0.5, -0.5), innerR, innerR);

        const QRect iconDrawRect(iconWell.center().x() - iconDrawSize / 2 + 1, iconWell.center().y() - iconDrawSize / 2 + 1,
                                 iconDrawSize, iconDrawSize);
        opt.icon.paint(painter, iconDrawRect, Qt::AlignCenter, iconMode, iconState);

        int rightCursor = qRound(cardRect.right()) - padX;

        // Status dot right column
        const QPointF dotCenter(rightCursor - 4, centerY);
        if (dotColor.isValid()) {
            drawStatusDot(painter, dotCenter, dotColor, selected ? tokens.selectedBg : tokens.cardBg);
        } else {
            drawStatusDot(painter, dotCenter, tokens.hairlineStrong, selected ? tokens.selectedBg : tokens.cardBg);
        }
        rightCursor -= 16;

        // Right-aligned playtime column (tabular)
        const QString timeStr = meta.running ? tr("Running") : (meta.launching ? tr("Launching") : meta.playtime);
        const int timeColWidth = qMin(88, qRound(cardRect.width() * 0.16));
        if (!timeStr.isEmpty() && cardRect.width() >= 300) {
            painter->setFont(tabularFont);
            painter->setPen(meta.running ? tokens.positive : (meta.launching ? tokens.info : tokens.textMuted));
            const QRect timeRect(rightCursor - timeColWidth, qRound(cardRect.top()), timeColWidth, qRound(cardRect.height()));
            painter->drawText(timeRect, Qt::AlignRight | Qt::AlignVCenter, QFontMetrics(tabularFont).elidedText(timeStr, Qt::ElideRight, timeColWidth));
            rightCursor -= (timeColWidth + 12);
        }

        // Middle version / loader column
        const QString versionStr = meta.loaderAndVersion;
        const int versionColWidth = qMin(160, qRound(cardRect.width() * 0.28));
        if (!versionStr.isEmpty() && cardRect.width() >= 420) {
            painter->setFont(metaFont);
            painter->setPen(metaColor);
            const QRect verRect(rightCursor - versionColWidth, qRound(cardRect.top()), versionColWidth, qRound(cardRect.height()));
            painter->drawText(verRect, Qt::AlignRight | Qt::AlignVCenter, metaFm.elidedText(versionStr, Qt::ElideRight, versionColWidth));
            rightCursor -= (versionColWidth + 16);
        }

        // Name column (fills remaining space)
        const int textLeft = iconWell.right() + 12;
        const int textWidth = qMax(32, rightCursor - textLeft);
        painter->setFont(titleFont);
        painter->setPen(titleColor);
        const QRect nameRect(textLeft, qRound(cardRect.top()), textWidth, qRound(cardRect.height()));
        painter->drawText(nameRect, Qt::AlignLeft | Qt::AlignVCenter, titleFm.elidedText(title, Qt::ElideRight, textWidth));
    } else if (tokens.cardMode == InstanceCardMode::CompactGrid) {
        // Compact centered tile
        const int pad = tokens.padSm();
        const int wellSize = 48;
        const int iconDrawSize = 36;

        const QRect wellRect(qRound(cardRect.center().x()) - wellSize / 2, qRound(cardRect.top()) + pad, wellSize, wellSize);
        painter->setPen(QPen(tokens.hairline, 1.0));
        painter->setBrush(tokens.raisedBg);
        painter->drawRoundedRect(QRectF(wellRect).adjusted(0.5, 0.5, -0.5, -0.5), innerR, innerR);

        const QRect iconRect(wellRect.center().x() - iconDrawSize / 2 + 1, wellRect.center().y() - iconDrawSize / 2 + 1,
                             iconDrawSize, iconDrawSize);
        opt.icon.paint(painter, iconRect, Qt::AlignCenter, iconMode, iconState);

        if (dotColor.isValid()) {
            drawStatusDot(painter, QPointF(cardRect.right() - 10, cardRect.top() + 10), dotColor,
                          selected ? tokens.selectedBg : tokens.cardBg);
        }

        const int textTop = wellRect.bottom() + 8;
        const int textLeft = qRound(cardRect.left()) + pad;
        const int textWidth = qMax(24, qRound(cardRect.width()) - pad * 2);

        QString line1;
        QString line2;
        layoutUpToTwoLines(title, titleFont, textWidth, line1, line2);

        painter->setFont(titleFont);
        painter->setPen(titleColor);
        const int lh = titleFm.height();
        painter->drawText(QRect(textLeft, textTop, textWidth, lh), Qt::AlignHCenter | Qt::AlignVCenter, line1);
        if (!line2.isEmpty()) {
            painter->drawText(QRect(textLeft, textTop + lh, textWidth, lh), Qt::AlignHCenter | Qt::AlignVCenter, line2);
        }
    } else {
        // Shelf (default): tactile workshop cartridge card
        const int pad = tokens.padMd();
        const int cardW = qRound(cardRect.width());
        const int wellSize = (cardW >= 184) ? 64 : 56;
        const int iconDrawSize = (cardW >= 184) ? 48 : 40;

        // Framed icon well centered near top
        const QRect wellRect(qRound(cardRect.center().x()) - wellSize / 2, qRound(cardRect.top()) + pad, wellSize, wellSize);
        painter->setPen(QPen(tokens.hairline, 1.0));
        painter->setBrush(tokens.raisedBg);
        painter->drawRoundedRect(QRectF(wellRect).adjusted(0.5, 0.5, -0.5, -0.5), innerR, innerR);

        const QRect iconRect(wellRect.center().x() - iconDrawSize / 2 + 1, wellRect.center().y() - iconDrawSize / 2 + 1,
                             iconDrawSize, iconDrawSize);
        opt.icon.paint(painter, iconRect, Qt::AlignCenter, iconMode, iconState);

        // Live 6px status dot tucked cleanly in top-right corner
        if (dotColor.isValid()) {
            drawStatusDot(painter, QPointF(cardRect.right() - 12, cardRect.top() + 12), dotColor,
                          selected ? tokens.selectedBg : tokens.cardBg);
        }

        // Title (up to 2 crisp lines, Medium weight)
        const int textLeft = qRound(cardRect.left()) + pad;
        const int textWidth = qMax(24, qRound(cardRect.width()) - pad * 2);
        const int titleTop = wellRect.bottom() + 8;
        const int titleLh = titleFm.height();

        QString line1;
        QString line2;
        layoutUpToTwoLines(title, titleFont, textWidth, line1, line2);

        painter->setFont(titleFont);
        painter->setPen(titleColor);
        if (line2.isEmpty()) {
            painter->drawText(QRect(textLeft, titleTop, textWidth, titleLh), Qt::AlignHCenter | Qt::AlignVCenter, line1);
        } else {
            painter->drawText(QRect(textLeft, titleTop, textWidth, titleLh), Qt::AlignHCenter | Qt::AlignVCenter, line1);
            painter->drawText(QRect(textLeft, titleTop + titleLh, textWidth, titleLh), Qt::AlignHCenter | Qt::AlignVCenter, line2);
        }

        // Subtle metadata line anchored above bottom state line
        QString metaText;
        QColor activeMetaColor = tokens.textMuted;
        if (meta.launching) {
            metaText = (meta.progressRatio >= 0.0) ? tr("Launching %1%").arg(qRound(meta.progressRatio * 100.0)) : tr("Launching...");
            activeMetaColor = tokens.info;
        } else if (meta.running) {
            metaText = tr("Running");
            activeMetaColor = tokens.positive;
        } else if (meta.hasError) {
            metaText = baseInstance && baseInstance->hasVersionBroken() ? tr("Version broken") : tr("Crashed");
            activeMetaColor = tokens.danger;
        } else if (!meta.loaderAndVersion.isEmpty()) {
            metaText = meta.loaderAndVersion;
            activeMetaColor = metaColor;
        } else if (!meta.playtime.isEmpty()) {
            metaText = meta.playtime;
        } else if (!meta.lastPlayed.isEmpty()) {
            metaText = meta.lastPlayed;
        } else {
            metaText = tr("Minecraft");
        }

        const int metaH = metaFm.height();
        const int metaTop = qRound(cardRect.bottom()) - pad - metaH + 2;
        const int minMetaTop = titleTop + titleLh * 2 + 4;
        const int finalMetaTop = qMax(metaTop, minMetaTop - 4);
        if (finalMetaTop + metaH <= qRound(cardRect.bottom()) - 4) {
            painter->setFont(tabularFont);
            painter->setPen(activeMetaColor);
            const QString elidedMeta = QFontMetrics(tabularFont).elidedText(metaText, Qt::ElideRight, textWidth);
            painter->drawText(QRect(textLeft, finalMetaTop, textWidth, metaH), Qt::AlignHCenter | Qt::AlignVCenter, elidedMeta);
        }
    }

    // Signature bottom state line + optional left accent bar
    drawStateLineAndAccent(painter, cardRect, cardR, tokens, meta, selected);

    painter->restore();
}

QSize ListViewDelegate::sizeHint(const QStyleOptionViewItem& option, [[maybe_unused]] const QModelIndex& index) const
{
    const DesignTokens& tokens = DesignTokens::current();
    const QFont titleFont = makeTitleFont(option.font, tokens);
    const QFont metaFont = makeMetaFont(option.font, tokens, false);
    const QFontMetrics titleFm(titleFont);
    const QFontMetrics metaFm(metaFont);

    if (tokens.cardMode == InstanceCardMode::List) {
        return QSize(320, listRowHeight(tokens));
    }

    const int width = cardWidthForMode(tokens);
    if (tokens.cardMode == InstanceCardMode::CompactGrid) {
        const int pad = tokens.padSm();
        const int rawHeight = pad + 48 + 8 + titleFm.height() * 2 + pad + 4;
        return QSize(width, snapTo4(rawHeight));
    }

    // Shelf mode
    const int pad = tokens.padMd();
    const int wellSize = (width >= 184) ? 64 : 56;
    const int rawHeight = pad + wellSize + 8 + titleFm.height() * 2 + 4 + metaFm.height() + pad + 4;
    return QSize(width, snapTo4(rawHeight));
}

class NoReturnTextEdit : public QTextEdit {
    Q_OBJECT
   public:
    explicit NoReturnTextEdit(QWidget* parent) : QTextEdit(parent)
    {
        setTextInteractionFlags(Qt::TextEditorInteraction);
        setHorizontalScrollBarPolicy(Qt::ScrollBarPolicy::ScrollBarAlwaysOff);
        setVerticalScrollBarPolicy(Qt::ScrollBarPolicy::ScrollBarAlwaysOff);
        setFrameShape(QFrame::NoFrame);

        const DesignTokens& tokens = DesignTokens::current();
        const int r = qMin(tokens.controlRadius(), 6);
        setStyleSheet(QStringLiteral(
                          "QTextEdit { background-color: %1; color: %2; border: 1px solid %3; "
                          "border-radius: %4px; padding: 2px 4px; selection-background-color: %5; selection-color: %6; }")
                          .arg(tokens.raisedBg.name(), tokens.textPrimary.name(), tokens.accent.name())
                          .arg(r)
                          .arg(tokens.accent.name(), tokens.accentText.name()));
    }

    bool event(QEvent* event) override
    {
        const auto eventType = event->type();
        if (eventType == QEvent::KeyPress || eventType == QEvent::KeyRelease) {
            auto* keyEvent = static_cast<QKeyEvent*>(event);
            const auto key = keyEvent->key();
            if ((key == Qt::Key_Return || key == Qt::Key_Enter) && eventType == QEvent::KeyPress) {
                emit editingDone();
                return true;
            }
            if (key == Qt::Key_Tab) {
                return true;
            }
        }
        return QTextEdit::event(event);
    }

   signals:
    void editingDone();
};

void ListViewDelegate::updateEditorGeometry(QWidget* editor,
                                            const QStyleOptionViewItem& option,
                                            [[maybe_unused]] const QModelIndex& index) const
{
    const DesignTokens& tokens = DesignTokens::current();
    QRect textRect = option.rect;

    if (tokens.cardMode == InstanceCardMode::List) {
        const int padX = tokens.padMd();
        const int iconWellSize = (tokens.density == UiDensity::Compact) ? 28 : 32;
        const int left = textRect.left() + padX + iconWellSize + 12;
        const int width = qMax(80, textRect.width() - (left - textRect.left()) - padX - 24);
        const int editH = 28;
        textRect = QRect(left, textRect.center().y() - editH / 2, width, editH);
    } else if (tokens.cardMode == InstanceCardMode::CompactGrid) {
        const int pad = tokens.padSm();
        textRect.adjust(pad, pad + 48 + 4, -pad, -4);
    } else {
        const int pad = tokens.padMd();
        const int wellSize = (option.rect.width() >= 184) ? 64 : 56;
        textRect.adjust(pad - 4, pad + wellSize + 4, -(pad - 4), -4);
    }

    editor->setGeometry(textRect);
}

void ListViewDelegate::setEditorData(QWidget* editor, const QModelIndex& index) const
{
    const QString text = index.data(Qt::EditRole).toString();
    auto* realEditor = qobject_cast<NoReturnTextEdit*>(editor);
    if (!realEditor) {
        return;
    }
    const DesignTokens& tokens = DesignTokens::current();
    realEditor->setFont(makeTitleFont(realEditor->font(), tokens));
    realEditor->setAlignment((tokens.cardMode == InstanceCardMode::List) ? (Qt::AlignLeft | Qt::AlignVCenter)
                                                                         : (Qt::AlignHCenter | Qt::AlignTop));
    realEditor->setPlainText(text);
    realEditor->selectAll();
    realEditor->document()->clearUndoRedoStacks();
}

void ListViewDelegate::setModelData(QWidget* editor, QAbstractItemModel* model, const QModelIndex& index) const
{
    auto* realEditor = qobject_cast<NoReturnTextEdit*>(editor);
    if (!realEditor) {
        return;
    }
    const QString text = realEditor->toPlainText().trimmed();
    if (text.isEmpty()) {
        return;
    }
    const QString before = model->data(index).toString();
    if (model->setData(index, text)) {
        emit textChanged(before, model->data(index).toString());
    }
}

QWidget* ListViewDelegate::createEditor(QWidget* parent,
                                        [[maybe_unused]] const QStyleOptionViewItem& option,
                                        [[maybe_unused]] const QModelIndex& index) const
{
    auto* editor = new NoReturnTextEdit(parent);
    connect(editor, &NoReturnTextEdit::editingDone, this, &ListViewDelegate::editingDone);
    return editor;
}

void ListViewDelegate::editingDone()
{
    auto* editor = qobject_cast<NoReturnTextEdit*>(sender());
    if (!editor) {
        return;
    }
    emit commitData(editor);
    emit closeEditor(editor);
}

#include "InstanceDelegate.moc"
