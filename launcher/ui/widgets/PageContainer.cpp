// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Prism Launcher - Minecraft Launcher
 *  Copyright (C) 2022 Sefa Eyeoglu <contact@scrumplex.net>
 *  Copyright (c) 2022 Jamie Mansfield <jmansfield@cadixdev.org>
 *  Copyright (C) 2023 TheKodeToad <TheKodeToad@proton.me>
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

#include "PageContainer.h"
#include "BuildConfig.h"
#include "PageContainer_p.h"

#include <QDialogButtonBox>
#include <QFontMetrics>
#include <QFrame>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QPainter>
#include <QPushButton>
#include <QSortFilterProxyModel>
#include <QStackedLayout>
#include <QStyledItemDelegate>
#include <QUrl>
#include <QVBoxLayout>
#include <utility>

#include "Application.h"
#include "DesktopServices.h"
#include "settings/SettingsObject.h"
#include "ui/motion/AnimatedStackedWidget.h"
#include "ui/themes/DesignTokens.h"
#include "ui/themes/ThemeManager.h"
#include "ui/widgets/IconLabel.h"

namespace {

constexpr int kSidebarIconSize = 18;

class PageRailDelegate : public QStyledItemDelegate {
   public:
    explicit PageRailDelegate(QObject* parent = nullptr) : QStyledItemDelegate(parent) {}

    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        const DesignTokens& tokens = DesignTokens::current();
        QFont f = option.font;
        if (!tokens.fontFamily.isEmpty()) {
            f.setFamily(tokens.fontFamily);
        }
        if (tokens.fontSize >= 9 && tokens.fontSize <= 16) {
            f.setPointSize(tokens.fontSize);
        }
        f.setWeight(QFont::Medium);
        f.setItalic(false);

        const QFontMetrics fm(f);
        const QString text = index.data(Qt::DisplayRole).toString();
        const int rowH = (tokens.density == UiDensity::Compact) ? 32 : (tokens.density == UiDensity::Spacious ? 40 : 36);
        const int padX = tokens.padMd();
        const int width = padX + kSidebarIconSize + 10 + fm.horizontalAdvance(text) + padX + 8;
        return QSize(qMax(156, width), rowH);
    }

    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        const DesignTokens& tokens = DesignTokens::current();
        QStyleOptionViewItem opt = option;
        initStyleOption(&opt, index);

        const bool selected = (opt.state & QStyle::State_Selected) != 0;
        const bool hovered = (opt.state & QStyle::State_MouseOver) != 0;
        const bool enabled = (opt.state & QStyle::State_Enabled) != 0;

        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);

        const qreal r = static_cast<qreal>(tokens.controlRadius());
        const QRectF itemRect = QRectF(opt.rect).adjusted(4.0, 1.0, -4.0, -1.0);

        if (selected) {
            painter->setBrush(tokens.selectedBg);
            painter->setPen(QPen(tokens.hairline, 1.0));
            painter->drawRoundedRect(itemRect.adjusted(0.5, 0.5, -0.5, -0.5), r, r);

            if (tokens.accentBar) {
                const qreal barH = qMax(12.0, itemRect.height() - 12.0);
                const QRectF barRect(itemRect.left() + 1.0, itemRect.center().y() - barH / 2.0, 2.0, barH);
                painter->setPen(Qt::NoPen);
                painter->setBrush(tokens.accent);
                painter->drawRoundedRect(barRect, 1.0, 1.0);
            }
        } else if (hovered && enabled) {
            painter->setBrush(tokens.hoverBg);
            painter->setPen(Qt::NoPen);
            painter->drawRoundedRect(itemRect, r, r);
        }

        const int padX = tokens.padMd();
        const int centerY = opt.rect.center().y();
        const int iconLeft = opt.rect.left() + padX;
        const QRect iconRect(iconLeft, centerY - kSidebarIconSize / 2, kSidebarIconSize, kSidebarIconSize);

        const QIcon::Mode iconMode = !enabled ? QIcon::Disabled : (selected ? QIcon::Active : QIcon::Normal);
        opt.icon.paint(painter, iconRect, Qt::AlignCenter, iconMode, selected ? QIcon::On : QIcon::Off);

        QFont f = opt.font;
        if (!tokens.fontFamily.isEmpty()) {
            f.setFamily(tokens.fontFamily);
        }
        if (tokens.fontSize >= 9 && tokens.fontSize <= 16) {
            f.setPointSize(tokens.fontSize);
        }
        f.setWeight(selected ? QFont::Medium : QFont::Normal);
        f.setItalic(false);

        const int textLeft = iconRect.right() + 10;
        const int textWidth = qMax(0, opt.rect.right() - padX - textLeft);
        const QRect textRect(textLeft, opt.rect.top(), textWidth, opt.rect.height());

        painter->setFont(f);
        painter->setPen(!enabled ? tokens.textMuted : (selected ? tokens.textPrimary : tokens.textSecondary));
        painter->drawText(textRect, Qt::AlignLeft | Qt::AlignVCenter, QFontMetrics(f).elidedText(opt.text, Qt::ElideRight, textWidth));

        painter->restore();
    }
};

}  // namespace

