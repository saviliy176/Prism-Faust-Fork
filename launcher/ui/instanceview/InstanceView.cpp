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

#include "InstanceView.h"

#include <QAccessible>
#include <QApplication>
#include <QCache>
#include <QDrag>
#include <QFont>
#include <QFontMetrics>
#include <QListView>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPersistentModelIndex>
#include <QScrollBar>
#include <QVariantAnimation>
#include <QtMath>
#include <algorithm>

#include "InstanceDelegate.h"
#include "VisualGroup.h"
#include "ui/motion/GroupAnimator.h"
#include "ui/motion/MotionSystem.h"
#include "ui/themes/CatPainter.h"
#include "ui/themes/DesignTokens.h"
#include "ui/themes/ThemeManager.h"

#include <Application.h>
#include <InstanceList.h>

namespace {

int snapGrid4(int value)
{
    return ((value + 2) / 4) * 4;
}

void drawKeycapBadge(QPainter* painter, const QRect& rect, const QString& label, const DesignTokens& tokens)
{
    const int r = qMin(tokens.controlRadius(), 6);
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setBrush(tokens.raisedBg);
    painter->setPen(QPen(tokens.hairlineStrong, 1.0));
    painter->drawRoundedRect(QRectF(rect).adjusted(0.5, 0.5, -0.5, -0.5), static_cast<qreal>(r), static_cast<qreal>(r));
    painter->setPen(tokens.textSecondary);
    painter->drawText(rect, Qt::AlignCenter, label);
    painter->restore();
}

}  // namespace

InstanceView::InstanceView(QWidget* parent) : QAbstractItemView(parent), m_groupAnimator(new GroupAnimator(this))
{
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    setAcceptDrops(true);
    setAutoScroll(true);
    setMouseTracking(true);
    viewport()->setMouseTracking(true);

    setPaintCat(APPLICATION->settings()->get("TheCat").toBool());

    connect(verticalScrollBar(), &QScrollBar::valueChanged, viewport(), QOverload<>::of(&QWidget::update));
    connect(horizontalScrollBar(), &QScrollBar::valueChanged, viewport(), QOverload<>::of(&QWidget::update));

    connect(m_groupAnimator, &GroupAnimator::frameUpdated, this, [this](const QString& groupKey, qreal progress) {
        if (VisualGroup* grp = category(groupKey)) {
            grp->expandFactor = progress;
            m_geometryCache.clear();
            updateScrollbar();
            viewport()->update();
        }
    });

    m_hoverAnim = new QVariantAnimation(this);
    m_hoverAnim->setStartValue(0.0);
    m_hoverAnim->setEndValue(1.0);
    connect(m_hoverAnim, &QVariantAnimation::valueChanged, this, [this](const QVariant& value) {
        const qreal t = std::clamp(value.toReal(), 0.0, 1.0);
        if (auto* delegate = qobject_cast<ListViewDelegate*>(itemDelegate())) {
            if (m_hoveredIndex.isValid()) {
                delegate->setHoverProgress(m_hoveredIndex, t);
            }
            if (m_prevHoveredIndex.isValid() && m_prevHoveredIndex != m_hoveredIndex) {
                delegate->setHoverProgress(m_prevHoveredIndex, 1.0 - t);
            }
        }
        viewport()->update();
    });
    connect(m_hoverAnim, &QVariantAnimation::finished, this, [this] {
        if (auto* delegate = qobject_cast<ListViewDelegate*>(itemDelegate())) {
            if (m_prevHoveredIndex.isValid() && m_prevHoveredIndex != m_hoveredIndex) {
                delegate->setHoverProgress(m_prevHoveredIndex, 0.0);
            }
        }
        m_prevHoveredIndex = QModelIndex();
    });

    applyDesignTokens(DesignTokens::current());
}

InstanceView::~InstanceView()
{
    qDeleteAll(m_groups);
    m_groups.clear();
    if (m_cat) {
        m_cat->deleteLater();
    }
}

void InstanceView::applyDesignTokens(const DesignTokens& tokens)
{
    m_isListMode = (tokens.cardMode == InstanceCardMode::List);
    m_leftMargin = tokens.padLg();
    m_rightMargin = tokens.padLg();
    m_bottomMargin = tokens.padLg();
    m_categoryMargin = (tokens.density == UiDensity::Compact) ? 8 : (tokens.density == UiDensity::Spacious ? 16 : 12);

    if (m_isListMode) {
        m_spacing = (tokens.density == UiDensity::Compact) ? 4 : 4;
    } else if (tokens.cardMode == InstanceCardMode::CompactGrid) {
        m_spacing = (tokens.density == UiDensity::Spacious) ? 12 : 8;
    } else {
        m_spacing = (tokens.density == UiDensity::Compact) ? 8 : 12;
    }

    const int baseCardW = snapGrid4(qBound(112, tokens.cardWidth, 220));
    m_itemWidth = (tokens.cardMode == InstanceCardMode::CompactGrid) ? snapGrid4(qMax(108, baseCardW - 20)) : baseCardW;
    m_currentItemsPerRow = calculateItemsPerRow();
    m_geometryCache.clear();

    if (model()) {
        updateGeometries();
    } else {
        viewport()->update();
    }
}

void InstanceView::setFilteredEmpty(bool filtered)
{
    if (m_isFilteredEmpty != filtered) {
        m_isFilteredEmpty = filtered;
        viewport()->update();
    }
}

