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

#include "FaustShell.h"

#include <QHBoxLayout>
#include <QMenu>
#include <QMouseEvent>
#include <QTimer>
#include <algorithm>

#include "Application.h"
#include "InstanceList.h"
#include "icons/IconList.h"
#include "minecraft/MinecraftInstance.h"
#include "minecraft/auth/AccountList.h"
#include "minecraft/auth/MinecraftAccount.h"
#include "ui/motion/AmbientCanvas.h"
#include "ui/motion/FaustAudio.h"
#include "ui/motion/SmoothPageHost.h"
#include "ui/shell/TransparentScrollArea.h"
#include "ui/shell/AccountsToolsPages.h"
#include "ui/shell/DwmTitleBar.h"
#include "ui/shell/HeroStagePage.h"
#include "ui/shell/LibraryPage.h"
#include "ui/shell/ThemeStudioPage.h"

FaustShell::FaustShell(ShellActions actions, QWidget* parent)
    : QWidget(parent), m_actions(std::move(actions)), m_tokens(DesignTokens::current())
{
    setMouseTracking(true);

    // 1. Full-window animated atmospheric backdrop behind everything
    m_ambientCanvas = new AmbientCanvas(this);
    m_ambientCanvas->setGeometry(rect());
    m_ambientCanvas->lower();

    // 2. Foreground navigation rail + smooth directional page host
    auto* rootLay = new QHBoxLayout(this);
    rootLay->setContentsMargins(0, 0, 0, 0);
    rootLay->setSpacing(0);

    m_navRail = new FaustNavRail(this);
    m_pageHost = new SmoothPageHost(this);

    m_homePage = new HeroStagePage(m_pageHost);
    m_libraryPage = new LibraryPage(m_pageHost);
    m_themeStudioPage = new ThemeStudioPage(m_pageHost);
    m_accountsPage = new AccountsPage(m_pageHost);
    m_toolsPage = new ToolsPage(m_pageHost);

    m_pageHost->addPage(m_homePage);
    m_pageHost->addPage(m_libraryPage);
    m_pageHost->addPage(m_themeStudioPage);
    m_pageHost->addPage(m_accountsPage);
    m_pageHost->addPage(m_toolsPage);
    m_pageHost->setCurrentIndex(0, false);

    // Explicitly bind every opaque live-backdrop scroll area to m_ambientCanvas
    const auto scrollAreas = m_pageHost->findChildren<QScrollArea*>();
    for (auto* sa : scrollAreas) {
        if (auto* tsa = dynamic_cast<TransparentScrollArea*>(sa)) {
            tsa->setAmbientCanvas(m_ambientCanvas);
        }
    }

    rootLay->addWidget(m_navRail);
    rootLay->addWidget(m_pageHost, 1);

    // Subtle mouse parallax across the whole shell
    installEventFilter(this);

    // Debounced refresh timer for bursty model updates
    m_refreshTimer = new QTimer(this);
    m_refreshTimer->setSingleShot(true);
    m_refreshTimer->setInterval(16);
    connect(m_refreshTimer, &QTimer::timeout, this, &FaustShell::refreshAll);

    // Nav rail signals
    connect(m_navRail, &FaustNavRail::pageSelected, this, [this](FaustNavRail::Page page) {
        FaustAudio::play(FaustAudio::Sound::TabSwitch);
        m_pageHost->setCurrentIndex(static_cast<int>(page), true);
    });
    connect(m_navRail, &FaustNavRail::expandToggled, this, [](bool expanded) {
        FaustAudio::play(FaustAudio::Sound::Click);
        APPLICATION->settings()->set("UiNavExpanded", expanded);
    });
    connect(m_navRail, &FaustNavRail::accountClicked, this, [this] {
        setActivePage(FaustNavRail::Page::Accounts, true);
    });
    connect(m_navRail, &FaustNavRail::settingsClicked, this, [this] {
        if (m_actions.openSettings) {
            m_actions.openSettings();
        }
    });
    connect(m_navRail, &FaustNavRail::moreClicked, this, [this](const QPoint& globalPos) {
        if (!m_actions.createMoreMenu) {
            return;
        }
        if (QMenu* menu = m_actions.createMoreMenu(this)) {
            menu->setAttribute(Qt::WA_DeleteOnClose);
            menu->popup(globalPos);
        }
    });

    // Home page signals
    connect(m_homePage, &HeroStagePage::instanceSelected, this, [this](const QString& id) {
        FaustAudio::play(FaustAudio::Sound::Click);
        if (m_actions.selectInstance) {
            m_actions.selectInstance(id);
        }
    });
    connect(m_homePage, &HeroStagePage::instanceContextMenuRequested, this, [this](const QString& id, const QPoint& pos) {
        if (m_actions.contextMenuForInstance) {
            m_actions.contextMenuForInstance(id, pos);
        }
    });
    connect(m_homePage, &HeroStagePage::playClicked, this, [this] {
        FaustAudio::play(FaustAudio::Sound::Launch);
        if (m_actions.launchSelected) {
            m_actions.launchSelected();
        }
    });
    connect(m_homePage, &HeroStagePage::stopClicked, this, [this] {
        FaustAudio::play(FaustAudio::Sound::Delete);
        if (m_actions.killSelected) {
            m_actions.killSelected();
        }
    });
    connect(m_homePage, &HeroStagePage::addInstanceClicked, this, [this] {
        if (m_actions.addInstance) {
            m_actions.addInstance();
        }
    });
    connect(m_homePage, &HeroStagePage::openLibraryWithSearch, this, [this](const QString& query) {
        m_libraryPage->setSearchQuery(query);
        setActivePage(FaustNavRail::Page::Library, true);
    });
    connect(m_homePage, &HeroStagePage::changeIconClicked, this, [this] {
        if (m_actions.changeIconSelected) {
            m_actions.changeIconSelected();
        }
    });
    connect(m_homePage, &HeroStagePage::modsClicked, this, [this] {
        if (m_actions.openModsSelected) {
            m_actions.openModsSelected();
        }
    });
    connect(m_homePage, &HeroStagePage::editClicked, this, [this] {
        if (m_actions.editSelected) {
            m_actions.editSelected();
        }
    });
    connect(m_homePage, &HeroStagePage::folderClicked, this, [this] {
        if (m_actions.openFolderSelected) {
            m_actions.openFolderSelected();
        }
    });
    connect(m_homePage, &HeroStagePage::consoleClicked, this, [this] {
        if (m_actions.openConsoleSelected) {
            m_actions.openConsoleSelected();
        }
    });
    connect(m_homePage, &HeroStagePage::copyClicked, this, [this] {
        if (m_actions.copySelected) {
            m_actions.copySelected();
        }
    });
    connect(m_homePage, &HeroStagePage::exportClicked, this, [this] {
        if (m_actions.exportSelected) {
            m_actions.exportSelected();
        }
    });
    connect(m_homePage, &HeroStagePage::shortcutClicked, this, [this] {
        if (m_actions.createShortcutSelected) {
            m_actions.createShortcutSelected();
        }
    });
    connect(m_homePage, &HeroStagePage::deleteClicked, this, [this] {
        if (m_actions.deleteSelected) {
            m_actions.deleteSelected();
        }
    });
    connect(m_homePage, &HeroStagePage::accountClicked, this, [this] {
        setActivePage(FaustNavRail::Page::Accounts, true);
    });

    // Library signals
    connect(m_libraryPage, &LibraryPage::instanceSelected, this, [this](const QString& id) {
        FaustAudio::play(FaustAudio::Sound::Click);
        if (m_actions.selectInstance) {
            m_actions.selectInstance(id);
        }
    });
    connect(m_libraryPage, &LibraryPage::instanceActivated, this, [this](const QString& id) {
        if (m_actions.activateById) {
            m_actions.activateById(id);
        }
    });
    connect(m_libraryPage, &LibraryPage::instanceQuickPlay, this, [this](const QString& id) {
        FaustAudio::play(FaustAudio::Sound::Launch);
        if (m_actions.launchById) {
            m_actions.launchById(id);
        }
    });
    connect(m_libraryPage, &LibraryPage::instanceContextMenuRequested, this, [this](const QString& id, const QPoint& pos) {
        if (m_actions.contextMenuForInstance) {
            m_actions.contextMenuForInstance(id, pos);
        }
    });
    connect(m_libraryPage, &LibraryPage::addInstanceClicked, this, [this] {
        if (m_actions.addInstance) {
            m_actions.addInstance();
        }
    });
    connect(m_libraryPage, &LibraryPage::deleteInstancesRequested, this, [this](const QStringList& ids, bool deleteAll) {
        if (m_actions.deleteInstances) {
            m_actions.deleteInstances(ids, deleteAll);
        }
    });

    // Theme Studio signals
    connect(m_themeStudioPage, &ThemeStudioPage::openSettingsClicked, this, [this] {
        if (m_actions.openSettings) {
            m_actions.openSettings();
        }
    });
    connect(m_themeStudioPage, &ThemeStudioPage::toggleLegacyModeClicked, this, [this] {
        if (m_actions.toggleLegacyMode) {
            m_actions.toggleLegacyMode();
        }
    });

    // Accounts signals
    connect(m_accountsPage, &AccountsPage::manageAccountsClicked, this, [this] {
        if (m_actions.manageAccounts) {
            m_actions.manageAccounts();
        }
    });
    connect(m_accountsPage, &AccountsPage::manageSkinsClicked, this, [this] {
        if (m_actions.manageSkins) {
            m_actions.manageSkins();
        }
    });

    // Tools signals
    connect(m_toolsPage, &ToolsPage::addInstanceClicked, this, [this] {
        if (m_actions.addInstance) {
            m_actions.addInstance();
        }
    });
    connect(m_toolsPage, &ToolsPage::sharedPacksClicked, this, [this] {
        if (m_actions.sharedPacks) m_actions.sharedPacks();
    });
    connect(m_toolsPage, &ToolsPage::lanShareClicked, this, [this] {
        if (m_actions.lanShare) m_actions.lanShare();
    });
    connect(m_toolsPage, &ToolsPage::openSettingsClicked, this, [this] {
        if (m_actions.openSettings) {
            m_actions.openSettings();
        }
    });
    connect(m_toolsPage, &ToolsPage::openGlobalLogClicked, this, [this] {
        if (m_actions.openGlobalLog) {
            m_actions.openGlobalLog();
        }
    });
    connect(m_toolsPage, &ToolsPage::openNewsClicked, this, [this] {
        if (m_actions.openNews) {
            m_actions.openNews();
        }
    });
    connect(m_toolsPage, &ToolsPage::refreshInstancesClicked, this, [this] {
        if (m_actions.refreshInstances) {
            m_actions.refreshInstances();
        }
    });
    connect(m_toolsPage, &ToolsPage::openInstancesFolderClicked, this, [this] {
        if (m_actions.openInstancesFolder) {
            m_actions.openInstancesFolder();
        }
    });
    connect(m_toolsPage, &ToolsPage::openCentralModsFolderClicked, this, [this] {
        if (m_actions.openCentralModsFolder) {
            m_actions.openCentralModsFolder();
        }
    });
    connect(m_toolsPage, &ToolsPage::openLogsFolderClicked, this, [this] {
        if (m_actions.openLogsFolder) {
            m_actions.openLogsFolder();
        }
    });
    connect(m_toolsPage, &ToolsPage::openJavaFolderClicked, this, [this] {
        if (m_actions.openJavaFolder) {
            m_actions.openJavaFolder();
        }
    });
    connect(m_toolsPage, &ToolsPage::checkUpdatesClicked, this, [this] {
        if (m_actions.checkUpdates) {
            m_actions.checkUpdates();
        }
    });
    connect(m_toolsPage, &ToolsPage::undoTrashClicked, this, [this] {
        if (m_actions.undoTrash) {
            m_actions.undoTrash();
        }
    });
    connect(m_toolsPage, &ToolsPage::openWikiClicked, this, [this] {
        if (m_actions.openWiki) {
            m_actions.openWiki();
        }
    });
    connect(m_toolsPage, &ToolsPage::openAboutClicked, this, [this] {
        if (m_actions.openAbout) {
            m_actions.openAbout();
        }
    });
    connect(m_toolsPage, &ToolsPage::toggleLegacyModeClicked, this, [this] {
        if (m_actions.toggleLegacyMode) {
            m_actions.toggleLegacyMode();
        }
    });

    // Live model subscriptions
    if (auto* instances = APPLICATION->instances()) {
        connect(instances, &QAbstractItemModel::rowsInserted, this, [this] { scheduleRefresh(); });
        connect(instances, &QAbstractItemModel::rowsRemoved, this, [this] { scheduleRefresh(); });
        connect(instances, &QAbstractItemModel::dataChanged, this, [this] { scheduleRefresh(); });
        connect(instances, &QAbstractItemModel::modelReset, this, [this] { scheduleRefresh(); });
        connect(instances, &InstanceList::instancesChanged, this, [this] { scheduleRefresh(); });
        connect(instances, &InstanceList::groupsChanged, this, [this] { scheduleRefresh(); });
    }
    if (auto* accounts = APPLICATION->accounts()) {
        connect(accounts, &AccountList::defaultAccountChanged, this, &FaustShell::refreshAccounts);
        connect(accounts, &AccountList::listChanged, this, &FaustShell::refreshAccounts);
        connect(accounts, &AccountList::listActivityChanged, this, &FaustShell::refreshAccounts);
    }
    if (auto* icons = APPLICATION->icons()) {
        connect(icons, &IconList::iconUpdated, this, [this] { scheduleRefresh(); });
    }

    applyDesignTokens(m_tokens);
    refreshAll();
    refreshAccounts();
}