class PageEntryFilterModel : public QSortFilterProxyModel {
   public:
    explicit PageEntryFilterModel(QObject* parent = nullptr) : QSortFilterProxyModel(parent) {}

   protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const override
    {
        auto* const model = static_cast<PageModel*>(sourceModel());
        auto* const page = model->pages().at(sourceRow);
        if (!page->shouldDisplay()) {
            return false;
        }
        return QSortFilterProxyModel::filterAcceptsRow(sourceRow, sourceParent);
    }
};

PageContainer::PageContainer(BasePageProvider* pageProvider, QString defaultId, QWidget* parent)
    : QWidget(parent), m_proxyModel(new PageEntryFilterModel(this)), m_model(new PageModel(this))
{
    createUI();
    useSidebarStyle(true);

    int counter = 0;
    auto pages = pageProvider->getPages();
    for (auto* page : pages) {
        auto* widget = dynamic_cast<QWidget*>(page);
        widget->setParent(this);
        page->stackIndex = m_pageStack->addWidget(widget);
        page->listIndex = counter;
        page->setParentContainer(this);
        counter++;
        page->updateExtraInfo = [this](const QString& id, const QString& info) {
            if (m_currentPage && id == m_currentPage->id()) {
                m_header->setText(m_currentPage->displayName() + info);
            }
        };
    }
    m_model->setPages(pages);

    m_proxyModel->setSourceModel(m_model);
    m_proxyModel->setFilterCaseSensitivity(Qt::CaseInsensitive);

    m_pageList->setIconSize(QSize(kSidebarIconSize, kSidebarIconSize));
    m_pageList->setItemDelegate(new PageRailDelegate(m_pageList));
    m_pageList->setMouseTracking(true);
    m_pageList->setSelectionMode(QAbstractItemView::SingleSelection);
    m_pageList->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_pageList->setSizeAdjustPolicy(QAbstractScrollArea::AdjustToContents);
    m_pageList->setFrameShape(QFrame::NoFrame);
    m_pageList->setSpacing(2);
    m_pageList->setModel(m_proxyModel);

    connect(m_pageList->selectionModel(), &QItemSelectionModel::currentRowChanged, this, &PageContainer::currentChanged);
    m_pageStack->setStackingMode(QStackedLayout::StackOne);
    m_pageList->setFocus();

    applyDesignTokens(DesignTokens::current());
    if (APPLICATION && APPLICATION->themeManager()) {
        connect(APPLICATION->themeManager(), &ThemeManager::tokensChanged, this, &PageContainer::applyDesignTokens);
    }

    selectPage(std::move(defaultId));
    m_initialSelection = false;
}

bool PageContainer::selectPage(QString pageId)
{
    auto* page = m_model->findPageEntryById(pageId);
    QModelIndex index;
    if (page) {
        index = m_proxyModel->mapFromSource(m_model->index(page->listIndex));
    }
    if (!index.isValid()) {
        index = m_proxyModel->index(0, 0);
    }
    if (index.isValid()) {
        m_pageList->setCurrentIndex(index);
        return true;
    }
    return false;
}

BasePage* PageContainer::getPage(QString pageId)
{
    return m_model->findPageEntryById(pageId);
}

BasePage* PageContainer::selectedPage() const
{
    return m_currentPage;
}

const QList<BasePage*>& PageContainer::getPages() const
{
    return m_model->pages();
}

void PageContainer::refreshContainer()
{
    m_proxyModel->invalidate();
    if (m_currentPage && !m_currentPage->shouldDisplay()) {
        auto index = m_proxyModel->index(0, 0);
        if (index.isValid()) {
            m_pageList->setCurrentIndex(index);
        }
    }
}

