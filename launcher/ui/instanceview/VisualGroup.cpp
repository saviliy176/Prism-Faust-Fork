// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Prism Launcher - Minecraft Launcher
 *  Copyright (C) 2022 Sefa Eyeoglu <contact@scrumplex.net>
 *  Copyright (C) 2023 Tayou <git@tayou.org>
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

#include "VisualGroup.h"

#include <QApplication>
#include <QDebug>
#include <QFontMetrics>
#include <QModelIndex>
#include <QPainter>
#include <QPen>
#include <QtMath>
#include <algorithm>
#include <utility>

#include "Application.h"
#include "InstanceList.h"
#include "InstanceView.h"
#include "icons/IconList.h"
#include "ui/themes/DesignTokens.h"

VisualGroup::VisualGroup(QString text, InstanceView* view) : view(view), text(std::move(text)), collapsed(false), expandFactor(1.0) {}

VisualGroup::VisualGroup(const VisualGroup* other)
    : view(other->view)
    , text(other->text)
    , collapsed(other->collapsed)
    , expandFactor(other->expandFactor)
    , isHovered(other->isHovered)
    , isDropTarget(other->isDropTarget)
{}

void VisualGroup::update()
{
    auto tempItems = items();
    totalItems = static_cast<int>(tempItems.size());

    const int perRow = qMax(1, view->itemsPerRow());
    const int rowGap = view->spacing();

    const int calculatedRows = qMax(1, qCeil(static_cast<qreal>(tempItems.size()) / static_cast<qreal>(perRow)));
    rows = QList<VisualRow>(calculatedRows);

    int maxRowHeight = 0;
    int positionInRow = 0;
    int currentRow = 0;
    int offsetFromTop = 0;

    for (const auto& item : tempItems) {
        if (positionInRow == perRow) {
            rows[currentRow].height = maxRowHeight;
            rows[currentRow].top = offsetFromTop;
            currentRow++;
            if (currentRow >= rows.size()) {
                currentRow = static_cast<int>(rows.size()) - 1;
            }
            offsetFromTop += maxRowHeight + rowGap;
            positionInRow = 0;
            maxRowHeight = 0;
        }
        QStyleOptionViewItem viewItemOption;
        view->initViewItemOption(&viewItemOption);

        const int itemHeight = view->itemDelegate()->sizeHint(viewItemOption, item).height();
        if (itemHeight > maxRowHeight) {
            maxRowHeight = itemHeight;
        }
        rows[currentRow].items.append(item);
        positionInRow++;
    }
    rows[currentRow].height = maxRowHeight;
    rows[currentRow].top = offsetFromTop;
}

QPair<int, int> VisualGroup::positionOf(const QModelIndex& index) const
{
    int y = 0;
    for (const auto& row : rows) {
        for (int x = 0; x < row.items.size(); x++) {
            if (row.items[x] == index) {
                return qMakePair(x, y);
            }
        }
        y++;
    }
    qWarning() << "Item" << index.row() << index.data(Qt::DisplayRole).toString() << "not found in visual group" << text;
    return qMakePair(0, 0);
}

int VisualGroup::rowTopOf(const QModelIndex& index) const
{
    if (rows.isEmpty()) {
        return 0;
    }
    const auto position = positionOf(index);
    const int rowIdx = qBound(0, position.second, static_cast<int>(rows.size()) - 1);
    return rows[rowIdx].top;
}

int VisualGroup::rowHeightOf(const QModelIndex& index) const
{
    if (rows.isEmpty()) {
        return 0;
    }
    const auto position = positionOf(index);
    const int rowIdx = qBound(0, position.second, static_cast<int>(rows.size()) - 1);
    return rows[rowIdx].height;
}

VisualGroup::HitResults VisualGroup::hitScan(const QPoint& pos) const
{
    VisualGroup::HitResults results = VisualGroup::NoHit;
    const int yStart = verticalPosition();
    const int bodyStart = yStart + headerHeight();
    const int bodyEnd = bodyStart + contentHeight();
    const int y = pos.y();

    if (y < yStart) {
        results = VisualGroup::NoHit;
    } else if (y < bodyStart) {
        results = VisualGroup::HeaderHit;
        const QRect hitRect(view->m_leftMargin, yStart, qMax(0, view->width() - view->m_leftMargin - view->m_rightMargin), headerHeight());
        if (hitRect.contains(pos)) {
            results |= VisualGroup::CheckboxHit;
        }
    } else if (y < bodyEnd) {
        results |= VisualGroup::BodyHit;
    }
    return results;
}