void InstanceView::setModel(QAbstractItemModel* model)
{
    QAbstractItemView::setModel(model);
    if (model) {
        connect(model, &QAbstractItemModel::modelReset, this, &InstanceView::modelReset);
        connect(model, &QAbstractItemModel::rowsRemoved, this, &InstanceView::rowsRemoved);
    }
}

void InstanceView::dataChanged([[maybe_unused]] const QModelIndex& topLeft,
                               [[maybe_unused]] const QModelIndex& bottomRight,
                               [[maybe_unused]] const QList<int>& roles)
{
    scheduleDelayedItemsLayout();
}

void InstanceView::rowsInserted([[maybe_unused]] const QModelIndex& parent, [[maybe_unused]] int start, [[maybe_unused]] int end)
{
    scheduleDelayedItemsLayout();
}

void InstanceView::rowsAboutToBeRemoved([[maybe_unused]] const QModelIndex& parent, [[maybe_unused]] int start, [[maybe_unused]] int end)
{
    scheduleDelayedItemsLayout();
}

void InstanceView::modelReset()
{
    m_hoveredIndex = QModelIndex();
    m_prevHoveredIndex = QModelIndex();
    if (auto* delegate = qobject_cast<ListViewDelegate*>(itemDelegate())) {
        delegate->clearHoverProgress();
    }
    scheduleDelayedItemsLayout();
}

void InstanceView::rowsRemoved()
{
    scheduleDelayedItemsLayout();
}

void InstanceView::currentChanged(const QModelIndex& current, const QModelIndex& previous)
{
    QAbstractItemView::currentChanged(current, previous);
#ifndef QT_NO_ACCESSIBILITY
    if (QAccessible::isActive() && current.isValid()) {
        QAccessibleEvent event(this, QAccessible::Focus);
        event.setChild(current.row());
        QAccessible::updateAccessibility(&event);
    }
#endif /* !QT_NO_ACCESSIBILITY */
}

class LocaleString : public QString {
   public:
    LocaleString(const char* s) : QString(s) {}
    LocaleString(const QString& s) : QString(s) {}
};

inline bool operator<(const LocaleString& lhs, const LocaleString& rhs)
{
    return (QString::localeAwareCompare(lhs, rhs) < 0);
}

void InstanceView::updateScrollbar()
{
    const int previousScroll = verticalScrollBar()->value();
    if (m_groups.isEmpty()) {
        verticalScrollBar()->setRange(0, 0);
    } else {
        int totalHeight = m_categoryMargin;
        int itemScroll = 0;
        for (auto* cat : m_groups) {
            cat->m_verticalPosition = totalHeight;
            totalHeight += cat->totalHeight() + m_categoryMargin;
            if (!itemScroll && cat->contentHeight() > 0 && cat->numRows() > 0) {
                itemScroll = cat->contentHeight() / cat->numRows();
            }
        }
        if (itemScroll <= 0) {
            itemScroll = 64;
        }

        totalHeight += m_bottomMargin;
        verticalScrollBar()->setSingleStep(qMax(16, itemScroll / 2));
        const int rowsPerPage = qMax(viewport()->height() / itemScroll, 1);
        verticalScrollBar()->setPageStep(rowsPerPage * itemScroll);

        verticalScrollBar()->setRange(0, qMax(0, totalHeight - viewport()->height()));
    }

    verticalScrollBar()->setValue(qMin(previousScroll, verticalScrollBar()->maximum()));
}

void InstanceView::updateGeometries()
{
    if (!model()) {
        return;
    }

    m_geometryCache.clear();
    m_currentItemsPerRow = calculateItemsPerRow();

    QMap<LocaleString, VisualGroup*> cats;

    const int rowCount = model()->rowCount();
    for (int i = 0; i < rowCount; ++i) {
        const QString groupName = model()->index(i, 0).data(InstanceViewRoles::GroupRole).toString();
        if (!cats.contains(groupName)) {
            VisualGroup* old = this->category(groupName);
            VisualGroup* cat = old ? new VisualGroup(old) : new VisualGroup(groupName, this);
            if (!old && m_fVisibility) {
                cat->collapsed = m_fVisibility(groupName);
                cat->expandFactor = cat->collapsed ? 0.0 : 1.0;
            } else {
                cat->expandFactor = m_groupAnimator->expandProgress(groupName, cat->collapsed);
            }
            cat->isHovered = (groupName == m_hoveredGroupName);
            cat->isDropTarget = (groupName == m_dropGroupName && !m_dropGroupName.isNull());
            cats.insert(groupName, cat);
            cat->update();
        }
    }

    qDeleteAll(m_groups);
    m_groups = cats.values();
    updateScrollbar();
    viewport()->update();
}

bool InstanceView::isIndexHidden(const QModelIndex& index) const
{
    const VisualGroup* cat = category(index);
    if (cat) {
        return cat->collapsed && cat->expandFactor <= 0.001;
    }
    return false;
}

VisualGroup* InstanceView::category(const QModelIndex& index) const
{
    return category(index.data(InstanceViewRoles::GroupRole).toString());
}

VisualGroup* InstanceView::category(const QString& cat) const
{
    for (auto* group : m_groups) {
        if (group->text == cat) {
            return group;
        }
    }
    return nullptr;
}