void FaustShell::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    if (m_ambientCanvas) {
        m_ambientCanvas->setGeometry(rect());
        m_ambientCanvas->lower();
    }
}

bool FaustShell::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == this && event->type() == QEvent::MouseMove && m_ambientCanvas && width() > 0 && height() > 0) {
        auto* me = static_cast<QMouseEvent*>(event);
        const qreal nx = std::clamp((me->position().x() / static_cast<qreal>(width())) * 2.0 - 1.0, -1.0, 1.0);
        const qreal ny = std::clamp((me->position().y() / static_cast<qreal>(height())) * 2.0 - 1.0, -1.0, 1.0);
        m_ambientCanvas->setParallaxNorm(QPointF(nx, ny));
    }
    return QWidget::eventFilter(watched, event);
}

void FaustShell::scheduleRefresh()
{
    if (m_refreshTimer && !m_refreshTimer->isActive()) {
        m_refreshTimer->start();
    }
}

QList<MinecraftInstance*> FaustShell::collectInstances() const
{
    QList<MinecraftInstance*> list;
    auto* model = APPLICATION->instances();
    if (!model) {
        return list;
    }
    const int n = model->count();
    list.reserve(n);
    for (int i = 0; i < n; ++i) {
        if (auto* inst = model->at(i)) {
            list.append(inst);
        }
    }
    return list;
}