void VisualGroup::drawHeader(QPainter* painter, const QStyleOptionViewItem& option) const
{
    const DesignTokens& tokens = DesignTokens::current();
    const QString& iconKey = APPLICATION->instances()->getGroupIconKey(text);
    const bool hasIcon = !iconKey.isEmpty();

    const int hHeight = headerHeight();
    const QRect headerRect(option.rect.left(), option.rect.top(), option.rect.width(), hHeight);
    const int centerY = headerRect.center().y();

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);

    // Subtle drop-target highlight when dragging an instance over this group
    if (isDropTarget) {
        const qreal r = static_cast<qreal>(qMin(tokens.controlRadius(), 6));
        painter->setPen(QPen(tokens.accent, 1.0));
        painter->setBrush(tokens.accentSoft);
        painter->drawRoundedRect(QRectF(headerRect).adjusted(0.5, 2.5, -0.5, -2.5), r, r);
    }

    int cursorX = headerRect.left() + 4;

    // 1. Crisp 1.5px stroke collapse chevron, rotated smoothly by expandFactor
    {
        constexpr qreal arm = 3.5;
        const qreal angleDeg = (1.0 - std::clamp(expandFactor, 0.0, 1.0)) * -90.0;
        const QPointF pivot(cursorX + 8.0, static_cast<qreal>(centerY));

        painter->save();
        painter->translate(pivot);
        painter->rotate(angleDeg);
        QPen chevPen(isHovered || isDropTarget ? tokens.textPrimary : tokens.textSecondary, 1.5, Qt::SolidLine, Qt::RoundCap,
                     Qt::RoundJoin);
        painter->setPen(chevPen);
        QPolygonF chevron;
        chevron << QPointF(-arm, -arm * 0.5) << QPointF(0.0, arm * 0.5) << QPointF(arm, -arm * 0.5);
        painter->drawPolyline(chevron);
        painter->restore();

        cursorX += 20;
    }

    // 2. Optional group icon (16px)
    if (hasIcon) {
        constexpr int iconSize = 16;
        const QRect iconRect(cursorX, centerY - iconSize / 2, iconSize, iconSize);
        QIcon icon = APPLICATION->icons()->getIcon(iconKey);
        icon.paint(painter, iconRect, Qt::AlignCenter);
        cursorX += iconSize + 8;
    }

    // 3. Group title (QFont::Medium, normal sentence/user case, never uppercase tracked)
    QFont titleFont = option.font;
    if (!tokens.fontFamily.isEmpty()) {
        titleFont.setFamily(tokens.fontFamily);
    }
    if (tokens.fontSize >= 9 && tokens.fontSize <= 16) {
        titleFont.setPointSize(tokens.fontSize);
    }
    titleFont.setWeight(QFont::Medium);
    titleFont.setItalic(false);

    const QFontMetrics titleFm(titleFont);
    const QString textToDraw = text.isEmpty() ? QObject::tr("Ungrouped") : text;
    const int titleWidth = titleFm.horizontalAdvance(textToDraw);

    painter->setFont(titleFont);
    painter->setPen(isDropTarget ? tokens.accent : (isHovered ? tokens.textPrimary : tokens.textPrimary));
    const QRect textRect(cursorX, headerRect.top(), qMin(titleWidth + 4, qMax(24, headerRect.right() - cursorX - 48)), hHeight);
    painter->drawText(textRect, Qt::AlignLeft | Qt::AlignVCenter, titleFm.elidedText(textToDraw, Qt::ElideRight, textRect.width()));
    cursorX += qMin(titleWidth, textRect.width()) + 8;

    // 4. Item count badge in muted tabular text
    if (totalItems > 0 && cursorX + 20 < headerRect.right()) {
        QFont countFont = option.font;
        if (!tokens.monoFontFamily.isEmpty()) {
            countFont.setFamily(tokens.monoFontFamily);
        }
        const int basePt = (tokens.fontSize >= 9 && tokens.fontSize <= 16) ? tokens.fontSize : option.font.pointSize();
        if (basePt > 0) {
            countFont.setPointSize(qMax(9, basePt - 1));
        } else {
            countFont.setPixelSize(11);
        }
        countFont.setWeight(QFont::Normal);
        countFont.setItalic(false);

        const QFontMetrics countFm(countFont);
        const QString countText = QString::number(totalItems);
        const int countW = countFm.horizontalAdvance(countText);
        painter->setFont(countFont);
        painter->setPen(tokens.textMuted);
        painter->drawText(QRect(cursorX, headerRect.top(), countW + 4, hHeight), Qt::AlignLeft | Qt::AlignVCenter, countText);
        cursorX += countW + 12;
    } else {
        cursorX += 4;
    }

    // 5. Crisp 1px hairline rule across remaining width
    const int lineEnd = headerRect.right() - 4;
    if (cursorX < lineEnd) {
        painter->setRenderHint(QPainter::Antialiasing, false);
        painter->setPen(QPen(isDropTarget ? tokens.accent : tokens.hairline, 1));
        painter->drawLine(cursorX, centerY, lineEnd, centerY);
    }

    painter->restore();
}

int VisualGroup::totalHeight() const
{
    return headerHeight() + contentHeight();
}

int VisualGroup::headerHeight()
{
    const DesignTokens& tokens = DesignTokens::current();
    switch (tokens.density) {
        case UiDensity::Compact:
            return 32;
        case UiDensity::Spacious:
            return 40;
        case UiDensity::Cozy:
        default:
            return 36;
    }
}

int VisualGroup::fullContentHeight() const
{
    if (rows.isEmpty()) {
        return 0;
    }
    const auto& last = rows[numRows() - 1];
    return last.top + last.height;
}

int VisualGroup::contentHeight() const
{
    const int full = fullContentHeight();
    if (full <= 0) {
        return 0;
    }
    const qreal clamped = std::clamp(expandFactor, 0.0, 1.0);
    if (clamped <= 0.001) {
        return 0;
    }
    if (clamped >= 0.999) {
        return full;
    }
    return qRound(static_cast<qreal>(full) * clamped);
}

int VisualGroup::numRows() const
{
    return static_cast<int>(rows.size());
}

int VisualGroup::verticalPosition() const
{
    return m_verticalPosition;
}

QList<QModelIndex> VisualGroup::items() const
{
    QList<QModelIndex> indices;
    if (!view || !view->model()) {
        return indices;
    }
    const int count = view->model()->rowCount();
    for (int i = 0; i < count; ++i) {
        const QModelIndex index = view->model()->index(i, 0);
        if (index.data(InstanceViewRoles::GroupRole).toString() == text) {
            indices.append(index);
        }
    }
    return indices;
}