VisualGroup* InstanceView::categoryAt(const QPoint& pos, VisualGroup::HitResults& result) const
{
    for (auto* group : m_groups) {
        result = group->hitScan(pos);
        if (result != VisualGroup::NoHit) {
            return group;
        }
    }
    result = VisualGroup::NoHit;
    return nullptr;
}

QString InstanceView::groupNameAt(const QPoint& point)
{
    executeDelayedItemsLayout();

    VisualGroup::HitResults hitResult;
    auto* group = categoryAt(point + offset(), hitResult);
    if (group && (hitResult & (VisualGroup::HeaderHit | VisualGroup::BodyHit))) {
        return group->text;
    }
    return QString();
}

int InstanceView::calculateItemsPerRow() const
{
    if (m_isListMode) {
        return 1;
    }
    const int avail = contentWidth();
    const int step = itemWidth() + m_spacing;
    if (step <= 0) {
        return 1;
    }
    return qMax(1, qFloor(static_cast<qreal>(avail + m_spacing) / static_cast<qreal>(step)));
}

int InstanceView::contentWidth() const
{
    const int w = viewport() ? viewport()->width() : width();
    return qMax(100, w - m_leftMargin - m_rightMargin);
}

int InstanceView::itemWidth() const
{
    if (m_isListMode) {
        return contentWidth();
    }
    return m_itemWidth;
}

void InstanceView::updateHoverTarget(const QModelIndex& newIndex, const QString& newGroup)
{
    bool changed = false;

    if (newGroup != m_hoveredGroupName) {
        m_hoveredGroupName = newGroup;
        for (auto* grp : m_groups) {
            grp->isHovered = (!m_hoveredGroupName.isNull() && grp->text == m_hoveredGroupName);
        }
        changed = true;
    }

    if (newIndex != m_hoveredIndex) {
        m_prevHoveredIndex = m_hoveredIndex;
        m_hoveredIndex = newIndex;

        m_hoverAnim->stop();
        if (MotionSystem::shouldAnimate()) {
            m_hoverAnim->setDuration(MotionSystem::durationMs(MotionKind::HoverPress));
            m_hoverAnim->setEasingCurve(MotionSystem::easing());
            m_hoverAnim->setStartValue(0.0);
            m_hoverAnim->setEndValue(1.0);
            m_hoverAnim->start();
        } else {
            if (auto* delegate = qobject_cast<ListViewDelegate*>(itemDelegate())) {
                if (m_prevHoveredIndex.isValid()) {
                    delegate->setHoverProgress(m_prevHoveredIndex, 0.0);
                }
                if (m_hoveredIndex.isValid()) {
                    delegate->setHoverProgress(m_hoveredIndex, 1.0);
                }
            }
            m_prevHoveredIndex = QModelIndex();
        }
        changed = true;
    }

    if (changed) {
        viewport()->update();
    }
}

void InstanceView::updateDropTarget(const QPoint& geometryPos)
{
    VisualGroup::HitResults hitResult;
    VisualGroup* group = categoryAt(geometryPos, hitResult);
    const QString nextDrop = (group && hitResult != VisualGroup::NoHit) ? group->text : QString();
    const bool hasTarget = (group != nullptr && hitResult != VisualGroup::NoHit);

    if ((hasTarget && nextDrop != m_dropGroupName) || (!hasTarget && !m_dropGroupName.isNull())) {
        m_dropGroupName = hasTarget ? nextDrop : QString();
        for (auto* grp : m_groups) {
            grp->isDropTarget = (hasTarget && grp->text == m_dropGroupName);
        }
        viewport()->update();
    }
}

void InstanceView::mousePressEvent(QMouseEvent* event)
{
    executeDelayedItemsLayout();

    const QPoint visualPos = event->position().toPoint();
    const QPoint geometryPos = visualPos + offset();

    const QPersistentModelIndex index = indexAt(visualPos);

    m_pressedIndex = index;
    m_pressedAlreadySelected = selectionModel() && selectionModel()->isSelected(m_pressedIndex);
    m_pressedPosition = geometryPos;
    m_pressedCategory = nullptr;

    if (event->button() == Qt::LeftButton) {
        VisualGroup::HitResults hitResult;
        m_pressedCategory = categoryAt(geometryPos, hitResult);
        if (m_pressedCategory && (hitResult & VisualGroup::CheckboxHit)) {
            setState(m_pressedCategory->collapsed ? ExpandingState : CollapsingState);
            event->accept();
            return;
        }
    }

    if (index.isValid() && (index.flags() & Qt::ItemIsEnabled)) {
        if (index != currentIndex()) {
            m_currentCursorColumn = -1;
        }
        const bool autoScroll = hasAutoScroll();
        setAutoScroll(false);
        selectionModel()->setCurrentIndex(index, QItemSelectionModel::NoUpdate);
        setAutoScroll(autoScroll);

        const QRect rect(visualPos, visualPos);
        setSelection(rect, QItemSelectionModel::ClearAndSelect);

        emit pressed(index);
    } else if (selectionModel()) {
        selectionModel()->select(QModelIndex(), QItemSelectionModel::Select);
    }
}