void FaustShell::applyDesignTokens(const DesignTokens& tokens)
{
    m_tokens = tokens;
    m_ambientCanvas->applyDesignTokens(tokens);
    m_navRail->applyDesignTokens(tokens);
    m_homePage->applyDesignTokens(tokens);
    m_libraryPage->applyDesignTokens(tokens);
    m_themeStudioPage->applyDesignTokens(tokens);
    m_accountsPage->applyDesignTokens(tokens);
    m_toolsPage->applyDesignTokens(tokens);

    if (QWidget* topWin = window()) {
        DwmTitleBar::apply(topWin, tokens.bgDeep, tokens.textPrimary, tokens.isDark);
    }
}

void FaustShell::setSelectedInstance(MinecraftInstance* inst)
{
    m_selected = inst;
    refreshAll();
}

void FaustShell::setActivePage(FaustNavRail::Page page, bool animate)
{
    m_navRail->setActivePage(page, animate);
    m_pageHost->setCurrentIndex(static_cast<int>(page), animate);
}

FaustNavRail::Page FaustShell::activePage() const
{
    return m_navRail->activePage();
}

void FaustShell::refreshAll()
{
    const auto list = collectInstances();
    if (!m_selected && !list.isEmpty()) {
        const QString savedId = APPLICATION->settings()->get("SelectedInstance").toString();
        m_selected = savedId.isEmpty() ? list.first() : APPLICATION->instances()->getInstanceById(savedId);
        if (!m_selected) {
            m_selected = list.first();
        }
    }
    if (m_selected && !list.contains(m_selected.data())) {
        m_selected = list.isEmpty() ? nullptr : list.first();
    }

    m_homePage->setInstances(list, m_selected.data());
    m_libraryPage->setInstances(list, m_selected.data());
}