void PageContainer::createUI()
{
    m_pageStack = new AnimatedStackedWidget(this);
    m_pageList = new PageView(this);
    m_header = new QLabel(this);
    m_header->setObjectName(QStringLiteral("faustPageHeader"));

    m_headerDivider = new QFrame(this);
    m_headerDivider->setFrameShape(QFrame::HLine);
    m_headerDivider->setFrameShadow(QFrame::Plain);
    m_headerDivider->setFixedHeight(1);

    m_headerContainer = new QWidget(this);
    auto* headerVLayout = new QVBoxLayout(m_headerContainer);
    headerVLayout->setContentsMargins(0, 0, 0, 0);
    headerVLayout->setSpacing(0);
    headerVLayout->addWidget(m_header);
    headerVLayout->addWidget(m_headerDivider);

    m_pageStack->setContentsMargins(0, 0, 0, 0);
    m_pageStack->addWidget(new QWidget(this));

    m_layout = new QGridLayout(this);
    m_layout->addWidget(m_pageList, 0, 0, 3, 1);
    m_layout->addWidget(m_headerContainer, 0, 1, 1, 1);
    m_layout->addWidget(m_pageStack, 1, 1, 1, 1);
    m_layout->setColumnStretch(1, 4);
    m_layout->setContentsMargins(0, 0, 0, 0);
    m_layout->setHorizontalSpacing(0);
    m_layout->setVerticalSpacing(0);
    setLayout(m_layout);
}

void PageContainer::applyDesignTokens(const DesignTokens& tokens)
{
    QFont headerFont = m_header->font();
    if (!tokens.fontFamily.isEmpty()) {
        headerFont.setFamily(tokens.fontFamily);
    }
    const int basePt = (tokens.fontSize >= 9 && tokens.fontSize <= 16) ? tokens.fontSize : font().pointSize();
    if (basePt > 0) {
        headerFont.setPointSize(basePt + 2);
    }
    headerFont.setWeight(QFont::Medium);
    headerFont.setItalic(false);
    m_header->setFont(headerFont);

    const int padX = tokens.padLg();
    const int padY = tokens.padMd();
    m_header->setContentsMargins(padX, padY, padX, padY);
    m_header->setStyleSheet(QStringLiteral("QLabel#faustPageHeader { color: %1; background: transparent; }")
                                .arg(tokens.textPrimary.name()));
    m_headerDivider->setStyleSheet(QStringLiteral("QFrame { background-color: %1; border: none; }").arg(tokens.hairline.name()));

    m_pageList->setStyleSheet(
        QStringLiteral("QListView { background-color: %1; border: none; border-right: 1px solid %2; padding: 8px 0px; outline: none; }")
            .arg(tokens.sidebarBg.name(), tokens.hairline.name()));
    m_pageList->doItemsLayout();
    m_pageList->updateGeometry();
    m_pageList->viewport()->update();
}

void PageContainer::retranslate()
{
    if (m_currentPage) {
        m_header->setText(m_currentPage->displayName());
    }

    for (auto* page : m_model->pages()) {
        page->retranslate();
    }
}

void PageContainer::addButtons(QWidget* buttons)
{
    m_layout->addWidget(buttons, 2, 1, 1, 1);
}

void PageContainer::addButtons(QLayout* buttons)
{
    m_layout->addLayout(buttons, 2, 1, 1, 1);
}

void PageContainer::useSidebarStyle(bool sidebar)
{
    m_pageList->setProperty("_kde_side_panel_view", sidebar);
}

void PageContainer::showPage(int row)
{
    if (m_currentPage) {
        m_currentPage->closed();
    }
    if (row != -1) {
        m_currentPage = m_model->pages().at(row);
    } else {
        m_currentPage = nullptr;
    }
    if (m_currentPage) {
        if (m_initialSelection) {
            m_pageStack->setCurrentIndexImmediate(m_currentPage->stackIndex);
        } else {
            m_pageStack->setCurrentIndex(m_currentPage->stackIndex);
        }
        m_header->setText(m_currentPage->displayName());
        m_currentPage->opened();
    } else {
        m_pageStack->setCurrentIndexImmediate(0);
        m_header->setText(QString());
    }
}

void PageContainer::help()
{
    if (m_currentPage) {
        QString pageId = m_currentPage->helpPage();
        if (pageId.isEmpty()) {
            return;
        }
        DesktopServices::openUrl(QUrl(BuildConfig.HELP_URL.arg(pageId)));
    }
}

void PageContainer::currentChanged(const QModelIndex& current)
{
    const int selectedIndex = current.isValid() ? m_proxyModel->mapToSource(current).row() : -1;

    Q_ASSERT(selectedIndex < m_model->pages().size() && selectedIndex >= 0);

    auto* selected = m_model->pages().at(selectedIndex);
    auto* previous = m_currentPage;

    emit selectedPageChanged(previous, selected);

    showPage(selectedIndex);
}

bool PageContainer::prepareToClose()
{
    if (!saveAll()) {
        return false;
    }
    if (m_currentPage) {
        m_currentPage->closed();
    }
    return true;
}

bool PageContainer::saveAll()
{
    for (auto* page : m_model->pages()) {
        if (!page->apply()) {
            return false;
        }
    }
    return true;
}

void PageContainer::changeEvent(QEvent* event)
{
    if (event->type() == QEvent::LanguageChange) {
        retranslate();
    }
    QWidget::changeEvent(event);
}