void InstanceView::mouseMoveEvent(QMouseEvent* event)
{
    executeDelayedItemsLayout();

    const QPoint visualPos = event->position().toPoint();
    const QPoint geometryPos = visualPos + offset();

    if (state() == ExpandingState || state() == CollapsingState) {
        return;
    }

    if (state() == DraggingState) {
        const QPoint topLeft = m_pressedPosition - offset();
        if ((topLeft - visualPos).manhattanLength() > QApplication::startDragDistance()) {
            m_pressedIndex = QModelIndex();
            startDrag(model()->supportedDragActions());
            setState(NoState);
            stopAutoScroll();
        }
        return;
    }

    // Track hover state smoothly when not pressing buttons
    if (event->buttons() == Qt::NoButton) {
        const QModelIndex hoverIdx = indexAt(visualPos);
        VisualGroup::HitResults hitResult;
        VisualGroup* hoverGroup = categoryAt(geometryPos, hitResult);
        const QString grpName = (hoverGroup && (hitResult & VisualGroup::HeaderHit)) ? hoverGroup->text : QString();
        if (hoverGroup && (hitResult & VisualGroup::HeaderHit)) {
            viewport()->setCursor(Qt::PointingHandCursor);
        } else {
            viewport()->unsetCursor();
        }
        updateHoverTarget(hoverIdx, (hoverGroup && (hitResult & VisualGroup::HeaderHit)) ? grpName : QString());
        return;
    }

    if (m_pressedIndex.isValid() && (state() != DragSelectingState) && (event->buttons() != Qt::NoButton) && !selectedIndexes().isEmpty()) {
        setState(DraggingState);
        return;
    }

    if ((event->buttons() & Qt::LeftButton) && selectionModel()) {
        setState(DragSelectingState);

        setSelection(QRect(visualPos, visualPos), QItemSelectionModel::ClearAndSelect);
        const QModelIndex index = indexAt(visualPos);

        if (index.isValid() && (index != selectionModel()->currentIndex()) && (index.flags() & Qt::ItemIsEnabled)) {
            selectionModel()->setCurrentIndex(index, QItemSelectionModel::NoUpdate);
        }
    }
}

void InstanceView::leaveEvent(QEvent* event)
{
    viewport()->unsetCursor();
    updateHoverTarget(QModelIndex(), QString());
    QAbstractItemView::leaveEvent(event);
}

void InstanceView::mouseReleaseEvent(QMouseEvent* event)
{
    executeDelayedItemsLayout();

    const QPoint visualPos = event->position().toPoint();
    const QPoint geometryPos = visualPos + offset();
    const QPersistentModelIndex index = indexAt(visualPos);

    VisualGroup::HitResults hitResult;

    if (event->button() == Qt::LeftButton && m_pressedCategory != nullptr && m_pressedCategory == categoryAt(geometryPos, hitResult)) {
        if (state() == ExpandingState || state() == CollapsingState) {
            const bool nowCollapsed = (state() == CollapsingState);
            const QString groupKey = m_pressedCategory->text;
            m_pressedCategory->collapsed = nowCollapsed;
            emit groupStateChanged(groupKey, nowCollapsed);

            m_groupAnimator->animateGroup(groupKey, nowCollapsed);
            if (!m_groupAnimator->isAnimating(groupKey)) {
                m_pressedCategory->expandFactor = nowCollapsed ? 0.0 : 1.0;
            }

            m_geometryCache.clear();
            updateScrollbar();
            viewport()->update();
            event->accept();
            m_pressedCategory = nullptr;
            setState(NoState);
            return;
        }
    }

    m_ctrlDragSelectionFlag = QItemSelectionModel::NoUpdate;
    m_pressedCategory = nullptr;
    setState(NoState);

    if (index == m_pressedIndex && index.isValid()) {
        if (event->button() == Qt::LeftButton) {
            emit clicked(index);
        }
        QStyleOptionViewItem option;
        initViewItemOption(&option);
        if (m_pressedAlreadySelected) {
            option.state |= QStyle::State_Selected;
        }
        if ((model()->flags(index) & Qt::ItemIsEnabled) &&
            style()->styleHint(QStyle::SH_ItemView_ActivateItemOnSingleClick, &option, this)) {
            emit activated(index);
        }
    }
}

void InstanceView::mouseDoubleClickEvent(QMouseEvent* event)
{
    executeDelayedItemsLayout();

    const QModelIndex index = indexAt(event->position().toPoint());
    if (!index.isValid() || !(index.flags() & Qt::ItemIsEnabled) || (m_pressedIndex != index)) {
        QMouseEvent me(QEvent::MouseButtonPress, event->position(), event->scenePosition(), event->globalPosition(), event->button(),
                       event->buttons(), event->modifiers());
        mousePressEvent(&me);
        return;
    }

    const QPersistentModelIndex persistent = index;
    emit doubleClicked(persistent);

    QStyleOptionViewItem option;
    initViewItemOption(&option);
    if ((model()->flags(index) & Qt::ItemIsEnabled) && !style()->styleHint(QStyle::SH_ItemView_ActivateItemOnSingleClick, &option, this)) {
        emit activated(index);
    }
}

void InstanceView::setPaintCat(bool visible)
{
    if (m_cat) {
        disconnect(m_cat, &CatPainter::updateFrame, this, nullptr);
        delete m_cat;
        m_cat = nullptr;
    }
    if (visible) {
        m_cat = new CatPainter(APPLICATION->themeManager()->getCatPack(), this);
        connect(m_cat, &CatPainter::updateFrame, this, [this] { viewport()->update(); });
    }
}