void FaustShell::refreshAccounts()
{
    auto* accounts = APPLICATION->accounts();
    if (!accounts) {
        return;
    }
    const MinecraftAccountPtr acc = accounts->defaultAccount();
    if (acc) {
        QColor stColor = m_tokens.positive;
        QString stText = tr("Ready");
        if (acc->isInUse()) {
            stColor = m_tokens.positive;
            stText = tr("In Game");
        } else if (acc->accountType() == AccountType::Offline) {
            stColor = m_tokens.warning;
            stText = tr("Offline");
        } else if (acc->accountState() == AccountState::Online) {
            stColor = m_tokens.positive;
            stText = tr("Online");
        } else if (acc->accountState() == AccountState::Expired || acc->accountState() == AccountState::Errored) {
            stColor = m_tokens.danger;
            stText = tr("Sign-in needed");
        }
        m_navRail->setAccountSummary(acc->displayName(), acc->getFace(32, 32), stColor, stText);
        m_homePage->setAccountSummary(acc->displayName(), acc->getFace(24, 24), stColor);
    } else {
        m_navRail->setAccountSummary(tr("No Account"), QPixmap(), m_tokens.textMuted, tr("Sign in"));
        m_homePage->setAccountSummary(tr("No Account"), QPixmap(), m_tokens.textMuted);
    }
    m_accountsPage->refreshAccounts();
}

void FaustShell::refreshInstanceState()
{
    m_homePage->refreshSelectedState();
    m_libraryPage->setInstances(collectInstances(), m_selected.data());
}

void FaustShell::focusSearch()
{
    switch (activePage()) {
        case FaustNavRail::Page::Library:
            m_libraryPage->focusSearch();
            break;
        case FaustNavRail::Page::Home:
        default:
            setActivePage(FaustNavRail::Page::Home, true);
            m_homePage->focusSearch();
            break;
    }
}

void FaustShell::setLibrarySelectMode(bool enabled)
{
    if (m_libraryPage) {
        m_libraryPage->setSelectMode(enabled);
    }
}

void FaustShell::selectAllInLibrary()
{
    if (m_libraryPage) {
        m_libraryPage->selectAllVisible();
    }
}

void FaustShell::selectFirstInLibrary(int count)
{
    if (m_libraryPage) {
        m_libraryPage->selectFirstVisible(count);
    }
}