void InstanceView::paintEvent(QPaintEvent* event)
{
    executeDelayedItemsLayout();

    QPainter painter(this->viewport());
    const DesignTokens& tokens = DesignTokens::current();

    if (m_cat) {
        m_cat->paint(&painter, this->viewport()->rect());
    }

    QStyleOptionViewItem option;
    initViewItemOption(&option);
    option.widget = this;

    if (!model() || model()->rowCount() == 0) {
        painter.save();
        painter.setRenderHint(QPainter::Antialiasing, true);

        const QRect bounds = viewport()->rect();
        const int cardW = qMin(360, qMax(240, bounds.width() - 48));
        const int cardH = tokens.showKeycaps ? 144 : 116;
        QRect cardRect(0, 0, cardW, cardH);
        cardRect.moveCenter(bounds.center());

        if (event->rect().intersects(cardRect.adjusted(-4, -4, 4, 4))) {
            const qreal r = static_cast<qreal>(tokens.cardRadius());
            painter.setBrush(tokens.cardBg);
            painter.setPen(QPen(tokens.hairline, 1.0));
            painter.drawRoundedRect(QRectF(cardRect).adjusted(0.5, 0.5, -0.5, -0.5), r, r);

            QFont titleFont = font();
            if (!tokens.fontFamily.isEmpty()) {
                titleFont.setFamily(tokens.fontFamily);
            }
            const int basePt = (tokens.fontSize >= 9 && tokens.fontSize <= 16) ? tokens.fontSize : font().pointSize();
            if (basePt > 0) {
                titleFont.setPointSize(basePt + 3);
            }
            titleFont.setWeight(QFont::Medium);
            titleFont.setItalic(false);

            QFont bodyFont = font();
            if (!tokens.fontFamily.isEmpty()) {
                bodyFont.setFamily(tokens.fontFamily);
            }
            if (basePt > 0) {
                bodyFont.setPointSize(basePt);
            }
            bodyFont.setWeight(QFont::Normal);
            bodyFont.setItalic(false);

            const QString heading = m_isFilteredEmpty ? tr("No matching instances") : tr("No instances yet");
            const QString subtitle = m_isFilteredEmpty ? tr("Try a different search query.") : tr("Add an instance to get started.");

            const QRect titleRect(cardRect.left() + 24, cardRect.top() + 24, cardRect.width() - 48, 28);
            painter.setFont(titleFont);
            painter.setPen(tokens.textPrimary);
            painter.drawText(titleRect, Qt::AlignCenter, heading);

            const QRect subRect(cardRect.left() + 24, titleRect.bottom() + 8, cardRect.width() - 48, 24);
            painter.setFont(bodyFont);
            painter.setPen(tokens.textSecondary);
            painter.drawText(subRect, Qt::AlignCenter, subtitle);

            if (tokens.showKeycaps) {
                QFont capFont = font();
                if (!tokens.monoFontFamily.isEmpty()) {
                    capFont.setFamily(tokens.monoFontFamily);
                }
                capFont.setPixelSize(11);
                capFont.setWeight(QFont::Normal);
                capFont.setItalic(false);
                painter.setFont(capFont);

                const QFontMetrics capFm(capFont);
                const QString keyText = m_isFilteredEmpty ? QStringLiteral("Esc") : QStringLiteral("Ctrl+N");
                const QString actionText = m_isFilteredEmpty ? tr("Clear search") : tr("Add instance");
                const int keyW = capFm.horizontalAdvance(keyText) + 12;
                const int actionW = QFontMetrics(bodyFont).horizontalAdvance(actionText);
                const int totalW = keyW + 8 + actionW;
                const int startX = cardRect.center().x() - totalW / 2;
                const int capY = subRect.bottom() + 16;

                drawKeycapBadge(&painter, QRect(startX, capY, keyW, 20), keyText, tokens);
                painter.setFont(bodyFont);
                painter.setPen(tokens.textMuted);
                painter.drawText(QRect(startX + keyW + 8, capY, actionW + 4, 20), Qt::AlignLeft | Qt::AlignVCenter, actionText);
            }
        }

        painter.restore();
        return;
    }

    const int wpWidth = viewport()->width();
    const int vOff = verticalOffset();

    for (auto* cat : m_groups) {
        const int y = cat->verticalPosition() - vOff;
        const int headerH = VisualGroup::headerHeight();
        const int bodyH = cat->contentHeight();
        const int totalH = headerH + bodyH;

        if (y + totalH < 0 || y > viewport()->height()) {
            continue;
        }

        QStyleOptionViewItem hdrOpt = option;
        hdrOpt.rect = QRect(m_leftMargin, y, qMax(0, wpWidth - m_leftMargin - m_rightMargin), totalH);
        cat->drawHeader(&painter, hdrOpt);

        if (bodyH <= 0) {
            continue;
        }

        // Clip group items to the animated body rect so collapse/expand glides smoothly
        painter.save();
        const QRect bodyClip(0, y + headerH, wpWidth, bodyH + 4);
        painter.setClipRect(bodyClip.intersected(event->rect()));

        for (const auto& row : cat->rows) {
            for (const QModelIndex& index : row.items) {
                const QRect itemRect = visualRect(index);
                if (!itemRect.intersects(bodyClip) || !itemRect.intersects(event->rect())) {
                    continue;
                }

                QStyleOptionViewItem itemOpt = option;
                const Qt::ItemFlags flags = index.flags();
                itemOpt.rect = itemRect;
                itemOpt.features |= QStyleOptionViewItem::WrapText;

                const bool isSelected = (flags & Qt::ItemIsSelectable) && selectionModel() && selectionModel()->isSelected(index);
                if (isSelected) {
                    itemOpt.state |= QStyle::State_Selected;
                } else {
                    itemOpt.state &= ~QStyle::State_Selected;
                }
                if (index == currentIndex()) {
                    itemOpt.state |= QStyle::State_HasFocus;
                } else {
                    itemOpt.state &= ~QStyle::State_HasFocus;
                }
                if (index == m_hoveredIndex) {
                    itemOpt.state |= QStyle::State_MouseOver;
                } else {
                    itemOpt.state &= ~QStyle::State_MouseOver;
                }
                if (!(flags & Qt::ItemIsEnabled)) {
                    itemOpt.state &= ~QStyle::State_Enabled;
                }

                itemDelegate()->paint(&painter, itemOpt, index);
            }
        }

        painter.restore();
    }
}

void InstanceView::resizeEvent(QResizeEvent* event)
{
    QAbstractItemView::resizeEvent(event);
    const int newItemsPerRow = calculateItemsPerRow();
    if (m_isListMode || newItemsPerRow != m_currentItemsPerRow) {
        m_currentCursorColumn = -1;
        m_currentItemsPerRow = newItemsPerRow;
        updateGeometries();
    } else {
        updateScrollbar();
    }
}

void InstanceView::dragEnterEvent(QDragEnterEvent* event)
{
    executeDelayedItemsLayout();

    if (!isDragEventAccepted(event)) {
        return;
    }
    m_lastDragPosition = event->position().toPoint() + offset();
    if (event->source() == this) {
        updateDropTarget(m_lastDragPosition);
    }
    viewport()->update();
    event->accept();
}

void InstanceView::dragMoveEvent(QDragMoveEvent* event)
{
    executeDelayedItemsLayout();

    if (!isDragEventAccepted(event)) {
        return;
    }
    m_lastDragPosition = event->position().toPoint() + offset();
    if (event->source() == this) {
        updateDropTarget(m_lastDragPosition);
    }
    viewport()->update();
    event->accept();
}

void InstanceView::dragLeaveEvent([[maybe_unused]] QDragLeaveEvent* event)
{
    executeDelayedItemsLayout();

    m_lastDragPosition = QPoint();
    m_dropGroupName = QString();
    for (auto* grp : m_groups) {
        grp->isDropTarget = false;
    }
    viewport()->update();
}

void InstanceView::dropEvent(QDropEvent* event)
{
    executeDelayedItemsLayout();

    m_lastDragPosition = QPoint();
    m_dropGroupName = QString();
    for (auto* grp : m_groups) {
        grp->isDropTarget = false;
    }

    stopAutoScroll();
    setState(NoState);

    const auto* mimedata = event->mimeData();

    if (event->source() == this) {
        if (event->possibleActions() & Qt::MoveAction) {
            const auto dropPos = rowDropPos(event->position().toPoint());
            const VisualGroup* group = dropPos.first;
            const auto hitResult = dropPos.second;

            if (!group || hitResult == VisualGroup::HitResult::NoHit) {
                viewport()->update();
                return;
            }
            const auto instanceId = QString::fromUtf8(mimedata->data("application/x-instanceid"));
            auto* instanceList = APPLICATION->instances();
            instanceList->setInstanceGroup(instanceId, group->text);
            event->setDropAction(Qt::MoveAction);
            event->accept();

            updateGeometries();
            viewport()->update();
        }
        return;
    }

    if (!mimedata) {
        return;
    }

    if (mimedata->hasUrls()) {
        const auto urls = mimedata->urls();
        event->accept();
        emit droppedURLs(urls);
    }
}

void InstanceView::startDrag(Qt::DropActions supportedActions)
{
    executeDelayedItemsLayout();

    const QModelIndexList indexes = selectionModel()->selectedIndexes();
    if (indexes.isEmpty()) {
        return;
    }

    QMimeData* mimeData = model()->mimeData(indexes);
    if (!mimeData) {
        return;
    }
    QRect rect;
    const QPixmap pixmap = renderToPixmap(indexes, &rect);
    auto* drag = new QDrag(this);
    drag->setPixmap(pixmap);
    drag->setMimeData(mimeData);
    drag->setHotSpot(m_pressedPosition - rect.topLeft());
    Qt::DropAction defaultDropAction = Qt::IgnoreAction;
    if (this->defaultDropAction() != Qt::IgnoreAction && (supportedActions & this->defaultDropAction())) {
        defaultDropAction = this->defaultDropAction();
    }
    drag->exec(supportedActions, defaultDropAction);
}

QRect InstanceView::visualRect(const QModelIndex& index) const
{
    const_cast<InstanceView*>(this)->executeDelayedItemsLayout();
    return geometryRect(index).translated(-offset());
}

QRect InstanceView::geometryRect(const QModelIndex& index) const
{
    const_cast<InstanceView*>(this)->executeDelayedItemsLayout();

    if (!index.isValid() || isIndexHidden(index) || index.column() > 0) {
        return QRect();
    }

    const int row = index.row();
    if (m_geometryCache.contains(row)) {
        return *m_geometryCache[row];
    }

    const VisualGroup* cat = category(index);
    if (!cat) {
        return QRect();
    }
    const QPair<int, int> pos = cat->positionOf(index);
    const int x = pos.first;

    QStyleOptionViewItem option;
    initViewItemOption(&option);

    QSize sz = itemDelegate()->sizeHint(option, index);
    if (m_isListMode) {
        sz.setWidth(contentWidth());
    } else {
        sz.setWidth(itemWidth());
    }

    QRect out;
    out.setTop(cat->verticalPosition() + VisualGroup::headerHeight() + cat->rowTopOf(index));
    out.setLeft(m_leftMargin + x * (itemWidth() + m_spacing));
    out.setSize(sz);
    m_geometryCache.insert(row, new QRect(out));
    return out;
}

QModelIndex InstanceView::indexAt(const QPoint& point) const
{
    const_cast<InstanceView*>(this)->executeDelayedItemsLayout();
    if (!model()) {
        return QModelIndex();
    }

    const int rowCount = model()->rowCount();
    for (int i = 0; i < rowCount; ++i) {
        const QModelIndex index = model()->index(i, 0);
        if (isIndexHidden(index)) {
            continue;
        }
        if (visualRect(index).contains(point)) {
            return index;
        }
    }
    return QModelIndex();
}

void InstanceView::setSelection(const QRect& rect, const QItemSelectionModel::SelectionFlags commands)
{
    executeDelayedItemsLayout();
    if (!model() || !selectionModel()) {
        return;
    }

    const int rowCount = model()->rowCount();
    for (int i = 0; i < rowCount; ++i) {
        const QModelIndex index = model()->index(i, 0);
        if (isIndexHidden(index)) {
            continue;
        }
        const QRect itemRect = visualRect(index);
        if (itemRect.intersects(rect)) {
            selectionModel()->select(index, commands);
            viewport()->update(itemRect);
        }
    }
}

QPixmap InstanceView::renderToPixmap(const QModelIndexList& indices, QRect* r) const
{
    Q_ASSERT(r);
    const auto paintPairs = draggablePaintPairs(indices, r);
    if (paintPairs.isEmpty()) {
        return QPixmap();
    }
    QPixmap pixmap(r->size());
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    QStyleOptionViewItem option;
    initViewItemOption(&option);
    option.state |= QStyle::State_Selected;
    for (const auto& pair : paintPairs) {
        option.rect = pair.first.translated(-r->topLeft());
        itemDelegate()->paint(&painter, option, pair.second);
    }
    return pixmap;
}

QList<std::pair<QRect, QModelIndex>> InstanceView::draggablePaintPairs(const QModelIndexList& indices, QRect* r) const
{
    Q_ASSERT(r);
    QRect& rect = *r;
    QList<std::pair<QRect, QModelIndex>> ret;
    for (const auto& index : indices) {
        const QRect current = geometryRect(index);
        ret.emplace_back(current, index);
        rect |= current;
    }
    return ret;
}

bool InstanceView::isDragEventAccepted([[maybe_unused]] QDropEvent* event)
{
    return true;
}

std::pair<VisualGroup*, VisualGroup::HitResults> InstanceView::rowDropPos(const QPoint& pos)
{
    VisualGroup::HitResults hitResult;
    auto* group = categoryAt(pos + offset(), hitResult);
    return std::make_pair(group, hitResult);
}

QPoint InstanceView::offset() const
{
    return QPoint(horizontalOffset(), verticalOffset());
}

QRegion InstanceView::visualRegionForSelection(const QItemSelection& selection) const
{
    QRegion region;
    if (!model()) {
        return region;
    }
    for (const auto& range : selection) {
        const int startRow = range.top();
        const int endRow = range.bottom();
        for (int row = startRow; row <= endRow; ++row) {
            const int startColumn = range.left();
            const int endColumn = range.right();
            for (int column = startColumn; column <= endColumn; ++column) {
                const QModelIndex index = model()->index(row, column, rootIndex());
                region += visualRect(index);
            }
        }
    }
    return region;
}

QModelIndex InstanceView::moveCursor(QAbstractItemView::CursorAction cursorAction, [[maybe_unused]] Qt::KeyboardModifiers modifiers)
{
    const auto current = currentIndex();
    if (!current.isValid()) {
        return current;
    }
    auto* cat = category(current);
    const int groupIndex = static_cast<int>(m_groups.indexOf(cat));
    if (groupIndex < 0 || !cat || cat->rows.isEmpty()) {
        return current;
    }

    const QPair<int, int> pos = cat->positionOf(current);
    int column = pos.first;
    int row = pos.second;
    if (m_currentCursorColumn < 0) {
        m_currentCursorColumn = column;
    }

    switch (cursorAction) {
        case MoveUp: {
            if (row == 0) {
                int prevGroupIndex = groupIndex - 1;
                while (prevGroupIndex >= 0) {
                    auto* prevGroup = m_groups[prevGroupIndex];
                    if (prevGroup->collapsed || prevGroup->rows.isEmpty()) {
                        prevGroupIndex--;
                        continue;
                    }
                    const int newRow = prevGroup->numRows() - 1;
                    const int newRowSize = prevGroup->rows[newRow].size();
                    if (newRowSize <= 0) {
                        prevGroupIndex--;
                        continue;
                    }
                    const int newColumn = qMin(m_currentCursorColumn, newRowSize - 1);
                    return prevGroup->rows[newRow][newColumn];
                }
            } else {
                const int newRow = row - 1;
                const int newRowSize = cat->rows[newRow].size();
                const int newColumn = qMin(m_currentCursorColumn, newRowSize - 1);
                return cat->rows[newRow][newColumn];
            }
            return current;
        }
        case MoveDown: {
            if (row == cat->rows.size() - 1) {
                int nextGroupIndex = groupIndex + 1;
                while (nextGroupIndex < m_groups.size()) {
                    auto* nextGroup = m_groups[nextGroupIndex];
                    if (nextGroup->collapsed || nextGroup->rows.isEmpty()) {
                        nextGroupIndex++;
                        continue;
                    }
                    const int newRowSize = nextGroup->rows[0].size();
                    if (newRowSize <= 0) {
                        nextGroupIndex++;
                        continue;
                    }
                    const int newColumn = qMin(m_currentCursorColumn, newRowSize - 1);
                    return nextGroup->rows[0][newColumn];
                }
            } else {
                const int newRow = row + 1;
                const int newRowSize = cat->rows[newRow].size();
                const int newColumn = qMin(m_currentCursorColumn, newRowSize - 1);
                return cat->rows[newRow][newColumn];
            }
            return current;
        }
        case MoveLeft: {
            if (column > 0) {
                m_currentCursorColumn = column - 1;
                return cat->rows[row][column - 1];
            }
            if (row > 0) {
                row -= 1;
                const int newRowSize = cat->rows[row].size();
                m_currentCursorColumn = newRowSize - 1;
                return cat->rows[row][m_currentCursorColumn];
            }
            int prevGroupIndex = groupIndex - 1;
            while (prevGroupIndex >= 0) {
                auto* prevGroup = m_groups[prevGroupIndex];
                if (prevGroup->collapsed || prevGroup->rows.isEmpty()) {
                    prevGroupIndex--;
                    continue;
                }
                const int lastRow = prevGroup->numRows() - 1;
                const int lastCol = prevGroup->rows[lastRow].size() - 1;
                if (lastCol < 0) {
                    prevGroupIndex--;
                    continue;
                }
                m_currentCursorColumn = lastCol;
                return prevGroup->rows[lastRow][lastCol];
            }
            return current;
        }
        case MoveRight: {
            if (column < cat->rows[row].size() - 1) {
                m_currentCursorColumn = column + 1;
                return cat->rows[row][column + 1];
            }
            if (row < cat->rows.size() - 1) {
                row += 1;
                m_currentCursorColumn = 0;
                return cat->rows[row][0];
            }
            int nextGroupIndex = groupIndex + 1;
            while (nextGroupIndex < m_groups.size()) {
                auto* nextGroup = m_groups[nextGroupIndex];
                if (nextGroup->collapsed || nextGroup->rows.isEmpty() || nextGroup->rows[0].size() <= 0) {
                    nextGroupIndex++;
                    continue;
                }
                m_currentCursorColumn = 0;
                return nextGroup->rows[0][0];
            }
            return current;
        }
        case MoveHome: {
            m_currentCursorColumn = 0;
            return cat->rows[row][0];
        }
        case MoveEnd: {
            const int last = cat->rows[row].size() - 1;
            m_currentCursorColumn = last;
            return cat->rows[row][last];
        }
        default:
            break;
    }
    return current;
}

int InstanceView::horizontalOffset() const
{
    return horizontalScrollBar()->value();
}

int InstanceView::verticalOffset() const
{
    return verticalScrollBar()->value();
}

void InstanceView::scrollContentsBy(int dx, int dy)
{
    scrollDirtyRegion(dx, dy);
    viewport()->scroll(dx, dy);
}

void InstanceView::scrollTo(const QModelIndex& index, ScrollHint hint)
{
    if (!index.isValid()) {
        return;
    }

    const QRect rect = visualRect(index);
    if (hint == EnsureVisible && viewport()->rect().contains(rect)) {
        viewport()->update(rect);
        return;
    }

    verticalScrollBar()->setValue(verticalScrollToValue(index, rect, hint));
}

int InstanceView::verticalScrollToValue([[maybe_unused]] const QModelIndex& index, const QRect& rect, QListView::ScrollHint hint) const
{
    const QRect area = viewport()->rect();
    const bool above = (hint == QListView::EnsureVisible && rect.top() < area.top());
    const bool below = (hint == QListView::EnsureVisible && rect.bottom() > area.bottom());

    int verticalValue = verticalScrollBar()->value();
    const QRect adjusted = rect.adjusted(-spacing(), -spacing(), spacing(), spacing());
    if (hint == QListView::PositionAtTop || above) {
        verticalValue += adjusted.top();
    } else if (hint == QListView::PositionAtBottom || below) {
        verticalValue += qMin(adjusted.top(), adjusted.bottom() - area.height() + 1);
    } else if (hint == QListView::PositionAtCenter) {
        verticalValue += adjusted.top() - ((area.height() - adjusted.height()) / 2);
    }
    return verticalValue;
}
