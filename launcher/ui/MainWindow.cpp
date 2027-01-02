// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Prism Launcher - Minecraft Launcher
 *  Copyright (C) 2022 Sefa Eyeoglu <contact@scrumplex.net>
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
 *      Authors: Andrew Okin
 *               Peterix
 *               Orochimarufan <orochimarufan.x3@gmail.com>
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

#include "Application.h"
#include "BuildConfig.h"
#include "FileSystem.h"

#include "MainWindow.h"
#include <QScrollArea>
#include <QScrollBar>
#include "ui_MainWindow.h"

#include <QDir>
#include <QFileInfo>
#include <QUrl>
#include <QUrlQuery>
#include <QVariant>

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QButtonGroup>
#include <QCollator>
#include <QComboBox>
#include <QDialog>
#include <QFileDialog>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QLinearGradient>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QProgressDialog>
#include <QSet>
#include <QShortcut>
#include <QShowEvent>
#include <QStackedWidget>
#include <QStatusBar>
#include <QTextEdit>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>
#include <QWidgetAction>
#include <algorithm>
#include <functional>
#include <memory>

#include <BaseInstance.h>
#include <BuildConfig.h>
#include <DesktopServices.h>
#include <InstanceList.h>
#include <MMCZip.h>
#include <icons/IconList.h>
#include <java/JavaInstallList.h>
#include <java/JavaUtils.h>
#include <launch/LaunchTask.h>
#include <minecraft/MinecraftInstance.h>
#include <minecraft/auth/AccountList.h>
#include <net/ApiRequest.h>
#include <net/NetJob.h>
#include <news/NewsChecker.h>
#include <tools/BaseProfiler.h>
#include <updater/ExternalUpdater.h>
#include "InstanceWindow.h"

#include "ui/dialogs/AboutDialog.h"
#include "ui/dialogs/CopyInstanceDialog.h"
#include "ui/dialogs/CreateShortcutDialog.h"
#include "ui/dialogs/CustomMessageBox.h"
#include "ui/dialogs/ExportInstanceDialog.h"
#include "ui/dialogs/ExportPackDialog.h"
#include "ui/dialogs/IconPickerDialog.h"
#include "ui/dialogs/ImportResourceDialog.h"
#include "ui/dialogs/NewInstanceDialog.h"
#include "ui/dialogs/NewsDialog.h"
#include "ui/dialogs/ProgressDialog.h"
#include "ui/dialogs/skins/SkinManageDialog.h"
#include "ui/instanceview/InstanceDelegate.h"
#include "ui/instanceview/InstanceProxyModel.h"
#include "ui/instanceview/InstanceView.h"
#include "ui/motion/FaustAudio.h"
#include "ui/shell/DownloadSourceDialog.h"
#include "ui/shell/LanShareDialog.h"
#include "ui/shell/PackSharingDialog.h"
#include "ui/motion/ThemeCrossfadeOverlay.h"
#include "ui/motion/ToastNotification.h"
#include "ui/shell/DwmTitleBar.h"
#include "ui/shell/FaustNavRail.h"
#include "ui/shell/FaustShell.h"
#include "ui/themes/DesignTokens.h"
#include "ui/themes/FaustIcons.h"
#include "ui/themes/ITheme.h"
#include "ui/themes/ThemeManager.h"
#include "ui/widgets/EditableLabel.h"

#include "lan/LanInvite.h"
#include "lan/LanShareService.h"
#include "minecraft/PackProfile.h"
#include "minecraft/launch/MinecraftTarget.h"
#include "minecraft/VersionFile.h"
#include "minecraft/WorldList.h"
#include "minecraft/mod/ModFolderModel.h"
#include "minecraft/mod/ResourcePackFolderModel.h"
#include "minecraft/mod/ShaderPackFolderModel.h"
#include "minecraft/mod/TexturePackFolderModel.h"
#include "minecraft/mod/tasks/LocalResourceParse.h"

#include "modplatform/ModIndex.h"
#include "modplatform/flame/FlameAPI.h"
#include "modplatform/flame/FlameModIndex.h"
#include "modplatform/modrinth/ModrinthAPI.h"

#include "KonamiCode.h"

#include "InstanceCopyTask.h"
#include "InstanceDirUpdate.h"

#include "Json.h"

#include "MMCTime.h"

namespace {
QString profileInUseFilter(const QString& profile, bool used)
{
    if (used) {
        return QObject::tr("%1 (in use)").arg(profile);
    } else {
        return profile;
    }
}

QString lanInstanceMcVersion(MinecraftInstance* mc)
{
    if (!mc) {
        return {};
    }
    if (PackProfile* profile = mc->getPackProfile()) {
        return profile->getComponentVersion(QStringLiteral("net.minecraft"));
    }
    return {};
}

QString lanInstanceLoader(MinecraftInstance* mc)
{
    if (!mc) {
        return {};
    }
    if (PackProfile* profile = mc->getPackProfile()) {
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
        return QStringLiteral("Vanilla");
    }
    return {};
}

QString lanDefaultPlayerName()
{
    if (auto* accounts = APPLICATION->accounts()) {
        if (auto acc = accounts->defaultAccount()) {
            return acc->displayName();
        }
    }
    return {};
}

void attachLanWatcherToInstance(MainWindow* owner, MinecraftInstance* inst)
{
    if (!owner || !inst) {
        return;
    }
    if (inst->property("_faustLanWatched").toBool()) {
        return;
    }
    inst->setProperty("_faustLanWatched", true);

    auto attachTask = [inst](LaunchTask* task) {
        if (!task) {
            return;
        }
        FaustLan::LanShareService::instance()->attachLaunchTask(
            inst->id(),
            inst->name(),
            lanInstanceMcVersion(inst),
            lanInstanceLoader(inst),
            lanDefaultPlayerName(),
            task);
    };

    QObject::connect(inst, &BaseInstance::launchTaskChanged, owner, attachTask);
    if (LaunchTask* existing = inst->getLaunchTask()) {
        attachTask(existing);
    }
}

void openLanShareDialog(MainWindow* owner, LanShareDialog::Tab tab, const QString& invite = QString())
{
    if (!owner) {
        return;
    }
    static QPointer<LanShareDialog> activeDialog;
    if (activeDialog) {
        activeDialog->setTab(tab);
        if (!invite.trimmed().isEmpty()) {
            activeDialog->setJoinInput(invite);
        }
        activeDialog->raise();
        activeDialog->activateWindow();
        return;
    }
    LanShareDialog dialog(tab, invite, owner);
    activeDialog = &dialog;
    QObject::connect(&dialog, &LanShareDialog::joinRequested, owner,
                     [owner](const QString& instanceId, const QString& host, quint16 port) {
                         auto* inst = APPLICATION->instances()->getInstanceById(instanceId);
                         if (!inst) {
                             ToastNotification::showMessage(
                                 owner, QObject::tr("Selected instance was not found."), ToastKind::Error, 3200);
                             return;
                         }
                         const QString cleanHost = host.trimmed();
                         const bool isIpv6 = cleanHost.contains(QLatin1Char(':')) && !cleanHost.startsWith(QLatin1Char('['));
                         const QString hostPort = isIpv6 ? QStringLiteral("[%1]:%2").arg(cleanHost).arg(port)
                                                         : QStringLiteral("%1:%2").arg(cleanHost).arg(port);
                         auto target = std::make_shared<MinecraftTarget>(MinecraftTarget::parse(hostPort, false));
                         if (APPLICATION->launch(inst, LaunchMode::Normal, target)) {
                             ToastNotification::showMessage(
                                 owner,
                                 QObject::tr("Launching %1 \u2192 %2").arg(inst->name(), hostPort),
                                 ToastKind::Success,
                                 3200);
                         } else {
                             ToastNotification::showMessage(
                                 owner, QObject::tr("Could not launch %1.").arg(inst->name()), ToastKind::Error, 3200);
                         }
                     });
    dialog.exec();
    activeDialog.clear();
}

class KeycapHintBar : public QWidget {
   public:
    explicit KeycapHintBar(QWidget* parent = nullptr) : QWidget(parent)
    {
        setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        setFixedHeight(22);
    }

    QSize sizeHint() const override
    {
        const auto items = hintItems();
        const QFont capFont = makeCapFont();
        const QFont lblFont = makeLabelFont();
        const QFontMetrics capFm(capFont);
        const QFontMetrics lblFm(lblFont);

        int w = 4;
        for (int i = 0; i < items.size(); ++i) {
            w += capFm.horizontalAdvance(items[i].first) + 10 + 4 + lblFm.horizontalAdvance(items[i].second);
            if (i + 1 < items.size()) {
                w += 12;
            }
        }
        return QSize(w + 4, 22);
    }

   protected:
    void paintEvent(QPaintEvent* /*event*/) override
    {
        const DesignTokens& tokens = DesignTokens::current();
        if (!tokens.showKeycaps) {
            return;
        }
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);

        const auto items = hintItems();
        const QFont capFont = makeCapFont();
        const QFont lblFont = makeLabelFont();
        const QFontMetrics capFm(capFont);
        const QFontMetrics lblFm(lblFont);
        const qreal r = static_cast<qreal>(qMin(tokens.controlRadius(), 6));

        int x = 4;
        const int cy = height() / 2;
        for (int i = 0; i < items.size(); ++i) {
            const QString& key = items[i].first;
            const QString& label = items[i].second;

            const int capW = capFm.horizontalAdvance(key) + 10;
            const int capH = 18;
            const QRectF capRect(x + 0.5, cy - capH / 2.0 + 0.5, capW - 1.0, capH - 1.0);
            painter.setBrush(tokens.raisedBg);
            painter.setPen(QPen(tokens.hairline, 1.0));
            painter.drawRoundedRect(capRect, r, r);

            painter.setFont(capFont);
            painter.setPen(tokens.textSecondary);
            painter.drawText(capRect, Qt::AlignCenter, key);
            x += capW + 4;

            const int lblW = lblFm.horizontalAdvance(label);
            painter.setFont(lblFont);
            painter.setPen(tokens.textMuted);
            painter.drawText(QRect(x, 0, lblW + 2, height()), Qt::AlignLeft | Qt::AlignVCenter, label);
            x += lblW + 12;
        }
    }

   private:
    QList<QPair<QString, QString>> hintItems() const
    {
        return {
            { QStringLiteral("Enter"), QObject::tr("Launch") },
            { QStringLiteral("Ctrl+N"), QObject::tr("Add") },
            { QStringLiteral("Ctrl+F"), QObject::tr("Find") },
        };
    }

    QFont makeCapFont() const
    {
        const DesignTokens& tokens = DesignTokens::current();
        QFont f = font();
        if (!tokens.monoFontFamily.isEmpty()) {
            f.setFamily(tokens.monoFontFamily);
        }
        f.setPixelSize(10);
        f.setWeight(QFont::Normal);
        f.setItalic(false);
        return f;
    }

    QFont makeLabelFont() const
    {
        const DesignTokens& tokens = DesignTokens::current();
        QFont f = font();
        if (!tokens.fontFamily.isEmpty()) {
            f.setFamily(tokens.fontFamily);
        }
        f.setPixelSize(11);
        f.setWeight(QFont::Normal);
        f.setItalic(false);
        return f;
    }
};

QString shortLoaderLabel(PackProfile* profile)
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
    return {};
}

QColor batchWithAlpha(const QColor& c, int alpha)
{
    QColor out = c;
    out.setAlpha(qBound(0, alpha, 255));
    return out;
}

class BatchPillButton : public QWidget {
   public:
    enum class Kind {
        Neutral,
        DangerSolid
    };

    BatchPillButton(const QString& text,
                    Kind kind,
                    std::function<void()> onClick,
                    int height = 34,
                    FaustIcons::Icon icon = FaustIcons::Icon::Trash,
                    bool hasIcon = false,
                    QWidget* parent = nullptr)
        : QWidget(parent)
        , m_text(text)
        , m_kind(kind)
        , m_onClick(std::move(onClick))
        , m_icon(icon)
        , m_hasIcon(hasIcon)
        , m_tokens(DesignTokens::current())
    {
        setFixedHeight(height);
        setCursor(Qt::PointingHandCursor);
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

    void setEnabledState(bool enabled)
    {
        if (isEnabled() == enabled) {
            return;
        }
        setEnabled(enabled);
        setCursor(enabled ? Qt::PointingHandCursor : Qt::ArrowCursor);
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
            p.setOpacity(0.42);
        }

        const qreal pressDrop = (m_pressed && en) ? 0.6 : 0.0;
        const QRectF r = QRectF(rect()).adjusted(0.5, 0.5 + pressDrop, -0.5, -0.5 + pressDrop);
        const qreal rad = static_cast<qreal>(qBound(8, m_tokens.controlRadius(), 12));

        QColor fg = m_tokens.textPrimary;
        if (m_kind == Kind::DangerSolid) {
            QLinearGradient g(r.topLeft(), r.bottomRight());
            g.setColorAt(0.0, (m_hov && en) ? m_tokens.danger.lighter(112) : m_tokens.danger);
            g.setColorAt(1.0, (m_hov && en) ? m_tokens.danger.darker(104) : m_tokens.danger.darker(118));
            p.setBrush(g);
            p.setPen(QPen(batchWithAlpha(Qt::white, (m_hov && en) ? 120 : 60), 1.0));
            fg = QColor(QStringLiteral("#FFFFFF"));
        } else {
            p.setBrush((m_hov && en) ? m_tokens.hoverBg : m_tokens.raisedBg);
            p.setPen(QPen((m_hov && en) ? m_tokens.hairlineStrong : m_tokens.hairline, 1.0));
            fg = (m_hov && en) ? m_tokens.textPrimary : m_tokens.textSecondary;
        }
        p.drawRoundedRect(r, rad, rad);

        p.setFont(makeFont());
        p.setPen(fg);
        int textX = 14;
        if (m_hasIcon) {
            FaustIcons::render(&p, QRectF(14.0, (height() - 14.0) * 0.5 + pressDrop, 14.0, 14.0), m_icon, fg, 1.9);
            textX = 34;
        }
        p.drawText(QRectF(textX, pressDrop, width() - textX - 14.0, height()), Qt::AlignCenter, m_text);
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
        setFixedWidth(14 + iconExtra + fm.horizontalAdvance(m_text) + 14);
    }

    QString m_text;
    Kind m_kind;
    std::function<void()> m_onClick;
    FaustIcons::Icon m_icon;
    bool m_hasIcon = false;
    DesignTokens m_tokens;
    bool m_hov = false;
    bool m_pressed = false;
};

class BatchDeleteRow : public QWidget {
   public:
    struct ItemInfo {
        QString id;
        QString name;
        QString meta;
        QIcon icon;
        bool running = false;
        int shortcutCount = 0;
    };

    BatchDeleteRow(ItemInfo info, bool checked, std::function<void(bool)> onToggle, QWidget* parent = nullptr)
        : QWidget(parent)
        , m_info(std::move(info))
        , m_checked(!m_info.running && checked)
        , m_onToggle(std::move(onToggle))
        , m_tokens(DesignTokens::current())
    {
        setFixedHeight(60);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        setCursor(m_info.running ? Qt::ForbiddenCursor : Qt::PointingHandCursor);
    }

    const QString& instanceId() const { return m_info.id; }
    bool isRunning() const { return m_info.running; }
    bool isChecked() const { return m_checked; }
    int shortcutCount() const { return m_info.shortcutCount; }

    void setChecked(bool checked)
    {
        const bool next = !m_info.running && checked;
        if (m_checked == next) {
            return;
        }
        m_checked = next;
        update();
    }

   protected:
    void enterEvent(QEnterEvent* /*event*/) override
    {
        if (!m_info.running) {
            m_hov = true;
            update();
        }
    }

    void leaveEvent(QEvent* /*event*/) override
    {
        m_hov = false;
        update();
    }

    void mouseReleaseEvent(QMouseEvent* event) override
    {
        if (!m_info.running && event->button() == Qt::LeftButton && rect().contains(event->position().toPoint())) {
            m_checked = !m_checked;
            update();
            if (m_onToggle) {
                m_onToggle(m_checked);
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
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);

        const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        const qreal rad = static_cast<qreal>(qBound(8, m_tokens.controlRadius(), 14));

        QColor fill = m_tokens.raisedBg;
        QColor border = m_tokens.borderSubtle.isValid() ? m_tokens.borderSubtle : m_tokens.hairline;
        if (m_info.running) {
            fill = batchWithAlpha(m_tokens.raisedBg, 145);
            border = batchWithAlpha(m_tokens.warning, 95);
        } else if (m_checked) {
            fill = batchWithAlpha(m_tokens.danger, m_tokens.isDark ? 36 : 22);
            border = batchWithAlpha(m_tokens.danger, m_tokens.isDark ? 155 : 130);
        } else if (m_hov) {
            fill = m_tokens.hoverBg;
            border = m_tokens.hairlineStrong;
        }

        p.setBrush(fill);
        p.setPen(QPen(border, 1.0));
        p.drawRoundedRect(r, rad, rad);

        // Custom rounded checkbox (20x20)
        const QRectF cb(14.0, (height() - 20.0) * 0.5, 20.0, 20.0);
        if (m_info.running) {
            p.setBrush(batchWithAlpha(m_tokens.hairline, 60));
            p.setPen(QPen(batchWithAlpha(m_tokens.textMuted, 90), 1.2));
            p.drawRoundedRect(cb, 6.0, 6.0);
        } else if (m_checked) {
            p.setBrush(m_tokens.danger);
            p.setPen(QPen(batchWithAlpha(Qt::white, 130), 1.0));
            p.drawRoundedRect(cb, 6.0, 6.0);
            FaustIcons::render(&p, cb.adjusted(3.5, 3.5, -3.5, -3.5), FaustIcons::Icon::Check, QColor(Qt::white), 2.2);
        } else {
            p.setBrush(m_tokens.surfaceSolid);
            p.setPen(QPen(m_hov ? batchWithAlpha(m_tokens.danger, 180) : m_tokens.hairlineStrong, 1.4));
            p.drawRoundedRect(cb, 6.0, 6.0);
        }

        // Instance icon well (36x36)
        const QRectF iconWell(46.0, (height() - 36.0) * 0.5, 36.0, 36.0);
        p.setBrush(batchWithAlpha(m_tokens.canvasBg, 180));
        p.setPen(QPen(m_tokens.hairline, 1.0));
        p.drawRoundedRect(iconWell, 9.0, 9.0);
        m_info.icon.paint(&p, iconWell.adjusted(4.0, 4.0, -4.0, -4.0).toRect(), Qt::AlignCenter);

        // Right-side pill reserve
        int rightReserve = 16;
        if (m_info.running) {
            QFont pf = font();
            if (!m_tokens.fontFamily.isEmpty()) {
                pf.setFamily(m_tokens.fontFamily);
            }
            pf.setPixelSize(11);
            pf.setWeight(QFont::DemiBold);
            const QString runText = QObject::tr("Running");
            const int pw = 10 + QFontMetrics(pf).horizontalAdvance(runText) + 10;
            const QRectF pr(width() - 14.0 - pw, (height() - 24.0) * 0.5, pw, 24.0);
            p.setBrush(batchWithAlpha(m_tokens.warning, m_tokens.isDark ? 42 : 30));
            p.setPen(QPen(batchWithAlpha(m_tokens.warning, 160), 1.0));
            p.drawRoundedRect(pr, 12.0, 12.0);
            p.setFont(pf);
            p.setPen(m_tokens.isDark ? m_tokens.warning.lighter(125) : m_tokens.warning.darker(150));
            p.drawText(pr, Qt::AlignCenter, runText);
            rightReserve = pw + 26;
        } else if (m_info.shortcutCount > 0) {
            QFont sf = font();
            if (!m_tokens.fontFamily.isEmpty()) {
                sf.setFamily(m_tokens.fontFamily);
            }
            sf.setPixelSize(10);
            sf.setWeight(QFont::Normal);
            const QString scText = QObject::tr("%n shortcut(s)", "", m_info.shortcutCount);
            const int sw = QFontMetrics(sf).horizontalAdvance(scText) + 4;
            p.setFont(sf);
            p.setPen(m_tokens.textMuted);
            p.drawText(QRect(width() - 14 - sw, 0, sw, height()), Qt::AlignRight | Qt::AlignVCenter, scText);
            rightReserve = sw + 24;
        }

        // Title & meta
        const int textLeft = 94;
        const int textWidth = qMax(60, width() - textLeft - rightReserve);

        QFont nf = font();
        if (!m_tokens.fontFamily.isEmpty()) {
            nf.setFamily(m_tokens.fontFamily);
        }
        nf.setPixelSize(13);
        nf.setWeight(QFont::DemiBold);
        p.setFont(nf);
        p.setPen(m_info.running ? m_tokens.textSecondary : m_tokens.textPrimary);
        p.drawText(QRect(textLeft, 12, textWidth, 18), Qt::AlignLeft | Qt::AlignVCenter,
                   QFontMetrics(nf).elidedText(m_info.name, Qt::ElideRight, textWidth));

        QFont mf = font();
        if (!m_tokens.fontFamily.isEmpty()) {
            mf.setFamily(m_tokens.fontFamily);
        }
        mf.setPixelSize(11);
        mf.setWeight(QFont::Normal);
        p.setFont(mf);
        p.setPen(m_tokens.textMuted);
        p.drawText(QRect(textLeft, 32, textWidth, 16), Qt::AlignLeft | Qt::AlignVCenter,
                   QFontMetrics(mf).elidedText(m_info.meta, Qt::ElideRight, textWidth));
    }

   private:
    ItemInfo m_info;
    bool m_checked = false;
    bool m_hov = false;
    std::function<void(bool)> m_onToggle;
    DesignTokens m_tokens;
};

class BatchDeleteDialog : public QDialog {
   public:
    BatchDeleteDialog(const QStringList& preselectedIds, bool deleteAll, QWidget* parent = nullptr)
        : QDialog(parent), m_tokens(DesignTokens::current())
    {
        setWindowTitle(QObject::tr("Delete Instances"));
        setModal(true);
        setMinimumSize(540, 440);
        resize(600, 560);
        setWindowFlags(windowFlags() & ~Qt::WindowContextHelpButtonHint);

        setStyleSheet(QStringLiteral("QDialog { background-color: %1; border: 1px solid %2; }")
                          .arg(m_tokens.surfaceSolid.name(), m_tokens.borderSubtle.name(QColor::HexArgb)));

        auto* root = new QVBoxLayout(this);
        root->setContentsMargins(24, 22, 24, 20);
        root->setSpacing(14);

        // Header
        {
            auto* header = new QHBoxLayout;
            header->setSpacing(14);

            auto* iconBadge = new QLabel(this);
            iconBadge->setFixedSize(44, 44);
            iconBadge->setAlignment(Qt::AlignCenter);
            iconBadge->setPixmap(FaustIcons::makeIcon(FaustIcons::Icon::Trash, m_tokens.danger, 20, 1.9).pixmap(20, 20));
            iconBadge->setStyleSheet(QStringLiteral(
                                         "QLabel { background-color: %1; border: 1px solid %2; border-radius: 22px; }")
                                         .arg(batchWithAlpha(m_tokens.danger, m_tokens.isDark ? 38 : 26).name(QColor::HexArgb),
                                              batchWithAlpha(m_tokens.danger, 145).name(QColor::HexArgb)));
            header->addWidget(iconBadge, 0, Qt::AlignTop);

            auto* titleCol = new QVBoxLayout;
            titleCol->setSpacing(4);
            auto* titleLbl = new QLabel(QObject::tr("Delete Instances"), this);
            QFont tf = font();
            if (!m_tokens.fontFamily.isEmpty()) {
                tf.setFamily(m_tokens.fontFamily);
            }
            tf.setPixelSize(18);
            tf.setWeight(QFont::Bold);
            titleLbl->setFont(tf);
            titleLbl->setStyleSheet(QStringLiteral("color: %1; background: transparent; border: none;")
                                        .arg(m_tokens.textPrimary.name()));
            titleCol->addWidget(titleLbl);

            auto* subLbl = new QLabel(QObject::tr("Move selected instances to the Trash Bin (recoverable when supported)."), this);
            QFont sf = font();
            if (!m_tokens.fontFamily.isEmpty()) {
                sf.setFamily(m_tokens.fontFamily);
            }
            sf.setPixelSize(12);
            subLbl->setFont(sf);
            subLbl->setWordWrap(true);
            subLbl->setStyleSheet(QStringLiteral("color: %1; background: transparent; border: none;")
                                      .arg(m_tokens.textSecondary.name()));
            titleCol->addWidget(subLbl);
            header->addLayout(titleCol, 1);

            root->addLayout(header);
        }

        // Action row above list
        {
            auto* tools = new QHBoxLayout;
            tools->setSpacing(8);

            m_countLabel = new QLabel(this);
            QFont cf = font();
            if (!m_tokens.fontFamily.isEmpty()) {
                cf.setFamily(m_tokens.fontFamily);
            }
            cf.setPixelSize(12);
            cf.setWeight(QFont::DemiBold);
            m_countLabel->setFont(cf);
            m_countLabel->setStyleSheet(QStringLiteral("color: %1; background: transparent; border: none;")
                                            .arg(m_tokens.textSecondary.name()));
            tools->addWidget(m_countLabel);

            tools->addStretch(1);

            m_selectAllBtn = new BatchPillButton(
                QObject::tr("Select All"), BatchPillButton::Kind::Neutral,
                [this] { setAllChecked(true); }, 30, FaustIcons::Icon::Check, false, this);
            tools->addWidget(m_selectAllBtn);

            m_uncheckAllBtn = new BatchPillButton(
                QObject::tr("Uncheck All"), BatchPillButton::Kind::Neutral,
                [this] { setAllChecked(false); }, 30, FaustIcons::Icon::Reset, false, this);
            tools->addWidget(m_uncheckAllBtn);

            root->addLayout(tools);
        }

        // Scrollable instance list
        {
            auto* scroll = new QScrollArea(this);
            scroll->setWidgetResizable(true);
            scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
            scroll->setFrameShape(QFrame::NoFrame);
            scroll->setStyleSheet(QStringLiteral(
                                      "QScrollArea { background-color: %1; border: 1px solid %2; border-radius: %3px; }"
                                      "QScrollBar:vertical { background: transparent; width: 8px; margin: 4px 2px 4px 0px; }"
                                      "QScrollBar::handle:vertical { background: %4; border-radius: 4px; min-height: 24px; }"
                                      "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0px; }")
                                      .arg(m_tokens.canvasBg.name(),
                                           m_tokens.hairline.name(),
                                           QString::number(qBound(10, m_tokens.cardRadius(), 16)),
                                           batchWithAlpha(m_tokens.textMuted, 110).name(QColor::HexArgb)));

            auto* container = new QWidget(scroll);
            container->setStyleSheet(QStringLiteral("background: transparent;"));
            auto* listLay = new QVBoxLayout(container);
            listLay->setContentsMargins(8, 8, 8, 8);
            listLay->setSpacing(6);

            const QSet<QString> preSet(preselectedIds.cbegin(), preselectedIds.cend());
            QList<MinecraftInstance*> instances;
            auto* model = APPLICATION->instances();
            if (model) {
                for (int i = 0; i < model->count(); ++i) {
                    if (auto* inst = model->at(i)) {
                        instances.append(inst);
                    }
                }
            }

            QCollator collator;
            collator.setNumericMode(true);
            collator.setCaseSensitivity(Qt::CaseInsensitive);
            std::sort(instances.begin(), instances.end(), [&](MinecraftInstance* a, MinecraftInstance* b) {
                return collator.compare(a->name(), b->name()) < 0;
            });

            if (instances.isEmpty()) {
                auto* emptyLbl = new QLabel(QObject::tr("No instances available to delete."), container);
                emptyLbl->setAlignment(Qt::AlignCenter);
                emptyLbl->setStyleSheet(QStringLiteral("color: %1; padding: 32px; background: transparent;")
                                            .arg(m_tokens.textMuted.name()));
                listLay->addWidget(emptyLbl);
            } else {
                const bool showWithoutDays = APPLICATION->settings()->get("ShowGameTimeWithoutDays").toBool();
                for (MinecraftInstance* inst : instances) {
                    QStringList metaParts;
                    if (PackProfile* profile = inst->getPackProfile()) {
                        const QString mcVer = profile->getComponentVersion(QStringLiteral("net.minecraft"));
                        if (!mcVer.isEmpty()) {
                            metaParts.append(mcVer);
                        }
                        const QString loader = shortLoaderLabel(profile);
                        metaParts.append(loader.isEmpty() ? QStringLiteral("Vanilla") : loader);
                    }
                    const int64_t played = inst->totalTimePlayed();
                    if (played > 0) {
                        metaParts.append(Time::prettifyDuration(played, showWithoutDays));
                    }

                    BatchDeleteRow::ItemInfo info;
                    info.id = inst->id();
                    info.name = inst->name();
                    info.meta = metaParts.join(QStringLiteral(" · "));
                    info.icon = APPLICATION->icons()->getIcon(inst->iconKey());
                    info.running = inst->isRunning();
                    info.shortcutCount = static_cast<int>(inst->shortcuts().size());

                    const bool initialCheck = !info.running && (deleteAll || preSet.contains(info.id));
                    auto* row = new BatchDeleteRow(info, initialCheck, [this](bool) { updateSummary(); }, container);
                    m_rows.append(row);
                    listLay->addWidget(row);
                }
            }

            listLay->addStretch(1);
            scroll->setWidget(container);
            root->addWidget(scroll, 1);
        }

        // Footer
        {
            auto* footer = new QHBoxLayout;
            footer->setSpacing(10);

            m_footerHint = new QLabel(this);
            QFont hf = font();
            if (!m_tokens.fontFamily.isEmpty()) {
                hf.setFamily(m_tokens.fontFamily);
            }
            hf.setPixelSize(11);
            m_footerHint->setFont(hf);
            m_footerHint->setStyleSheet(QStringLiteral("color: %1; background: transparent; border: none;")
                                            .arg(m_tokens.textMuted.name()));
            footer->addWidget(m_footerHint, 1);

            auto* cancelBtn = new BatchPillButton(
                QObject::tr("Cancel"), BatchPillButton::Kind::Neutral,
                [this] { reject(); }, 36, FaustIcons::Icon::Check, false, this);
            footer->addWidget(cancelBtn);

            m_confirmBtn = new BatchPillButton(
                QObject::tr("Delete Instances"), BatchPillButton::Kind::DangerSolid,
                [this] { accept(); }, 36, FaustIcons::Icon::Trash, true, this);
            footer->addWidget(m_confirmBtn);

            root->addLayout(footer);
        }

        updateSummary();
    }

    QStringList selectedIds() const
    {
        QStringList ids;
        for (const BatchDeleteRow* row : m_rows) {
            if (row && !row->isRunning() && row->isChecked()) {
                ids.append(row->instanceId());
            }
        }
        return ids;
    }

   protected:
    void showEvent(QShowEvent* event) override
    {
        QDialog::showEvent(event);
        DwmTitleBar::apply(this, m_tokens.bgDeep, m_tokens.textPrimary, m_tokens.isDark);
    }

   private:
    void setAllChecked(bool checked)
    {
        for (BatchDeleteRow* row : m_rows) {
            if (row && !row->isRunning()) {
                row->setChecked(checked);
            }
        }
        updateSummary();
    }

    void updateSummary()
    {
        int totalCount = static_cast<int>(m_rows.size());
        int runningCount = 0;
        int checkedCount = 0;
        int shortcutCount = 0;
        for (const BatchDeleteRow* row : m_rows) {
            if (!row) {
                continue;
            }
            if (row->isRunning()) {
                ++runningCount;
            } else if (row->isChecked()) {
                ++checkedCount;
                shortcutCount += row->shortcutCount();
            }
        }

        QString summary;
        if (checkedCount == 0) {
            summary = QObject::tr("None selected");
        } else {
            summary = QObject::tr("%1 of %2 selected").arg(checkedCount).arg(totalCount);
        }
        if (runningCount > 0) {
            summary += QObject::tr("  ·  %n running (locked)", "", runningCount);
        }
        m_countLabel->setText(summary);

        if (shortcutCount > 0) {
            m_footerHint->setText(QObject::tr("Also removes %n registered shortcut(s).", "", shortcutCount));
        } else {
            m_footerHint->setText(QString());
        }

        const int deletableCount = totalCount - runningCount;
        m_selectAllBtn->setEnabledState(deletableCount > 0 && checkedCount < deletableCount);
        m_uncheckAllBtn->setEnabledState(checkedCount > 0);

        if (checkedCount == 0) {
            m_confirmBtn->setText(QObject::tr("Delete Instances"));
            m_confirmBtn->setEnabledState(false);
        } else if (checkedCount == 1) {
            m_confirmBtn->setText(QObject::tr("Delete 1 Instance"));
            m_confirmBtn->setEnabledState(true);
        } else {
            m_confirmBtn->setText(QObject::tr("Delete %1 Instances").arg(checkedCount));
            m_confirmBtn->setEnabledState(true);
        }
    }

    DesignTokens m_tokens;
    QList<BatchDeleteRow*> m_rows;
    QLabel* m_countLabel = nullptr;
    QLabel* m_footerHint = nullptr;
    BatchPillButton* m_selectAllBtn = nullptr;
    BatchPillButton* m_uncheckAllBtn = nullptr;
    BatchPillButton* m_confirmBtn = nullptr;
};

void showBatchDeleteDialog(QWidget* parent,
                           const QStringList& preselectedIds,
                           bool deleteAll,
                           const QString& selectedIdBefore,
                           QAction* undoTrashAction,
                           FaustShell* shell,
                           const std::function<void()>& onSelectedDeleted)
{
    BatchDeleteDialog dlg(preselectedIds, deleteAll, parent);
    if (dlg.exec() != QDialog::Accepted) {
        return;
    }

    const QStringList toDelete = dlg.selectedIds();
    if (toDelete.isEmpty()) {
        return;
    }

    auto* instances = APPLICATION->instances();
    int deletedCount = 0;
    int skippedCount = 0;
    bool deletedSelected = false;

    for (const QString& id : toDelete) {
        MinecraftInstance* inst = instances->getInstanceById(id);
        if (!inst || inst->isRunning()) {
            ++skippedCount;
            continue;
        }
        if (!checkLinkedInstances(id, parent, QObject::tr("Deleting"))) {
            ++skippedCount;
            continue;
        }
        if (!selectedIdBefore.isEmpty() && id == selectedIdBefore) {
            deletedSelected = true;
        }
        if (!instances->trashInstance(id)) {
            instances->deleteInstance(id);
        }
        ++deletedCount;
    }

    if (undoTrashAction) {
        undoTrashAction->setEnabled(instances->trashedSomething());
    }

    if (deletedSelected) {
        APPLICATION->settings()->set("SelectedInstance", QString());
        if (onSelectedDeleted) {
            onSelectedDeleted();
        }
    }

    if (shell) {
        shell->setLibrarySelectMode(false);
        shell->refreshAll();
    }

    if (deletedCount > 0 && skippedCount == 0) {
        FaustAudio::play(FaustAudio::Sound::Delete);
        ToastNotification::showMessage(parent, QObject::tr("Deleted %n instance(s)", "", deletedCount), ToastKind::Success, 2800);
    } else if (deletedCount > 0 && skippedCount > 0) {
        FaustAudio::play(FaustAudio::Sound::Delete);
        ToastNotification::showMessage(
            parent, QObject::tr("Deleted %1 instance(s), skipped %2").arg(deletedCount).arg(skippedCount), ToastKind::Warning, 3200);
    } else if (skippedCount > 0) {
        FaustAudio::play(FaustAudio::Sound::Warning);
        ToastNotification::showMessage(
            parent, QObject::tr("Skipped %n running or linked instance(s)", "", skippedCount), ToastKind::Warning, 3000);
    }
}
}  // namespace

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent), ui(new Ui::MainWindow)
{
    ui->setupUi(this);

    auto* sharingAction = new QAction(tr("Shared Packs…"), this);
    sharingAction->setObjectName(QStringLiteral("actionSharedPacks"));
    connect(sharingAction, &QAction::triggered, this, &MainWindow::openPackSharing);
    ui->fileMenu->insertAction(ui->actionAddInstance, sharingAction);

    setWindowIcon(APPLICATION->logo());
    setWindowTitle(APPLICATION->applicationDisplayName());
#ifndef QT_NO_ACCESSIBILITY
    setAccessibleName(BuildConfig.LAUNCHER_DISPLAYNAME);
#endif

    // instance toolbar stuff
    {
        connect(ui->instanceToolBar, &QToolBar::orientationChanged, this, &MainWindow::updateInstanceToolBarOrientation);

        // FIXME: why doesn't this work when done in the UI file?
        ui->instanceToolBar->setMinimumWidth(168);

        // if you try to add a widget to a toolbar in a .ui file
        // qt designer will delete it when you save the file >:(
        // HACK: the toolbar interferes with the sizing for some reason
        auto* infoWidget = new QWidget(this);
        infoWidget->setObjectName(QStringLiteral("faustInstanceHeader"));
        m_instanceHeaderWidget = infoWidget;
        auto* infoLayout = new QVBoxLayout(infoWidget);
        infoLayout->setContentsMargins(8, 8, 8, 8);
        infoLayout->setSpacing(6);

        m_changeIconButton = new QToolButton(infoWidget);
        m_changeIconButton->setObjectName(QStringLiteral("changeIconButton"));
        m_changeIconButton->setIconSize({ 64, 64 });
        m_changeIconButton->setMinimumHeight(76);
        m_changeIconButton->setAutoRaise(true);
        updateInstanceToolIcon("default");
        m_changeIconButton->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        connect(m_changeIconButton, &QToolButton::clicked, this, &MainWindow::on_actionChangeInstIcon_triggered);
        infoLayout->addWidget(m_changeIconButton);

        m_nameLabel = new EditableLabel(infoWidget);
        m_nameLabel->setObjectName(QStringLiteral("nameLabel"));
        m_nameLabel->setText(tr("No Instance Selected"));
        connect(m_nameLabel, &EditableLabel::textChanged, this, [this](const QString& newName) {
            if (m_selectedInstance == nullptr) {
                return;
            }
            auto* instances = APPLICATION->instances();
            const auto oldName = m_selectedInstance->name();
            const bool ok = instances->setData(instances->index(instances->getInstIndex(m_selectedInstance)), newName, Qt::EditRole);
            if (!ok) {
                m_nameLabel->setText(m_selectedInstance->name());
                return;
            }

            handleInstanceRename(oldName, m_selectedInstance->name());
            m_nameLabel->setText(m_selectedInstance->name());
        });

        infoLayout->addWidget(m_nameLabel);

        m_metaLabel = new QLabel(infoWidget);
        m_metaLabel->setObjectName(QStringLiteral("instanceMetaLabel"));
        m_metaLabel->setAlignment(Qt::AlignCenter);
        m_metaLabel->setWordWrap(false);
        m_metaLabel->setText(QString());
        infoLayout->addWidget(m_metaLabel);

        m_instanceInfoWidget = ui->instanceToolBar->insertWidgetBefore(ui->actionLaunchInstance, infoWidget);
        Q_ASSERT(m_instanceInfoWidget != nullptr);

        m_instanceToolBarTopSeparator = ui->instanceToolBar->insertSeparator(ui->actionLaunchInstance);
    }

    // set the menu for the folders help, accounts, and export tool buttons
    {
        auto foldersMenuButton = dynamic_cast<QToolButton*>(ui->mainToolBar->widgetForAction(ui->actionFoldersButton));
        ui->actionFoldersButton->setMenu(ui->foldersMenu);
        foldersMenuButton->setPopupMode(QToolButton::InstantPopup);

        helpMenuButton = dynamic_cast<QToolButton*>(ui->mainToolBar->widgetForAction(ui->actionHelpButton));
        ui->actionHelpButton->setMenu(new QMenu(this));
        ui->actionHelpButton->menu()->addActions(ui->helpMenu->actions());
        ui->actionHelpButton->menu()->removeAction(ui->actionCheckUpdate);
        helpMenuButton->setPopupMode(QToolButton::InstantPopup);

        auto accountMenuButton = dynamic_cast<QToolButton*>(ui->mainToolBar->widgetForAction(ui->actionAccountsButton));
        accountMenuButton->setPopupMode(QToolButton::InstantPopup);

        auto exportInstanceMenu = new QMenu(this);
        exportInstanceMenu->addAction(ui->actionExportInstanceZip);
        exportInstanceMenu->addAction(ui->actionExportInstanceMrPack);
        exportInstanceMenu->addAction(ui->actionExportInstanceFlamePack);
        ui->actionExportInstance->setMenu(exportInstanceMenu);
    }

    // hide, disable and show stuff
    {
        ui->actionReportBug->setVisible(!BuildConfig.BUG_TRACKER_URL.isEmpty());
        ui->actionMATRIX->setVisible(!BuildConfig.MATRIX_URL.isEmpty());
        ui->actionDISCORD->setVisible(!BuildConfig.DISCORD_URL.isEmpty());
        ui->actionREDDIT->setVisible(!BuildConfig.SUBREDDIT_URL.isEmpty());

        ui->actionCheckUpdate->setVisible(APPLICATION->updaterEnabled());

#ifndef Q_OS_MACOS
        ui->actionAddToPATH->setVisible(false);
#endif

        // disabled until we have an instance selected
        ui->instanceToolBar->setEnabled(false);
        setInstanceActionsEnabled(false);

        // add a close button at the end of the main toolbar when running on gamescope / steam deck
        // this is only needed on gamescope because it defaults to an X11/XWayland session and
        // does not implement decorations
        if (qgetenv("XDG_CURRENT_DESKTOP") == "gamescope") {
            ui->mainToolBar->addAction(ui->actionCloseWindow);
        }

        ui->actionViewJavaFolder->setEnabled(BuildConfig.JAVA_DOWNLOADER_ENABLED);
    }

    {  // logs viewing
        connect(ui->actionViewLog, &QAction::triggered, this, [] { APPLICATION->showLogWindow(); });
    }

    // add the toolbar toggles to the view menu
    ui->viewMenu->addAction(ui->instanceToolBar->toggleViewAction());
    ui->viewMenu->addAction(ui->newsToolBar->toggleViewAction());

    updateThemeMenu();
    updateMainToolBar();
    // OSX magic.
    setUnifiedTitleAndToolBarOnMac(true);

    // Global shortcuts
    {
        // you can't set QKeySequence::StandardKey shortcuts in qt designer >:(
        ui->actionAddInstance->setShortcut(QKeySequence::New);
        ui->actionSettings->setShortcut(QKeySequence::Preferences);
        ui->actionUndoTrashInstance->setShortcut(QKeySequence::Undo);
        ui->actionDeleteInstance->setShortcuts({ QKeySequence(tr("Backspace")), QKeySequence::Delete });
        ui->actionCloseWindow->setShortcut(QKeySequence::Close);
        connect(ui->actionCloseWindow, &QAction::triggered, APPLICATION, &Application::closeCurrentWindow);

        // FIXME: This is kinda weird. and bad. We need some kind of managed shutdown.
        auto q = new QShortcut(QKeySequence::Quit, this);
        connect(q, &QShortcut::activated, APPLICATION, &Application::quit);
    }

    // Konami Code
    {
        secretEventFilter = new KonamiCode(this);
        connect(secretEventFilter, &KonamiCode::triggered, this, &MainWindow::konamiTriggered);
    }

    // Add the news label to the news toolbar.
    {
        m_newsChecker.reset(new NewsChecker(APPLICATION->network(), BuildConfig.NEWS_RSS_URL));
        newsLabel = new QToolButton();
        newsLabel->setIcon(QIcon::fromTheme("news"));
        newsLabel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
        newsLabel->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        newsLabel->setFocusPolicy(Qt::NoFocus);
        ui->newsToolBar->insertWidget(ui->actionMoreNews, newsLabel);

        connect(newsLabel, &QAbstractButton::clicked, this, &MainWindow::newsButtonClicked);
        connect(m_newsChecker.get(), &NewsChecker::newsLoaded, this, &MainWindow::updateNewsLabel);
        updateNewsLabel();
    }

    // Create the instance workspace container with inline search bar + InstanceView
    {
        auto* workspaceContainer = new QWidget(ui->centralWidget);
        workspaceContainer->setObjectName(QStringLiteral("faustWorkspaceContainer"));
        auto* workspaceLayout = new QVBoxLayout(workspaceContainer);
        workspaceLayout->setContentsMargins(0, 0, 0, 0);
        workspaceLayout->setSpacing(0);

        m_searchBar = new QFrame(workspaceContainer);
        m_searchBar->setObjectName(QStringLiteral("faustSearchBar"));
        auto* searchLayout = new QHBoxLayout(m_searchBar);
        searchLayout->setContentsMargins(16, 8, 16, 8);
        searchLayout->setSpacing(8);

        m_searchEdit = new QLineEdit(m_searchBar);
        m_searchEdit->setObjectName(QStringLiteral("faustSearchInput"));
        m_searchEdit->setPlaceholderText(tr("Search instances..."));
        m_searchEdit->setClearButtonEnabled(true);
        m_searchEdit->setMinimumHeight(28);
        m_searchEdit->installEventFilter(this);

        m_searchKeycap = new QLabel(QStringLiteral("Ctrl+F"), m_searchBar);
        m_searchKeycap->setObjectName(QStringLiteral("faustSearchKeycap"));
        m_searchKeycap->setAlignment(Qt::AlignCenter);
        m_searchKeycap->setFixedHeight(20);

        searchLayout->addWidget(m_searchEdit, 1);
        searchLayout->addWidget(m_searchKeycap, 0);
        workspaceLayout->addWidget(m_searchBar);

        view = new InstanceView(workspaceContainer);

        view->setSelectionMode(QAbstractItemView::SingleSelection);
        auto* delegate = new ListViewDelegate(this);
        view->setItemDelegate(delegate);
        view->setFrameShape(QFrame::NoFrame);
        // do not show ugly blue border on the mac
        view->setAttribute(Qt::WA_MacShowFocusRect, false);
        connect(delegate, &ListViewDelegate::textChanged, this, &MainWindow::handleInstanceRename);

        view->installEventFilter(this);
        view->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(view, &QWidget::customContextMenuRequested, this, &MainWindow::showInstanceContextMenu);
        connect(view, &InstanceView::droppedURLs, this, &MainWindow::processURLs, Qt::QueuedConnection);

        proxymodel = new InstanceProxyModel(this);
        proxymodel->setSourceModel(APPLICATION->instances());
        proxymodel->setFilterCaseSensitivity(Qt::CaseInsensitive);
        proxymodel->sort(0);
        connect(proxymodel, &InstanceProxyModel::dataChanged, this, &MainWindow::instanceDataChanged);

        connect(m_searchEdit, &QLineEdit::textChanged, this, [this](const QString& text) {
            proxymodel->setFilterFixedString(text.trimmed());
            view->setFilteredEmpty(!text.trimmed().isEmpty() && proxymodel->rowCount() == 0);
            view->updateGeometries();
        });

        auto* findShortcut = new QShortcut(QKeySequence::Find, this);
        connect(findShortcut, &QShortcut::activated, this, [this] {
            if (!isLegacyMode() && m_shell) {
                m_shell->focusSearch();
            } else if (m_searchEdit) {
                m_searchEdit->setFocus();
                m_searchEdit->selectAll();
            }
        });

        auto* refreshShortcut = new QShortcut(QKeySequence(Qt::Key_F5), this);
        connect(refreshShortcut, &QShortcut::activated, this, [this] { refreshInstances(); });

        auto* launchEnterShortcut = new QShortcut(QKeySequence(Qt::Key_Return), this);
        connect(launchEnterShortcut, &QShortcut::activated, this, [this] {
            if (isLegacyMode()) {
                return;
            }
            QWidget* fw = QApplication::focusWidget();
            if (qobject_cast<QLineEdit*>(fw) || qobject_cast<QTextEdit*>(fw) || qobject_cast<QComboBox*>(fw)) {
                return;
            }
            if (m_shell && (m_shell->activePage() == FaustNavRail::Page::Home || m_shell->activePage() == FaustNavRail::Page::Library)) {
                on_actionLaunchInstance_triggered();
            }
        });

        view->setModel(proxymodel);
        view->setSourceOfGroupCollapseStatus(
            [](const QString& groupName) -> bool { return APPLICATION->instances()->isGroupCollapsed(groupName); });
        connect(view, &InstanceView::groupStateChanged, APPLICATION->instances(), &InstanceList::on_GroupStateChanged);
        workspaceLayout->addWidget(view, 1);
        ui->horizontalLayout->addWidget(workspaceContainer);
    }
    // The cat background
    {
        // set the cat action priority here so you can still see the action in qt designer
        ui->actionCAT->setPriority(QAction::LowPriority);
        updateCatState();
        connect(ui->actionCAT, &QAction::toggled, this, &MainWindow::onCatToggled);
        connect(APPLICATION, &Application::currentCatChanged, this, &MainWindow::onCatChanged);
    }

    // Togglable status bar
    {
        bool statusBarVisible = APPLICATION->settings()->get("StatusBarVisible").toBool();
        ui->actionToggleStatusBar->setChecked(statusBarVisible);
        connect(ui->actionToggleStatusBar, &QAction::toggled, this, &MainWindow::setStatusBarVisibility);
        setStatusBarVisibility(statusBarVisible);
    }

    // Lock toolbars
    {
        bool toolbarsLocked = APPLICATION->settings()->get("ToolbarsLocked").toBool();
        ui->actionLockToolbars->setChecked(toolbarsLocked);
        connect(ui->actionLockToolbars, &QAction::toggled, this, &MainWindow::lockToolbars);
        lockToolbars(toolbarsLocked);
    }
    // start instance when double-clicked
    connect(view, &InstanceView::activated, this, &MainWindow::instanceActivated);

    // track the selection -- update the instance toolbar
    connect(view->selectionModel(), &QItemSelectionModel::currentChanged, this, &MainWindow::instanceChanged);

    // track icon changes and update the toolbar!
    connect(APPLICATION->icons(), &IconList::iconUpdated, this, &MainWindow::iconUpdated);

    // handle newly added instances
    connect(APPLICATION->instances(), &InstanceList::instanceSelectRequest, this, &MainWindow::instanceSelectRequest);

    // Watch all instances for LAN world hosting messages
    if (auto* instances = APPLICATION->instances()) {
        for (int i = 0; i < instances->count(); ++i) {
            attachLanWatcherToInstance(this, instances->at(i));
        }
        connect(instances, &QAbstractItemModel::rowsInserted, this, [this, instances](const QModelIndex&, int first, int last) {
            for (int i = first; i <= last; ++i) {
                if (i >= 0 && i < instances->count()) {
                    attachLanWatcherToInstance(this, instances->at(i));
                }
            }
        });
        connect(instances, &QAbstractItemModel::modelReset, this, [this, instances] {
            for (int i = 0; i < instances->count(); ++i) {
                attachLanWatcherToInstance(this, instances->at(i));
            }
        });
    }
    connect(FaustLan::LanShareService::instance(), &FaustLan::LanShareService::lanPortDetected, this,
            [this](const QString&, quint16 port, const QString&) {
                ToastNotification::showMessage(
                    this,
                    tr("LAN world on port %1 — invite link ready in Tools → Play Together").arg(port),
                    ToastKind::Success,
                    4200);
            });

    // When the global settings page closes, we want to know about it and update our state
    connect(APPLICATION, &Application::globalSettingsApplied, this, &MainWindow::globalSettingsClosed);

    m_statusLeft = new QLabel(tr("No instance selected"), this);
    m_statusCenter = new QLabel(tr("Total playtime: 0s"), this);
    m_keycapHints = new KeycapHintBar(this);
    statusBar()->setContentsMargins(8, 0, 8, 0);
    statusBar()->addPermanentWidget(m_statusLeft, 1);
    statusBar()->addPermanentWidget(m_keycapHints, 0);
    statusBar()->addPermanentWidget(m_statusCenter, 0);

    // Add "manage accounts" button, right align
    QWidget* spacer = new QWidget();
    spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    ui->mainToolBar->insertWidget(ui->actionAccountsButton, spacer);

    // Use undocumented property... https://stackoverflow.com/questions/7121718/create-a-scrollbar-in-a-submenu-qt
    ui->accountsMenu->setStyleSheet("QMenu { menu-scrollable: 1; }");

    repopulateAccountsMenu();

    // Update the menu when the active account changes.
    // Shouldn't have to use lambdas here like this, but if I don't, the compiler throws a fit.
    // Template hell sucks...
    connect(APPLICATION->accounts(), &AccountList::defaultAccountChanged, this, [this] { defaultAccountChanged(); });
    connect(APPLICATION->accounts(), &AccountList::listActivityChanged, this, [this] { defaultAccountChanged(); });
    connect(APPLICATION->accounts(), &AccountList::listChanged, this, [this] { defaultAccountChanged(); });

    // Show initial account
    defaultAccountChanged();

    // TODO: refresh accounts here?
    // auto accounts = APPLICATION->accounts();

    // load the news
    {
        m_newsChecker->reloadNews();
        updateNewsLabel();
    }

    if (APPLICATION->updaterEnabled()) {
        bool updatesAllowed = APPLICATION->updatesAreAllowed();
        updatesAllowedChanged(updatesAllowed);

        connect(ui->actionCheckUpdate, &QAction::triggered, this, &MainWindow::checkForUpdates);

        // set up the updater object.
        auto updater = APPLICATION->updater();

        if (updater) {
            connect(updater, &ExternalUpdater::canCheckForUpdatesChanged, this, &MainWindow::updatesAllowedChanged);
        }
    }

    connect(ui->actionUndoTrashInstance, &QAction::triggered, this, &MainWindow::undoTrashInstance);

    if (auto* themeManager = APPLICATION->themeManager()) {
        connect(themeManager, &ThemeManager::themeAboutToChange, this, [this](const QString&) {
            if (DesignTokens::current().themeCrossfade && isVisible()) {
                if (m_crossfadeOverlay) {
                    m_crossfadeOverlay->deleteLater();
                }
                m_crossfadeOverlay = ThemeCrossfadeOverlay::capture(this);
            }
        });
        connect(themeManager, &ThemeManager::themeApplied, this, [this](const QString&) {
            if (m_crossfadeOverlay) {
                m_crossfadeOverlay->start();
                m_crossfadeOverlay = nullptr;
            }
            updateThemeMenu();
        });
        connect(themeManager, &ThemeManager::tokensChanged, this, &MainWindow::applyDesignTokens);
    }

    setSelectedInstanceById(APPLICATION->settings()->get("SelectedInstance").toString());

    initFaustShell();
    applyShellMode();
    applyDesignTokens(DesignTokens::current());

    if (isLegacyMode()) {
        view->setFocus();
    } else if (m_shell) {
        m_shell->setFocus();
    }

    retranslateUi();
    maybeRunPreviewCapture();
}

// macOS always has a native menu bar, so these fixes are not applicable
// Other systems may or may not have a native menu bar (most do not - it seems like only Ubuntu Unity does)
#ifndef Q_OS_MACOS
void MainWindow::keyReleaseEvent(QKeyEvent* event)
{
    if (isLegacyMode() && event->key() == Qt::Key_Alt && !APPLICATION->settings()->get("MenuBarInsteadOfToolBar").toBool())
        ui->menuBar->setVisible(!ui->menuBar->isVisible());
    else
        QMainWindow::keyReleaseEvent(event);
}
#endif

void MainWindow::retranslateUi()
{
    if (m_selectedInstance) {
        m_statusLeft->setText(m_selectedInstance->getStatusbarDescription());
    } else {
        m_statusLeft->setText(tr("No instance selected"));
        m_nameLabel->setText(tr("No Instance Selected"));
    }

    ui->retranslateUi(this);

    MinecraftAccountPtr defaultAccount = APPLICATION->accounts()->defaultAccount();
    if (defaultAccount) {
        auto profileLabel = profileInUseFilter(defaultAccount->displayName(), defaultAccount->isInUse());
        ui->actionAccountsButton->setText(profileLabel);
    }

    m_changeIconButton->setToolTip(ui->actionChangeInstIcon->toolTip());
    if (m_searchEdit) {
        m_searchEdit->setPlaceholderText(tr("Search instances..."));
    }

    // replace the %1 with the launcher display name in some actions
    if (helpMenuButton->toolTip().contains("%1"))
        helpMenuButton->setToolTip(helpMenuButton->toolTip().arg(BuildConfig.LAUNCHER_DISPLAYNAME));

    for (auto action : ui->helpMenu->actions()) {
        if (action->text().contains("%1"))
            action->setText(action->text().arg(BuildConfig.LAUNCHER_DISPLAYNAME));
        if (action->toolTip().contains("%1"))
            action->setToolTip(action->toolTip().arg(BuildConfig.LAUNCHER_DISPLAYNAME));
    }
}

MainWindow::~MainWindow() {}

QMenu* MainWindow::createPopupMenu()
{
    QMenu* filteredMenu = QMainWindow::createPopupMenu();
    filteredMenu->removeAction(ui->mainToolBar->toggleViewAction());

    filteredMenu->addAction(ui->actionToggleStatusBar);
    filteredMenu->addAction(ui->actionLockToolbars);

    return filteredMenu;
}
void MainWindow::setStatusBarVisibility(bool state)
{
    statusBar()->setVisible(state);
    APPLICATION->settings()->set("StatusBarVisible", state);
}
void MainWindow::lockToolbars(bool state)
{
    ui->mainToolBar->setMovable(!state);
    ui->instanceToolBar->setMovable(!state);
    ui->newsToolBar->setMovable(!state);
    APPLICATION->settings()->set("ToolbarsLocked", state);
}

void MainWindow::konamiTriggered()
{
    QString gradient =
        " stop:0 rgba(125, 0, 0, 255), stop:0.166 rgba(125, 125, 0, 255), stop:0.333 rgba(0, 125, 0, 255), stop:0.5 rgba(0, 125, 125, "
        "255), stop:0.666 rgba(0, 0, 125, 255), stop:0.833 rgba(125, 0, 125, 255), stop:1 rgba(125, 0, 0, 255));";
    QString stylesheet = "background-color: qlineargradient(spread:pad, x1:0, y1:0, x2:1, y2:0," + gradient;
    if (ui->mainToolBar->styleSheet() == stylesheet) {
        ui->mainToolBar->setStyleSheet("");
        ui->instanceToolBar->setStyleSheet("");
        ui->centralWidget->setStyleSheet("");
        ui->newsToolBar->setStyleSheet("");
        ui->statusBar->setStyleSheet("");
        qDebug() << "Super Secret Mode DEACTIVATED!";
    } else {
        ui->mainToolBar->setStyleSheet(stylesheet);
        ui->instanceToolBar->setStyleSheet("background-color: qlineargradient(spread:pad, x1:0, y1:0, x2:0, y2:1," + gradient);
        ui->centralWidget->setStyleSheet("background-color: qlineargradient(spread:pad, x1:0, y1:0, x2:1, y2:1," + gradient);
        ui->newsToolBar->setStyleSheet(stylesheet);
        ui->statusBar->setStyleSheet(stylesheet);
        qDebug() << "Super Secret Mode ACTIVATED!";
    }
}

void MainWindow::showInstanceContextMenu(const QPoint& pos)
{
    auto* menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    QList<QAction*> actions;

    auto* actionSep = new QAction("", menu);
    actionSep->setSeparator(true);

    bool onInstance = view->indexAt(pos).isValid();
    if (onInstance) {
        // reuse the file menu actions
        actions = ui->fileMenu->actions();

        // remove the add instance action, launcher settings action and close action
        actions.removeFirst();
        actions.removeLast();
        actions.removeLast();

        actions.prepend(ui->actionChangeInstIcon);
        actions.prepend(ui->actionRenameInstance);

        // add header
        actions.prepend(actionSep);
        auto* actionVoid = new QAction(m_selectedInstance->name(), menu);
        actionVoid->setEnabled(false);
        actions.prepend(actionVoid);
    } else {
        auto group = view->groupNameAt(pos);

        auto* actionVoid = new QAction(group.isNull() ? BuildConfig.LAUNCHER_DISPLAYNAME : group, menu);
        actionVoid->setEnabled(false);

        auto* actionCreateInstance = new QAction(tr("&Create instance"), menu);
        actionCreateInstance->setToolTip(ui->actionAddInstance->toolTip());
        if (!group.isNull()) {
            QVariantMap instanceActionData;
            instanceActionData["group"] = group;
            actionCreateInstance->setData(instanceActionData);
        }

        connect(actionCreateInstance, &QAction::triggered, this, &MainWindow::on_actionAddInstance_triggered);

        actions.prepend(actionSep);
        actions.prepend(actionVoid);
        actions.append(actionCreateInstance);
        if (!group.isNull()) {
            auto* actionDeleteGroup = new QAction(tr("&Delete group"), menu);
            connect(actionDeleteGroup, &QAction::triggered, this, [this, group] { deleteGroup(group); });
            actions.append(actionDeleteGroup);

            auto* actionRenameGroup = new QAction(tr("&Rename group"), menu);
            connect(actionRenameGroup, &QAction::triggered, this, [this, group] { renameGroup(group); });
            actions.append(actionRenameGroup);

            QAction* actionChangeGroupIcon = new QAction(tr("Change group &icon"), this);
            connect(actionChangeGroupIcon, &QAction::triggered, this, [this, group] { setGroupIcon(group); });
            actions.append(actionChangeGroupIcon);

            if (!APPLICATION->instances()->getGroupIconKey(group).isEmpty()) {
                QAction* actionRemoveGroupIcon = new QAction(tr("Delete &group icon"), this);
                connect(actionRemoveGroupIcon, &QAction::triggered, this, [this, group] { removeGroupIcon(group); });
                actions.append(actionRemoveGroupIcon);
            }
        }
    }
    menu->addActions(actions);
    menu->popup(view->mapToGlobal(pos));
}

void MainWindow::updateMainToolBar()
{
    ui->menuBar->setVisible(APPLICATION->settings()->get("MenuBarInsteadOfToolBar").toBool());
    ui->mainToolBar->setVisible(ui->menuBar->isNativeMenuBar() || !APPLICATION->settings()->get("MenuBarInsteadOfToolBar").toBool());
}

void MainWindow::updateLaunchButton()
{
    QMenu* launchMenu = ui->actionLaunchInstance->menu();
    if (launchMenu)
        launchMenu->clear();
    else
        launchMenu = new QMenu(this);
    if (m_selectedInstance)
        m_selectedInstance->populateLaunchMenu(launchMenu);
    ui->actionLaunchInstance->setMenu(launchMenu);
}

void MainWindow::updateThemeMenu()
{
    QMenu* themeMenu = ui->actionChangeTheme->menu();

    if (themeMenu) {
        themeMenu->clear();
    } else {
        themeMenu = new QMenu(this);
    }

    auto themes = APPLICATION->themeManager()->getValidApplicationThemes();

    QActionGroup* themesGroup = new QActionGroup(this);

    for (auto* theme : themes) {
        QAction* themeAction = themeMenu->addAction(theme->name());

        themeAction->setCheckable(true);
        if (APPLICATION->settings()->get("ApplicationTheme").toString() == theme->id()) {
            themeAction->setChecked(true);
        }
        themeAction->setActionGroup(themesGroup);

        connect(themeAction, &QAction::triggered, this, [this, id = theme->id(), name = theme->name()]() {
            APPLICATION->themeManager()->setApplicationTheme(id);
            APPLICATION->settings()->set("ApplicationTheme", id);
            ToastNotification::showMessage(this, tr("Theme: %1").arg(name), ToastKind::Info, 2200);
        });
    }

    ui->actionChangeTheme->setMenu(themeMenu);
}

void MainWindow::repopulateAccountsMenu()
{
    ui->accountsMenu->clear();

    // NOTE: this is done so the accounts button text is not set to the accounts menu title
    QMenu* accountsButtonMenu = ui->actionAccountsButton->menu();
    if (accountsButtonMenu) {
        accountsButtonMenu->clear();
    } else {
        accountsButtonMenu = new QMenu(this);
        ui->actionAccountsButton->setMenu(accountsButtonMenu);
    }

    auto accounts = APPLICATION->accounts();
    MinecraftAccountPtr defaultAccount = accounts->defaultAccount();

    bool canChangeSkin = defaultAccount && (defaultAccount->accountType() == AccountType::MSA) && !defaultAccount->isActive();
    ui->actionManageSkins->setEnabled(canChangeSkin);

    QString active_profileId = "";
    if (defaultAccount) {
        // this can be called before accountMenuButton exists
        if (ui->actionAccountsButton) {
            auto profileLabel = profileInUseFilter(defaultAccount->displayName(), defaultAccount->isInUse());
            ui->actionAccountsButton->setText(profileLabel);
        }
    }

    QActionGroup* accountsGroup = new QActionGroup(this);

    if (accounts->count() <= 0) {
        ui->actionNoAccountsAdded->setEnabled(false);
        ui->accountsMenu->addAction(ui->actionNoAccountsAdded);
    } else {
        // TODO: Nicer way to iterate?
        for (int i = 0; i < accounts->count(); i++) {
            MinecraftAccountPtr account = accounts->at(i);
            auto profileLabel = profileInUseFilter(account->displayName(), account->isInUse());
            QAction* action = new QAction(profileLabel, this);
            action->setData(i);
            action->setCheckable(true);
            action->setActionGroup(accountsGroup);
            if (defaultAccount == account) {
                action->setChecked(true);
            }

            auto face = account->getFace();
            if (!face.isNull()) {
                action->setIcon(face);
            } else {
                action->setIcon(QIcon::fromTheme("noaccount"));
            }

            const int highestNumberKey = 9;
            if (i < highestNumberKey) {
                action->setShortcut(QKeySequence(tr("Ctrl+%1").arg(i + 1)));
            }

            ui->accountsMenu->addAction(action);
            connect(action, &QAction::triggered, this, &MainWindow::changeActiveAccount);
        }
    }

    ui->accountsMenu->addSeparator();

    ui->actionNoDefaultAccount->setData(-1);
    ui->actionNoDefaultAccount->setChecked(!defaultAccount);
    ui->actionNoDefaultAccount->setActionGroup(accountsGroup);

    ui->accountsMenu->addAction(ui->actionNoDefaultAccount);

    connect(ui->actionNoDefaultAccount, &QAction::triggered, this, &MainWindow::changeActiveAccount);

    ui->accountsMenu->addSeparator();
    ui->accountsMenu->addAction(ui->actionManageSkins);
    ui->accountsMenu->addAction(ui->actionManageAccounts);

    accountsButtonMenu->addActions(ui->accountsMenu->actions());
}

void MainWindow::updatesAllowedChanged(bool allowed)
{
    if (!APPLICATION->updaterEnabled()) {
        return;
    }
    ui->actionCheckUpdate->setEnabled(allowed);
}

/*
 * Assumes the sender is a QAction
 */
void MainWindow::changeActiveAccount()
{
    QAction* sAction = (QAction*)sender();

    // Profile's associated Mojang username
    if (sAction->data().typeId() != QMetaType::Int)
        return;

    QVariant action_data = sAction->data();
    bool valid = false;
    int index = action_data.toInt(&valid);
    if (!valid) {
        index = -1;
    }
    auto accounts = APPLICATION->accounts();
    accounts->setDefaultAccount(index == -1 ? nullptr : accounts->at(index));
    defaultAccountChanged();
}

void MainWindow::defaultAccountChanged()
{
    repopulateAccountsMenu();

    MinecraftAccountPtr account = APPLICATION->accounts()->defaultAccount();

    // FIXME: this needs adjustment for MSA
    if (account && account->profileName() != "") {
        auto profileLabel = profileInUseFilter(account->displayName(), account->isInUse());
        ui->actionAccountsButton->setText(profileLabel);
        auto face = account->getFace();
        if (face.isNull()) {
            ui->actionAccountsButton->setIcon(QIcon::fromTheme("noaccount"));
        } else {
            ui->actionAccountsButton->setIcon(face);
        }
        return;
    }

    // Set the icon to the "no account" icon.
    ui->actionAccountsButton->setIcon(QIcon::fromTheme("noaccount"));
    ui->actionAccountsButton->setText(tr("Accounts"));
}

bool MainWindow::eventFilter(QObject* obj, QEvent* ev)
{
    if (obj == m_searchEdit && ev->type() == QEvent::KeyPress) {
        auto* keyEvent = static_cast<QKeyEvent*>(ev);
        if (keyEvent->key() == Qt::Key_Escape) {
            if (!m_searchEdit->text().isEmpty()) {
                m_searchEdit->clear();
            }
            view->setFocus();
            return true;
        }
        if ((keyEvent->key() == Qt::Key_Return || keyEvent->key() == Qt::Key_Enter || keyEvent->key() == Qt::Key_Down) &&
            proxymodel->rowCount() > 0) {
            view->setFocus();
            if (!view->currentIndex().isValid()) {
                view->setCurrentIndex(proxymodel->index(0, 0));
            }
            return true;
        }
    }

    if (obj == view) {
        if (ev->type() == QEvent::KeyPress) {
            secretEventFilter->input(ev);
            auto* keyEvent = static_cast<QKeyEvent*>(ev);
            switch (keyEvent->key()) {
                case Qt::Key_Enter:
                case Qt::Key_Return:
                    if (m_selectedInstance && !m_selectedInstance->isRunning()) {
                        on_actionLaunchInstance_triggered();
                        return true;
                    }
                    break;
                case Qt::Key_Delete:
                    on_actionDeleteInstance_triggered();
                    return true;
                case Qt::Key_F5:
                    refreshInstances();
                    return true;
                case Qt::Key_F2:
                    on_actionRenameInstance_triggered();
                    return true;
                default:
                    break;
            }
        }
    }
    return QMainWindow::eventFilter(obj, ev);
}

void MainWindow::updateNewsLabel()
{
    if (m_newsChecker->isLoadingNews()) {
        newsLabel->setText(tr("Loading news..."));
        newsLabel->setEnabled(false);
        ui->actionMoreNews->setVisible(false);
    } else {
        QList<NewsEntryPtr> entries = m_newsChecker->getNewsEntries();
        if (entries.length() > 0) {
            newsLabel->setText(entries[0]->title);
            newsLabel->setEnabled(true);
            ui->actionMoreNews->setVisible(true);
        } else {
            newsLabel->setText(tr("No news available."));
            newsLabel->setEnabled(false);
            ui->actionMoreNews->setVisible(false);
        }
    }
}

void MainWindow::onCatToggled(bool state)
{
    setCatBackground(state);
    APPLICATION->settings()->set("TheCat", state);
}

void MainWindow::setCatBackground(bool enabled)
{
    view->setPaintCat(enabled);
    view->viewport()->repaint();
}

void MainWindow::updateCatState()
{
    SettingsObject* settings = APPLICATION->settings();
    const bool catEnabled = settings->get("EnableCat").toBool();
    bool catVisible = settings->get("TheCat").toBool();
    if (!catEnabled && catVisible) {
        settings->set("TheCat", false);
        catVisible = false;
    }

    ui->actionCAT->setVisible(catEnabled);
    ui->actionCAT->setChecked(catVisible);
    setCatBackground(catVisible);
}

void MainWindow::runModalTask(Task* task)
{
    connect(task, &Task::failed, this,
            [this](QString reason) { CustomMessageBox::selectable(this, tr("Error"), reason, QMessageBox::Critical)->show(); });
    connect(task, &Task::succeeded, this, [this, task]() {
        QStringList warnings = task->warnings();
        if (warnings.count()) {
            CustomMessageBox::selectable(this, tr("Warnings"), warnings.join('\n'), QMessageBox::Warning)->show();
        }
    });
    ProgressDialog loadDialog(this);
    loadDialog.showSkipButton();
    loadDialog.execWithTask(task);
}

void MainWindow::instanceFromInstanceTask(InstanceTask* rawTask)
{
    unique_qobject_ptr<Task> task(APPLICATION->instances()->wrapInstanceTask(rawTask));
    runModalTask(task.get());
}

void MainWindow::on_actionCopyInstance_triggered()
{
    if (!m_selectedInstance)
        return;

    CopyInstanceDialog copyInstDlg(m_selectedInstance, this);
    if (!copyInstDlg.exec())
        return;

    auto copyTask = new InstanceCopyTask(m_selectedInstance, copyInstDlg.getChosenOptions());
    copyTask->setName(copyInstDlg.instName());
    copyTask->setGroup(copyInstDlg.instGroup());
    copyTask->setIcon(copyInstDlg.iconKey());
    unique_qobject_ptr<Task> task(APPLICATION->instances()->wrapInstanceTask(copyTask));
    runModalTask(task.get());
}

void MainWindow::addInstance(const QString& url, const QMap<QString, QString>& extra_info)
{
    QString groupName;
    do {
        QObject* obj = sender();
        if (!obj)
            break;
        QAction* action = qobject_cast<QAction*>(obj);
        if (!action)
            break;
        auto map = action->data().toMap();
        if (!map.contains("group"))
            break;
        groupName = map["group"].toString();
    } while (0);

    if (groupName.isEmpty()) {
        groupName = APPLICATION->settings()->get("LastUsedGroupForNewInstance").toString();
    }

    NewInstanceDialog newInstDlg(groupName, url, extra_info, this);
    if (!newInstDlg.exec())
        return;

    APPLICATION->settings()->set("LastUsedGroupForNewInstance", newInstDlg.instGroup());
    APPLICATION->settings()->set("LastUsedInstDirForNewInstance", newInstDlg.instDir());

    InstanceTask* creationTask = newInstDlg.extractTask();
    if (creationTask) {
        instanceFromInstanceTask(creationTask);
    }
}

void MainWindow::on_actionAddInstance_triggered()
{
    addInstance();
}

void MainWindow::processURLs(QList<QUrl> urls)
{
    // NOTE: This loop only processes one dropped file!
    for (auto& url : urls) {
        if (url.isEmpty() || url.toString().trimmed().isEmpty())
            continue;

        qDebug() << "Processing" << url;

        // The isLocalFile() check below doesn't work as intended without an explicit scheme.
        if (url.scheme().isEmpty())
            url.setScheme("file");

        ModPlatform::IndexedVersion version;
        QMap<QString, QString> extra_info;
        QUrl local_url;
        if (!url.isLocalFile()) {  // download the remote resource and identify
            if (url.scheme().compare(QStringLiteral("faust"), Qt::CaseInsensitive) == 0) {
                const QString inviteUrl = url.toString();
                QTimer::singleShot(0, this, [this, inviteUrl] {
                    openLanShareDialog(this, LanShareDialog::Tab::Join, inviteUrl);
                });
                continue;
            }

            if (url.scheme().compare("modrinth", Qt::CaseInsensitive) == 0) {
                const auto packId = ModrinthAPI::getModpackIdFromUrl(url);
                if (!packId.isEmpty()) {
                    extra_info.insert("pack_id", packId);
                    addInstance(url.toString(), extra_info);
                } else {
                    CustomMessageBox::selectable(
                        this, tr("Error"),
                        tr("Unsupported Modrinth link.\n\nPrism Launcher currently only supports modpack links such as "
                           "modrinth://modpack/fabulously-optimized."),
                        QMessageBox::Critical)
                        ->show();
                }
                continue;
            }

            const bool isExternalURLImport = (url.host().toLower() == "import") || (url.path().startsWith("/import", Qt::CaseInsensitive));

            QUrl dl_url;
            if (url.scheme() == "curseforge" || (url.scheme() == BuildConfig.LAUNCHER_APP_BINARY_NAME && url.host() == "install")) {
                // need to find the download link for the modpack / resource
                // format of url curseforge://install?addonId=IDHERE&fileId=IDHERE
                // format of url binaryname://install?platform=curseforge&addonId=IDHERE&fileId=IDHERE
                QUrlQuery query(url);

                // check if this is a binaryname:// url
                if (url.scheme() == BuildConfig.LAUNCHER_APP_BINARY_NAME) {
                    // check this is an curseforge platform request
                    if (query.queryItemValue("platform").toLower() != "curseforge") {
                        qDebug() << "Invalid mod distribution platform:" << query.queryItemValue("platform");
                        continue;
                    }
                }

                if (query.allQueryItemValues("addonId").isEmpty() || query.allQueryItemValues("fileId").isEmpty()) {
                    qDebug() << "Invalid curseforge link:" << url;
                    continue;
                }

                auto addonId = query.allQueryItemValues("addonId")[0];
                auto fileId = query.allQueryItemValues("fileId")[0];

                extra_info.insert("pack_id", addonId);
                extra_info.insert("pack_version_id", fileId);

                auto [job, array] = FlameAPI::getFile(addonId, fileId);

                connect(job.get(), &Task::failed, this, [this](const QString& reason) {
                    CustomMessageBox::selectable(this, tr("Error"), reason, QMessageBox::Critical)->show();
                });
                connect(job.get(), &Task::succeeded, this, [this, array, addonId, fileId, &dl_url, &version] {
                    qDebug() << "Returned CFURL Json:\n" << array->toStdString().c_str();
                    auto doc = Json::requireDocument(*array);
                    if (!doc) {
                        CustomMessageBox::selectable(this, tr("Error"), doc.error(), QMessageBox::Critical)->show();
                        return;
                    }
                    auto data = doc->object()["data"].toObject();
                    // No way to find out if it's a mod or a modpack before here
                    // And also we need to check if it ends with .zip, instead of any better way
                    auto versionRes = FlameMod::loadIndexedPackVersion(data);
                    if (!versionRes) {
                        CustomMessageBox::selectable(this, tr("Error"), versionRes.error(), QMessageBox::Critical)->show();
                        return;
                    }
                    version = versionRes.value();
                    auto fileName = version.fileName;

                    // Have to use ensureString then use QUrl to get proper url encoding
                    dl_url = QUrl(version.downloadUrl);
                    if (!dl_url.isValid()) {
                        CustomMessageBox::selectable(
                            this, tr("Error"),
                            tr("The modpack, mod, or resource %1 is blocked for third-parties! Please download it manually.").arg(fileName),
                            QMessageBox::Critical)
                            ->show();
                        return;
                    }
                });

                {  // drop stack
                    ProgressDialog dlUrlDialod(this);
                    dlUrlDialod.showSkipButton();
                    dlUrlDialod.execWithTask(job.get());
                }

            } else if (url.scheme() == BuildConfig.LAUNCHER_APP_BINARY_NAME && !isExternalURLImport) {
                QVariantMap receivedData;
                const QUrlQuery query(url.query());
                const auto items = query.queryItems();
                for (auto it = items.begin(), end = items.end(); it != end; ++it)
                    receivedData.insert(it->first, it->second);
                emit APPLICATION->oauthReplyRecieved(receivedData);
                continue;
            } else if ((url.scheme() == "prismlauncher" || url.scheme() == BuildConfig.LAUNCHER_APP_BINARY_NAME) && isExternalURLImport) {
                // PrismLauncher URL protocol modpack import
                // works for any prism fork
                // preferred import format: prismlauncher://import?url=ENCODED
                const auto host = url.host().toLower();
                const auto path = url.path();

                QString encodedTarget;

                {
                    QUrlQuery query(url);
                    const auto values = query.allQueryItemValues("url");
                    if (!values.isEmpty()) {
                        encodedTarget = values.first();
                    }
                }

                // alternative import format: prismlauncher://import/ENCODED
                if (encodedTarget.isEmpty()) {
                    QString p = path;

                    if (p.startsWith("/import/", Qt::CaseInsensitive)) {
                        p = p.mid(QString("/import/").size());
                    } else if (host == "import" && p.startsWith("/")) {
                        p = p.mid(1);
                    }

                    if (!p.isEmpty() && p != "/import") {
                        encodedTarget = p;
                    }
                }

                if (encodedTarget.isEmpty()) {
                    CustomMessageBox::selectable(this, tr("Error"), tr("Invalid import link: missing 'url' parameter."),
                                                 QMessageBox::Critical)
                        ->show();
                    continue;
                }

                const QString decodedStr = QUrl::fromPercentEncoding(encodedTarget.toUtf8()).trimmed();

                QUrl target = QUrl::fromUserInput(decodedStr);

                // Validate: only allow http(s)
                if (!target.isValid() || (target.scheme() != "https" && target.scheme() != "http")) {
                    CustomMessageBox::selectable(this, tr("Error"), tr("Invalid import link: URL must be http(s)."), QMessageBox::Critical)
                        ->show();
                    continue;
                }

                const auto res = QMessageBox::question(
                    this, tr("Install modpack"),
                    tr("Do you want to download and import a modpack from:\n%1\n\nURL:\n%2").arg(target.host(), target.toString()),
                    QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);
                if (res != QMessageBox::Yes) {
                    continue;
                }

                dl_url = target;
            } else {
                dl_url = url;
            }

            if (!dl_url.isValid()) {
                continue;  // no valid url to download this resource
            }

            const QString path = dl_url.host() + '/' + dl_url.path();
            auto entry = APPLICATION->metacache()->resolveEntry("general", path);
            entry->setStale(true);
            auto dl_job = unique_qobject_ptr<NetJob>(new NetJob(tr("Modpack download"), APPLICATION->network()));
            dl_job->addNetAction(Net::ApiRequest::makeCached(dl_url, entry));
            auto archivePath = entry->getFullPath();

            bool dl_success = false;
            connect(dl_job.get(), &Task::failed, this,
                    [this](QString reason) { CustomMessageBox::selectable(this, tr("Error"), reason, QMessageBox::Critical)->show(); });
            connect(dl_job.get(), &Task::succeeded, this, [&dl_success] { dl_success = true; });

            {  // drop stack
                ProgressDialog dlUrlDialod(this);
                dlUrlDialod.showSkipButton();
                dlUrlDialod.execWithTask(dl_job.get());
            }

            if (!dl_success) {
                continue;  // no local file to identify
            }
            local_url = QUrl::fromLocalFile(archivePath);

        } else {
            local_url = url;
        }

        auto localFileName = QDir::toNativeSeparators(local_url.toLocalFile());
        QFileInfo localFileInfo(localFileName);

        if (localFileName.isEmpty() || !localFileInfo.exists()) {
            qDebug() << "Ignoring invalid path" << localFileName;
            continue;
        }

        auto type = ResourceUtils::identify(localFileInfo);

        if (ModPlatform::ResourceTypeUtils::g_VALID_RESOURCES.count(type) == 0) {  // probably instance/modpack
            addInstance(localFileName, extra_info);
            continue;
        }

        if (APPLICATION->instances()->count() <= 0) {
            CustomMessageBox::selectable(this, tr("No instance!"),
                                         tr("No instance available to add the resource to.\nPlease create a new instance before "
                                            "attempting to install this resource again."),
                                         QMessageBox::Critical)
                ->show();
            continue;
        }
        ImportResourceDialog dlg(localFileName, type, this);

        if (dlg.exec() != QDialog::Accepted)
            continue;

        qDebug() << "Adding resource" << localFileName << "to" << dlg.selectedInstanceKey;

        auto inst = APPLICATION->instances()->getInstanceById(dlg.selectedInstanceKey);
        auto minecraftInst = inst;

        switch (type) {
            case ModPlatform::ResourceType::ResourcePack:
                minecraftInst->resourcePackList()->installResourceWithFlameMetadata(localFileName, version);
                break;
            case ModPlatform::ResourceType::TexturePack:
                minecraftInst->texturePackList()->installResourceWithFlameMetadata(localFileName, version);
                break;
            case ModPlatform::ResourceType::DataPack:
                qWarning() << "Importing of Data Packs not supported at this time. Ignoring" << localFileName;
                break;
            case ModPlatform::ResourceType::Mod:
                minecraftInst->loaderModList()->installResourceWithFlameMetadata(localFileName, version);
                break;
            case ModPlatform::ResourceType::ShaderPack:
                minecraftInst->shaderPackList()->installResourceWithFlameMetadata(localFileName, version);
                break;
            case ModPlatform::ResourceType::World:
                minecraftInst->worldList()->installWorld(localFileInfo);
                break;
            case ModPlatform::ResourceType::Unknown:
            default:
                qDebug() << "Can't Identify" << localFileName << "Ignoring it.";
                break;
        }
    }
}

void MainWindow::on_actionREDDIT_triggered()
{
    DesktopServices::openUrl(QUrl(BuildConfig.SUBREDDIT_URL));
}

void MainWindow::on_actionDISCORD_triggered()
{
    DesktopServices::openUrl(QUrl(BuildConfig.DISCORD_URL));
}

void MainWindow::on_actionMATRIX_triggered()
{
    DesktopServices::openUrl(QUrl(BuildConfig.MATRIX_URL));
}

void MainWindow::on_actionChangeInstIcon_triggered()
{
    if (!m_selectedInstance)
        return;

    IconPickerDialog dlg(this);
    dlg.execWithSelection(m_selectedInstance->iconKey());
    if (dlg.result() == QDialog::Accepted) {
        m_selectedInstance->setIconKey(dlg.selectedIconKey);
        auto icon = APPLICATION->icons()->getIcon(dlg.selectedIconKey);
        ui->actionChangeInstIcon->setIcon(icon);
        m_changeIconButton->setIcon(icon);
    }
}

void MainWindow::iconUpdated(QString icon)
{
    if (icon == m_currentInstIcon) {
        updateInstanceToolIcon(icon);
    }
}

void MainWindow::updateInstanceToolIcon(QString new_icon)
{
    m_currentInstIcon = new_icon;
    auto icon = APPLICATION->icons()->getIcon(m_currentInstIcon);
    ui->actionChangeInstIcon->setIcon(icon);
    m_changeIconButton->setIcon(icon);
}

void MainWindow::setSelectedInstanceById(const QString& id)
{
    if (id.isNull())
        return;
    const QModelIndex index = APPLICATION->instances()->getInstanceIndexById(id);
    if (index.isValid()) {
        QModelIndex selectionIndex = proxymodel->mapFromSource(index);
        view->selectionModel()->setCurrentIndex(selectionIndex, QItemSelectionModel::ClearAndSelect);
        updateStatusCenter();
    }
}

void MainWindow::on_actionChangeInstGroup_triggered()
{
    if (!m_selectedInstance)
        return;

    InstanceId instId = m_selectedInstance->id();
    QString src(APPLICATION->instances()->getInstanceGroup(instId));

    QStringList groups = APPLICATION->instances()->getGroups();
    groups.prepend("");
    int index = groups.indexOf(src);
    bool ok = false;
    QString dst = QInputDialog::getItem(this, tr("Group name"), tr("Enter a new group name."), groups, index, true, &ok);
    dst = dst.simplified();

    if (ok) {
        APPLICATION->instances()->setInstanceGroup(instId, dst);
    }
}

void MainWindow::deleteGroup(QString group)
{
    Q_ASSERT(!group.isEmpty());

    const int reply = QMessageBox::question(this, tr("Delete group"), tr("Are you sure you want to delete the group '%1'?").arg(group),
                                            QMessageBox::Yes | QMessageBox::No);
    if (reply == QMessageBox::Yes)
        APPLICATION->instances()->deleteGroup(group);
}

void MainWindow::setGroupIcon(QString group)
{
    Q_ASSERT(!group.isEmpty());

    InstanceList* instances = APPLICATION->instances();

    IconPickerDialog dlg(this);
    dlg.execWithSelection(instances->getGroupIconKey(group));

    if (dlg.result() == QDialog::Accepted) {
        instances->setGroupIconKey(group, dlg.selectedIconKey);
        view->updateGeometries();
        view->viewport()->update();
    }
}

void MainWindow::removeGroupIcon(QString group)
{
    Q_ASSERT(!group.isEmpty());

    InstanceList* instances = APPLICATION->instances();
    instances->setGroupIconKey(group, "");
    view->updateGeometries();
    view->viewport()->update();
}

void MainWindow::renameGroup(QString group)
{
    Q_ASSERT(!group.isEmpty());

    QString name = QInputDialog::getText(this, tr("Rename group"), tr("Enter a new group name."), QLineEdit::Normal, group);
    name = name.simplified();
    if (name.isNull() || name == group)
        return;

    const bool empty = name.isEmpty();
    const bool duplicate = APPLICATION->instances()->getGroups().contains(name, Qt::CaseInsensitive) && group.toLower() != name.toLower();

    if (empty || duplicate) {
        QMessageBox::warning(this, tr("Cannot rename group"), empty ? tr("Cannot set empty name.") : tr("Group already exists. :/"));
        return;
    }

    APPLICATION->instances()->renameGroup(group, name);
    ToastNotification::showMessage(this, tr("Renamed group to %1").arg(name), ToastKind::Info, 2200);
}

void MainWindow::undoTrashInstance()
{
    if (!APPLICATION->instances()->undoTrashInstance()) {
        QMessageBox::warning(
            this, tr("Failed to undo trashing instance"),
            tr("Some instances and shortcuts could not be restored.\nPlease check your trashbin to manually restore them."));
    } else {
        ToastNotification::showMessage(this, tr("Restored deleted instance"), ToastKind::Success, 2600);
    }
    ui->actionUndoTrashInstance->setEnabled(APPLICATION->instances()->trashedSomething());
}

void MainWindow::on_actionViewLauncherRootFolder_triggered()
{
    DesktopServices::openPath(".");
}

void MainWindow::on_actionViewInstanceFolder_triggered()
{
    QString str = APPLICATION->settings()->get("InstanceDir").toString();
    DesktopServices::openPath(str);
}

void MainWindow::on_actionViewCentralModsFolder_triggered()
{
    DesktopServices::openPath(APPLICATION->settings()->get("CentralModsDir").toString(), true);
}

void MainWindow::on_actionViewSkinsFolder_triggered()
{
    DesktopServices::openPath(APPLICATION->settings()->get("SkinsDir").toString(), true);
}

void MainWindow::on_actionViewIconThemeFolder_triggered()
{
    DesktopServices::openPath(APPLICATION->themeManager()->getIconThemesFolder().path(), true);
}

void MainWindow::on_actionViewWidgetThemeFolder_triggered()
{
    DesktopServices::openPath(APPLICATION->themeManager()->getApplicationThemesFolder().path(), true);
}

void MainWindow::on_actionViewCatPackFolder_triggered()
{
    DesktopServices::openPath(APPLICATION->themeManager()->getCatPacksFolder().path(), true);
}

void MainWindow::on_actionViewIconsFolder_triggered()
{
    DesktopServices::openPath(APPLICATION->icons()->getDirectory(), true);
}

void MainWindow::on_actionViewLogsFolder_triggered()
{
    DesktopServices::openPath("logs", true);
}

void MainWindow::on_actionViewJavaFolder_triggered()
{
    DesktopServices::openPath(APPLICATION->javaPath(), true);
}

void MainWindow::on_actionViewTemplateFolder_triggered()
{
    DesktopServices::openPath(APPLICATION->settings()->get("TemplateDir").toString(), true);
}

void MainWindow::refreshInstances()
{
    APPLICATION->instances()->loadList();
}

void MainWindow::checkForUpdates()
{
    if (APPLICATION->updaterEnabled()) {
        APPLICATION->triggerUpdateCheck();
    } else {
        qWarning() << "Updater not set up. Cannot check for updates.";
    }
}

void MainWindow::on_actionSettings_triggered()
{
    APPLICATION->ShowGlobalSettings(this, "global-settings");
}

void MainWindow::globalSettingsClosed()
{
    proxymodel->invalidate();
    proxymodel->sort(0);
    if (isLegacyMode()) {
        updateMainToolBar();
        updateLaunchButton();
        updateStatusCenter();
        // This needs to be done to prevent UI elements disappearing in the event the config is changed
        // but Prism Launcher exits abnormally, causing the window state to never be saved:
        APPLICATION->settings()->set("MainWindowState", QString::fromUtf8(saveState().toBase64()));
    }
    updateThemeMenu();
    updateCatState();
    applyShellMode();
    if (m_shell) {
        m_shell->refreshAll();
        m_shell->refreshAccounts();
    }
    update();
}

void MainWindow::on_actionEditInstance_triggered()
{
    if (!m_selectedInstance)
        return;

    if (m_selectedInstance->canEdit()) {
        APPLICATION->showInstanceWindow(m_selectedInstance);
    } else {
        CustomMessageBox::selectable(this, tr("Instance not editable"),
                                     tr("This instance is not editable. It may be broken, invalid, or too old. Check logs for details."),
                                     QMessageBox::Critical)
            ->show();
    }
}

void MainWindow::on_actionManageSkins_triggered()
{
    auto account = APPLICATION->accounts()->defaultAccount();

    if (account && (account->accountType() == AccountType::MSA) && !account->isActive()) {
        SkinManageDialog dialog(this, account);
        dialog.exec();
    }
}

void MainWindow::on_actionManageAccounts_triggered()
{
    APPLICATION->ShowGlobalSettings(this, "accounts");
}

void MainWindow::on_actionReportBug_triggered()
{
    DesktopServices::openUrl(QUrl(BuildConfig.BUG_TRACKER_URL));
}

void MainWindow::on_actionClearMetadata_triggered()
{
    // This if contains side effects!
    if (!APPLICATION->metacache()->evictAll()) {
        CustomMessageBox::selectable(this, tr("Error"),
                                     tr("Metadata cache clear Failed!\nTo clear the metadata cache manually, press Folders -> Launcher "
                                        "Data, and after closing the launcher delete the folder named \"meta\"\n"),
                                     QMessageBox::Warning)
            ->show();
    }

    APPLICATION->metacache()->SaveNow();
}

#ifdef Q_OS_MACOS
void MainWindow::on_actionAddToPATH_triggered()
{
    auto binaryPath = APPLICATION->applicationFilePath();
    auto targetPath = QString("/usr/local/bin/%1").arg(BuildConfig.LAUNCHER_APP_BINARY_NAME);
    qDebug() << "Symlinking" << binaryPath << "to" << targetPath;

    QStringList args;
    args << "-e";
    args << QString("do shell script \"mkdir -p /usr/local/bin && ln -sf '%1' '%2'\" with administrator privileges")
                .arg(binaryPath, targetPath);
    auto outcome = QProcess::execute("/usr/bin/osascript", args);
    if (!outcome) {
        QMessageBox::information(this, tr("Successfully added %1 to PATH").arg(BuildConfig.LAUNCHER_DISPLAYNAME),
                                 tr("%1 was successfully added to your PATH. You can now start it by running `%2`.")
                                     .arg(BuildConfig.LAUNCHER_DISPLAYNAME, BuildConfig.LAUNCHER_APP_BINARY_NAME));
    } else {
        QMessageBox::critical(this, tr("Failed to add %1 to PATH").arg(BuildConfig.LAUNCHER_DISPLAYNAME),
                              tr("An error occurred while trying to add %1 to PATH").arg(BuildConfig.LAUNCHER_DISPLAYNAME));
    }
}
#endif

void MainWindow::on_actionOpenWiki_triggered()
{
    DesktopServices::openUrl(QUrl(BuildConfig.WIKI_URL));
}

void MainWindow::on_actionMoreNews_triggered()
{
    auto entries = m_newsChecker->getNewsEntries();
    NewsDialog news_dialog(entries, this);
    news_dialog.exec();
}

void MainWindow::newsButtonClicked()
{
    auto entries = m_newsChecker->getNewsEntries();
    NewsDialog news_dialog(entries, this);
    news_dialog.toggleArticleList();
    news_dialog.exec();
}

void MainWindow::onCatChanged(int)
{
    setCatBackground(APPLICATION->settings()->get("TheCat").toBool());
}

void MainWindow::on_actionAbout_triggered()
{
    AboutDialog dialog(this);
    dialog.exec();
}

void MainWindow::on_actionDeleteInstance_triggered()
{
    if (!m_selectedInstance) {
        return;
    }

    if (m_selectedInstance->isRunning()) {
        CustomMessageBox::selectable(this, tr("Cannot Delete Running Instance"),
                                     tr("The selected instance is currently running and cannot be deleted. Please stop the instance before "
                                        "attempting to delete it."),
                                     QMessageBox::Warning, QMessageBox::Ok)
            ->exec();
        return;
    }
    auto id = m_selectedInstance->id();

    QString shortcutStr;
    auto shortcuts = m_selectedInstance->shortcuts();
    if (!shortcuts.isEmpty())
        shortcutStr = tr(" and its %n registered shortcut(s)", "", shortcuts.size());
    auto response = CustomMessageBox::selectable(this, tr("Confirm Deletion"),
                                                 tr("You are about to delete \"%1\"%2.\n"
                                                    "This may be permanent and will completely delete the instance.\n\n"
                                                    "Are you sure?")
                                                     .arg(m_selectedInstance->name(), shortcutStr),
                                                 QMessageBox::Warning, QMessageBox::Yes | QMessageBox::No, QMessageBox::No)
                        ->exec();

    if (response != QMessageBox::Yes)
        return;

    if (!checkLinkedInstances(id, this, tr("Deleting")))
        return;

    if (APPLICATION->instances()->trashInstance(id)) {
        ui->actionUndoTrashInstance->setEnabled(APPLICATION->instances()->trashedSomething());
    } else {
        APPLICATION->instances()->deleteInstance(id);
    }
    APPLICATION->settings()->set("SelectedInstance", QString());
    selectionBad();
}

void MainWindow::on_actionExportInstanceZip_triggered()
{
    if (m_selectedInstance) {
        ExportInstanceDialog dlg(m_selectedInstance, this);
        dlg.exec();
    }
}

void MainWindow::on_actionExportInstanceMrPack_triggered()
{
    if (m_selectedInstance) {
        ExportPackDialog dlg(m_selectedInstance, this);
        dlg.exec();
    }
}

void MainWindow::on_actionExportInstanceFlamePack_triggered()
{
    if (m_selectedInstance) {
        if (auto cmp = m_selectedInstance->getPackProfile()->getComponent("net.minecraft");
            cmp && cmp->getVersionFile() && cmp->getVersionFile()->type == "snapshot") {
            QMessageBox msgBox(this);
            msgBox.setText("Snapshots are currently not supported by CurseForge modpacks.");
            msgBox.exec();
            return;
        }
        ExportPackDialog dlg(m_selectedInstance, this, ModPlatform::ResourceProvider::FLAME);
        dlg.exec();
    }
}

void MainWindow::on_actionRenameInstance_triggered()
{
    if (m_selectedInstance) {
        view->edit(view->currentIndex());
    }
}

void MainWindow::on_actionViewSelectedInstFolder_triggered()
{
    if (m_selectedInstance) {
        QString str = m_selectedInstance->instanceRoot();
        DesktopServices::openPath(QFileInfo(str));
    }
}

void MainWindow::closeEvent(QCloseEvent* event)
{
    // Save the window state and geometry.
    if (isLegacyMode()) {
        APPLICATION->settings()->set("MainWindowState", QString::fromUtf8(saveState().toBase64()));
    }
    APPLICATION->settings()->set("MainWindowGeometry", QString::fromUtf8(saveGeometry().toBase64()));
    event->accept();
    emit isClosing();
}

void MainWindow::showEvent(QShowEvent* event)
{
    QMainWindow::showEvent(event);
    const DesignTokens& tokens = DesignTokens::current();
    DwmTitleBar::apply(this, tokens.bgDeep, tokens.textPrimary, tokens.isDark);
}

void MainWindow::changeEvent(QEvent* event)
{
    if (event->type() == QEvent::LanguageChange) {
        retranslateUi();
    }
    QMainWindow::changeEvent(event);
}

void MainWindow::instanceActivated(QModelIndex index)
{
    if (!index.isValid())
        return;
    QString id = index.data(InstanceList::InstanceIDRole).toString();
    MinecraftInstance* inst = APPLICATION->instances()->getInstanceById(id);
    if (!inst)
        return;

    if (APPLICATION->settings()->get("EditInstanceOnDoubleClick").toBool()) {
        if (inst->canEdit()) {
            APPLICATION->showInstanceWindow(inst);
        } else {
            CustomMessageBox::selectable(
                this, tr("Instance not editable"),
                tr("This instance is not editable. It may be broken, invalid, or too old. Check logs for details."), QMessageBox::Critical)
                ->show();
        }
        return;
    }
    APPLICATION->launch(inst);
    ToastNotification::showMessage(this, tr("Launching %1").arg(inst->name()), ToastKind::Success, 2400);
}

void MainWindow::on_actionLaunchInstance_triggered()
{
    if (m_selectedInstance && !m_selectedInstance->isRunning()) {
        APPLICATION->launch(m_selectedInstance);
        ToastNotification::showMessage(this, tr("Launching %1").arg(m_selectedInstance->name()), ToastKind::Success, 2400);
    }
}

void MainWindow::on_actionKillInstance_triggered()
{
    if (m_selectedInstance && m_selectedInstance->isRunning()) {
        APPLICATION->kill(m_selectedInstance);
    }
}

void MainWindow::on_actionCreateInstanceShortcut_triggered()
{
    if (!m_selectedInstance)
        return;

    CreateShortcutDialog shortcutDlg(m_selectedInstance, this);
    if (!shortcutDlg.exec())
        return;
    shortcutDlg.createShortcut();
}

void MainWindow::taskEnd()
{
    QObject* sender = QObject::sender();
    if (sender == m_versionLoadTask)
        m_versionLoadTask = NULL;

    sender->deleteLater();
}

void MainWindow::startTask(Task* task)
{
    connect(task, &Task::succeeded, this, &MainWindow::taskEnd);
    connect(task, &Task::failed, this, &MainWindow::taskEnd);
    task->start();
}

void MainWindow::instanceChanged(const QModelIndex& current, [[maybe_unused]] const QModelIndex& previous)
{
    if (!current.isValid()) {
        APPLICATION->settings()->set("SelectedInstance", QString());
        selectionBad();
        return;
    }
    if (m_selectedInstance) {
        disconnect(m_selectedInstance, &BaseInstance::runningStatusChanged, this, &MainWindow::refreshCurrentInstance);
        disconnect(m_selectedInstance, &BaseInstance::profilerChanged, this, &MainWindow::refreshCurrentInstance);
    }
    QString id = current.data(InstanceList::InstanceIDRole).toString();
    m_selectedInstance = APPLICATION->instances()->getInstanceById(id);
    if (m_selectedInstance) {
        ui->instanceToolBar->setEnabled(true);
        setInstanceActionsEnabled(true);
        ui->actionLaunchInstance->setEnabled(m_selectedInstance->canLaunch());

        ui->actionKillInstance->setEnabled(m_selectedInstance->isRunning());
        ui->actionExportInstance->setEnabled(m_selectedInstance->canExport());
        m_nameLabel->setText(m_selectedInstance->name());
        updateInstanceMetaLabel();
        m_statusLeft->setText(m_selectedInstance->getStatusbarDescription());
        updateStatusCenter();
        updateInstanceToolIcon(m_selectedInstance->iconKey());

        updateLaunchButton();

        APPLICATION->settings()->set("SelectedInstance", m_selectedInstance->id());

        connect(m_selectedInstance, &BaseInstance::runningStatusChanged, this, &MainWindow::refreshCurrentInstance);
        connect(m_selectedInstance, &BaseInstance::profilerChanged, this, &MainWindow::refreshCurrentInstance);
        if (m_shell) {
            m_shell->setSelectedInstance(m_selectedInstance);
        }
    } else {
        APPLICATION->settings()->set("SelectedInstance", QString());
        selectionBad();
        return;
    }
}

void MainWindow::instanceSelectRequest(QString id)
{
    setSelectedInstanceById(id);
}

void MainWindow::instanceDataChanged(const QModelIndex& topLeft, const QModelIndex& bottomRight)
{
    auto current = view->selectionModel()->currentIndex();
    QItemSelection test(topLeft, bottomRight);
    if (test.contains(current)) {
        instanceChanged(current, current);
    }
}

void MainWindow::selectionBad()
{
    // start by reseting everything...
    m_selectedInstance = nullptr;
    m_statusLeft->setText(tr("No instance selected"));

    statusBar()->clearMessage();
    ui->instanceToolBar->setEnabled(false);
    setInstanceActionsEnabled(false);
    updateLaunchButton();
    m_nameLabel->setText(tr("No Instance Selected"));
    if (m_metaLabel) {
        m_metaLabel->setText(QString());
    }
    updateInstanceToolIcon("default");
    if (m_shell) {
        m_shell->setSelectedInstance(nullptr);
    }

    // ...and then see if we can enable the previously selected instance
    setSelectedInstanceById(APPLICATION->settings()->get("SelectedInstance").toString());
}

void MainWindow::checkInstancePathForProblems()
{
    QString instanceFolder = APPLICATION->settings()->get("InstanceDir").toString();
    if (FS::checkProblemticPathJava(QDir(instanceFolder))) {
        QMessageBox warning(this);
        warning.setText(tr("Your instance folder contains \'!\' and this is known to cause Java problems!"));
        warning.setInformativeText(tr("You have now two options: <br/>"
                                      " - change the instance folder in the settings <br/>"
                                      " - move this installation of %1 to a different folder")
                                       .arg(BuildConfig.LAUNCHER_DISPLAYNAME));
        warning.setDefaultButton(QMessageBox::Ok);
        warning.exec();
    }
    auto tempFolderText =
        tr("This is a problem: <br/>"
           " - The launcher will likely be deleted without warning by the operating system <br/>"
           " - close the launcher now and extract it to a real location, not a temporary folder");
    QString pathfoldername = QDir(instanceFolder).absolutePath();
    if (pathfoldername.contains("Rar$", Qt::CaseInsensitive)) {
        QMessageBox warning(this);
        warning.setText(tr("Your instance folder contains \'Rar$\' - that means you haven't extracted the launcher archive!"));
        warning.setInformativeText(tempFolderText);
        warning.setDefaultButton(QMessageBox::Ok);
        warning.exec();
    } else if (pathfoldername.startsWith(QDir::tempPath()) || pathfoldername.contains("/TempState/")) {
        QMessageBox warning(this);
        warning.setText(tr("Your instance folder is in a temporary folder: \'%1\'!").arg(QDir::tempPath()));
        warning.setInformativeText(tempFolderText);
        warning.setDefaultButton(QMessageBox::Ok);
        warning.exec();
    }
}

void MainWindow::updateStatusCenter()
{
    m_statusCenter->setVisible(APPLICATION->settings()->get("ShowGlobalGameTime").toBool());

    int64_t timePlayed = APPLICATION->instances()->getTotalPlayTime();
    if (timePlayed > 0) {
        m_statusCenter->setText(
            tr("Total playtime: %1")
                .arg(Time::prettifyDuration(timePlayed, APPLICATION->settings()->get("ShowGameTimeWithoutDays").toBool())));
    }
}
// "Instance actions" are actions that require an instance to be selected (i.e. "new instance" is not here)
// Actions that also require other conditions (e.g. a running instance) won't be changed.
void MainWindow::setInstanceActionsEnabled(bool enabled)
{
    ui->actionEditInstance->setEnabled(enabled);
    ui->actionChangeInstGroup->setEnabled(enabled);
    ui->actionViewSelectedInstFolder->setEnabled(enabled);
    ui->actionExportInstance->setEnabled(enabled);
    ui->actionDeleteInstance->setEnabled(enabled);
    ui->actionCopyInstance->setEnabled(enabled);
    ui->actionCreateInstanceShortcut->setEnabled(enabled);
}

void MainWindow::refreshCurrentInstance()
{
    auto current = view->selectionModel()->currentIndex();
    instanceChanged(current, current);
    if (m_shell) {
        m_shell->refreshInstanceState();
    }
}

void MainWindow::updateInstanceToolBarOrientation(Qt::Orientation orientation)
{
    ui->instanceToolBar->removeAction(ui->actionRenameInstance);
    ui->instanceToolBar->removeAction(ui->actionChangeInstIcon);

    if (orientation == Qt::Vertical) {
        m_instanceInfoWidget->setVisible(true);
    } else {
        m_instanceInfoWidget->setVisible(false);
        ui->instanceToolBar->insertActionBefore(m_instanceToolBarTopSeparator, ui->actionRenameInstance);
        ui->instanceToolBar->insertActionBefore(m_instanceToolBarTopSeparator, ui->actionChangeInstIcon);
    }
    // HACK: sync size (no, I don't know why this works)
    ui->instanceToolBar->resize(0, 0);
}

void MainWindow::handleInstanceRename(const QString& before, const QString& after)
{
    const auto newRoot = askToUpdateInstanceDirName(m_selectedInstance, before, after, this);
    if (newRoot.isEmpty()) {
        return;
    }

    auto oldID = m_selectedInstance->id();
    auto newID = QFileInfo(newRoot).fileName();
    QString origGroup(APPLICATION->instances()->getInstanceGroup(oldID));
    bool syncGroup = origGroup != GroupId() && oldID != newID;
    if (syncGroup) {
        APPLICATION->instances()->setInstanceGroup(oldID, GroupId());
    }

    refreshInstances();
    setSelectedInstanceById(newID);

    if (syncGroup) {
        APPLICATION->instances()->setInstanceGroup(newID, origGroup);
    }
    ToastNotification::showMessage(this, tr("Renamed to %1").arg(after), ToastKind::Info, 2200);
}

void MainWindow::updateInstanceMetaLabel()
{
    if (!m_metaLabel) {
        return;
    }
    if (!m_selectedInstance) {
        m_metaLabel->setText(QString());
        return;
    }
    if (m_selectedInstance->isRunning()) {
        m_metaLabel->setText(tr("Running"));
        return;
    }
    if (m_selectedInstance->hasVersionBroken()) {
        m_metaLabel->setText(tr("Version broken"));
        return;
    }
    if (m_selectedInstance->hasCrashed()) {
        m_metaLabel->setText(tr("Last launch crashed"));
        return;
    }

    QStringList parts;
    if (auto* profile = m_selectedInstance->getPackProfile()) {
        const QString mcVer = profile->getComponentVersion(QStringLiteral("net.minecraft"));
        const QString loader = shortLoaderLabel(profile);
        if (!mcVer.isEmpty()) {
            parts.append(mcVer);
        }
        if (!loader.isEmpty()) {
            parts.append(loader);
        }
    }
    m_metaLabel->setText(parts.join(QStringLiteral(" · ")));
}

void MainWindow::applyDesignTokens(const DesignTokens& tokens)
{
    const int ico = (tokens.density == UiDensity::Spacious && !tokens.compactToolbar) ? 18 : 16;
    ui->mainToolBar->setIconSize(QSize(ico, ico));
    ui->newsToolBar->setIconSize(QSize(ico, ico));
    if (QLayout* mainLay = ui->mainToolBar->layout()) {
        const int pad = tokens.compactToolbar ? 4 : 8;
        const int gap = tokens.compactToolbar ? 2 : 4;
        mainLay->setContentsMargins(pad, tokens.compactToolbar ? 2 : 4, pad, tokens.compactToolbar ? 2 : 4);
        mainLay->setSpacing(gap);
    }
    if (QLayout* newsLay = ui->newsToolBar->layout()) {
        const int pad = tokens.compactToolbar ? 4 : 8;
        newsLay->setContentsMargins(pad, 2, pad, 2);
        newsLay->setSpacing(4);
    }

    ui->mainToolBar->setToolButtonStyle(tokens.compactToolbar ? Qt::ToolButtonIconOnly : Qt::ToolButtonTextBesideIcon);

    if (m_searchBar) {
        if (QLayout* sLay = m_searchBar->layout()) {
            const int padX = tokens.padLg();
            const int padY = (tokens.density == UiDensity::Compact) ? 4 : 8;
            sLay->setContentsMargins(padX, padY, padX, padY);
            sLay->setSpacing(8);
        }
        m_searchBar->setStyleSheet(QStringLiteral("QFrame#faustSearchBar { background-color: %1; border: none; border-bottom: 1px solid %2; }")
                                       .arg(tokens.canvasBg.name(), tokens.hairline.name()));
    }

    if (m_searchKeycap) {
        m_searchKeycap->setVisible(tokens.showKeycaps);
        const int r = qMin(tokens.controlRadius(), 6);
        QFont capFont = m_searchKeycap->font();
        if (!tokens.monoFontFamily.isEmpty()) {
            capFont.setFamily(tokens.monoFontFamily);
        }
        capFont.setPixelSize(10);
        capFont.setWeight(QFont::Normal);
        capFont.setItalic(false);
        m_searchKeycap->setFont(capFont);
        m_searchKeycap->setStyleSheet(
            QStringLiteral(
                "QLabel#faustSearchKeycap { background-color: %1; color: %2; border: 1px solid %3; "
                "border-radius: %4px; padding: 0px 6px; }")
                .arg(tokens.raisedBg.name(), tokens.textMuted.name(), tokens.hairline.name())
                .arg(r));
    }

    if (m_instanceHeaderWidget) {
        const int r = tokens.cardRadius();
        m_instanceHeaderWidget->setStyleSheet(
            QStringLiteral(
                "QWidget#faustInstanceHeader { background-color: %1; border: 1px solid %2; border-radius: %3px; }"
                "QLabel#instanceMetaLabel { color: %4; background: transparent; border: none; }")
                .arg(tokens.cardBg.name(), tokens.hairline.name())
                .arg(r)
                .arg(tokens.textMuted.name()));
    }

    if (m_metaLabel) {
        QFont mf = m_metaLabel->font();
        if (!tokens.monoFontFamily.isEmpty()) {
            mf.setFamily(tokens.monoFontFamily);
        } else if (!tokens.fontFamily.isEmpty()) {
            mf.setFamily(tokens.fontFamily);
        }
        const int basePt = (tokens.fontSize >= 9 && tokens.fontSize <= 16) ? tokens.fontSize : font().pointSize();
        if (basePt > 0) {
            mf.setPointSize(qMax(9, basePt - 1));
        }
        mf.setWeight(QFont::Normal);
        mf.setItalic(false);
        m_metaLabel->setFont(mf);
    }

    if (m_keycapHints) {
        m_keycapHints->setVisible(tokens.showKeycaps);
        m_keycapHints->updateGeometry();
        m_keycapHints->update();
    }

    if (ui->instanceToolBar) {
        ui->instanceToolBar->applyDesignTokens(tokens);
    }

    if (view) {
        view->applyDesignTokens(tokens);
    }

    if (m_shell) {
        m_shell->applyDesignTokens(tokens);
    }

    DwmTitleBar::apply(this, tokens.bgDeep, tokens.textPrimary, tokens.isDark);

    updateInstanceMetaLabel();
    updateStatusCenter();
    update();
}

bool MainWindow::isLegacyMode() const
{
    return APPLICATION->settings()->get("UiLegacyMode").toBool();
}

void MainWindow::applyShellMode()
{
    if (!m_rootStack || !m_shell) {
        return;
    }

    if (isLegacyMode()) {
        m_rootStack->setCurrentIndex(1);
        updateMainToolBar();
        ui->instanceToolBar->show();
        ui->newsToolBar->show();
        setStatusBarVisibility(APPLICATION->settings()->get("StatusBarVisible").toBool());
    } else {
        m_rootStack->setCurrentIndex(0);
        ui->menuBar->hide();
        ui->mainToolBar->hide();
        ui->instanceToolBar->hide();
        ui->newsToolBar->hide();
        statusBar()->hide();
        const DesignTokens& tokens = DesignTokens::current();
        DwmTitleBar::apply(this, tokens.bgDeep, tokens.textPrimary, tokens.isDark);
    }
}

void MainWindow::toggleLegacyMode()
{
    const bool next = !isLegacyMode();
    APPLICATION->settings()->set("UiLegacyMode", next);
    applyShellMode();
    ToastNotification::showMessage(this, next ? tr("Switched to Classic Prism UI") : tr("Switched to Faust Shell"), ToastKind::Info, 2400);
}

void MainWindow::initFaustShell()
{
    if (m_shell) {
        return;
    }

    ShellActions actions;
    actions.launchSelected = [this] { on_actionLaunchInstance_triggered(); };
    actions.killSelected = [this] { on_actionKillInstance_triggered(); };
    actions.launchById = [this](const QString& id) {
        setSelectedInstanceById(id);
        if (m_selectedInstance) {
            if (m_selectedInstance->isRunning()) {
                APPLICATION->kill(m_selectedInstance);
            } else {
                APPLICATION->launch(m_selectedInstance);
                ToastNotification::showMessage(this, tr("Launching %1").arg(m_selectedInstance->name()), ToastKind::Success, 2400);
            }
        }
    };
    actions.activateById = [this](const QString& id) {
        setSelectedInstanceById(id);
        if (m_selectedInstance) {
            const QModelIndex idx = proxymodel->mapFromSource(APPLICATION->instances()->getInstanceIndexById(id));
            if (idx.isValid()) {
                instanceActivated(idx);
            }
        }
    };
    actions.selectInstance = [this](const QString& id) { setSelectedInstanceById(id); };
    actions.contextMenuForInstance = [this](const QString& id, const QPoint& globalPos) { showShellInstanceMenu(id, globalPos); };
    actions.addInstance = [this] { on_actionAddInstance_triggered(); };
    actions.editSelected = [this] { on_actionEditInstance_triggered(); };
    actions.openModsSelected = [this] {
        if (m_selectedInstance && m_selectedInstance->canEdit()) {
            APPLICATION->showInstanceWindow(m_selectedInstance, QStringLiteral("mods"));
        }
    };
    actions.openConsoleSelected = [this] {
        if (m_selectedInstance && m_selectedInstance->canEdit()) {
            APPLICATION->showInstanceWindow(m_selectedInstance, QStringLiteral("console"));
        }
    };
    actions.openFolderSelected = [this] { on_actionViewSelectedInstFolder_triggered(); };
    actions.copySelected = [this] { on_actionCopyInstance_triggered(); };
    actions.exportSelected = [this] { on_actionExportInstance_triggered(); };
    actions.sharedPacks = [this] { openPackSharing(); };
    actions.lanShare = [this] {
        const bool hosting = FaustLan::LanShareService::instance()->session().active;
        openLanShareDialog(this, hosting ? LanShareDialog::Tab::Host : LanShareDialog::Tab::Join);
    };
    actions.createShortcutSelected = [this] { on_actionCreateInstanceShortcut_triggered(); };
    actions.changeIconSelected = [this] { on_actionChangeInstIcon_triggered(); };
    actions.renameSelected = [this] {
        if (!m_selectedInstance) {
            return;
        }
        bool ok = false;
        const QString before = m_selectedInstance->name();
        const QString after = QInputDialog::getText(this, tr("Rename Instance"), tr("Instance name:"), QLineEdit::Normal, before, &ok).trimmed();
        if (ok && !after.isEmpty() && after != before) {
            auto* instances = APPLICATION->instances();
            if (instances->setData(instances->index(instances->getInstIndex(m_selectedInstance)), after, Qt::EditRole)) {
                handleInstanceRename(before, m_selectedInstance->name());
                if (m_shell) {
                    m_shell->refreshAll();
                }
            }
        }
    };
    actions.changeGroupSelected = [this] { on_actionChangeInstGroup_triggered(); };
    actions.deleteSelected = [this] { on_actionDeleteInstance_triggered(); };
    actions.deleteInstances = [this](const QStringList& ids, bool deleteAll) {
        const QString selectedIdBefore = m_selectedInstance ? m_selectedInstance->id() : QString();
        showBatchDeleteDialog(this, ids, deleteAll, selectedIdBefore, ui->actionUndoTrashInstance, m_shell,
                              [this] { selectionBad(); });
    };
    actions.refreshInstances = [this] { refreshInstances(); };
    actions.manageAccounts = [this] { on_actionManageAccounts_triggered(); };
    actions.manageSkins = [this] { on_actionManageSkins_triggered(); };
    actions.openSettings = [this] { on_actionSettings_triggered(); };
    actions.openGlobalLog = [this] { APPLICATION->showLogWindow(); };
    actions.openNews = [this] { on_actionMoreNews_triggered(); };
    actions.openAbout = [this] { on_actionAbout_triggered(); };
    actions.checkUpdates = [this] { checkForUpdates(); };
    actions.openWiki = [this] { on_actionOpenWiki_triggered(); };
    actions.openInstancesFolder = [this] { on_actionViewInstanceFolder_triggered(); };
    actions.openCentralModsFolder = [this] { on_actionViewCentralModsFolder_triggered(); };
    actions.openLogsFolder = [this] { on_actionViewLogsFolder_triggered(); };
    actions.openJavaFolder = [this] { on_actionViewJavaFolder_triggered(); };
    actions.undoTrash = [this] { undoTrashInstance(); };
    actions.toggleLegacyMode = [this] { toggleLegacyMode(); };
    actions.createMoreMenu = [this](QWidget* parent) { return createShellMoreMenu(parent); };

    QWidget* legacyCentral = takeCentralWidget();
    m_rootStack = new QStackedWidget(this);
    m_shell = new FaustShell(std::move(actions), m_rootStack);
    m_rootStack->addWidget(m_shell);
    if (legacyCentral) {
        m_rootStack->addWidget(legacyCentral);
    }
    setCentralWidget(m_rootStack);

    // Give the flagship shell generous proportions
    setMinimumSize(1120, 700);
    if (width() < 1200 || height() < 740) {
        resize(1280, 800);
    }
}

QMenu* MainWindow::createShellMoreMenu(QWidget* parent)
{
    auto* menu = new QMenu(parent);
    menu->addAction(ui->actionAddInstance);
    menu->addAction(ui->actionUndoTrashInstance);
    auto* batchDelAct = menu->addAction(
        FaustIcons::makeIcon(FaustIcons::Icon::Trash, DesignTokens::current().danger, 16), tr("Select & Delete Multiple..."));
    connect(batchDelAct, &QAction::triggered, this, [this] {
        if (m_shell) {
            m_shell->setActivePage(FaustNavRail::Page::Library, true);
            m_shell->setLibrarySelectMode(true);
        }
    });
    menu->addSeparator();
    auto* foldersSub = menu->addMenu(tr("Folders"));
    foldersSub->addActions(ui->foldersMenu->actions());
    menu->addAction(ui->actionViewLog);
    if (APPLICATION->updaterEnabled()) {
        menu->addAction(ui->actionCheckUpdate);
    }
    menu->addAction(ui->actionMoreNews);
    menu->addAction(ui->actionClearMetadata);
    menu->addSeparator();
    menu->addAction(ui->actionOpenWiki);
    if (!BuildConfig.DISCORD_URL.isEmpty()) {
        menu->addAction(ui->actionDISCORD);
    }
    if (!BuildConfig.MATRIX_URL.isEmpty()) {
        menu->addAction(ui->actionMATRIX);
    }
    if (!BuildConfig.SUBREDDIT_URL.isEmpty()) {
        menu->addAction(ui->actionREDDIT);
    }
    menu->addAction(ui->actionAbout);
    menu->addSeparator();
    auto* legacyAct = menu->addAction(tr("Classic Prism UI"));
    legacyAct->setCheckable(true);
    legacyAct->setChecked(isLegacyMode());
    connect(legacyAct, &QAction::triggered, this, &MainWindow::toggleLegacyMode);
    return menu;
}

void MainWindow::showShellInstanceMenu(const QString& id, const QPoint& globalPos)
{
    setSelectedInstanceById(id);
    if (!m_selectedInstance) {
        return;
    }

    auto* menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);

    auto* header = new QAction(m_selectedInstance->name(), menu);
    header->setEnabled(false);
    menu->addAction(header);
    menu->addSeparator();

    menu->addAction(ui->actionLaunchInstance);
    menu->addAction(ui->actionKillInstance);
    menu->addSeparator();

    auto* modsAct = menu->addAction(tr("Mods..."));
    connect(modsAct, &QAction::triggered, this, [this] {
        if (m_selectedInstance && m_selectedInstance->canEdit()) {
            APPLICATION->showInstanceWindow(m_selectedInstance, QStringLiteral("mods"));
        }
    });
    auto* consoleAct = menu->addAction(tr("Console..."));
    connect(consoleAct, &QAction::triggered, this, [this] {
        if (m_selectedInstance && m_selectedInstance->canEdit()) {
            APPLICATION->showInstanceWindow(m_selectedInstance, QStringLiteral("console"));
        }
    });
    menu->addAction(ui->actionEditInstance);
    menu->addAction(ui->actionViewSelectedInstFolder);
    menu->addSeparator();

    auto* renameAct = menu->addAction(tr("Rename..."));
    connect(renameAct, &QAction::triggered, this, [this] {
        if (!m_selectedInstance) {
            return;
        }
        bool ok = false;
        const QString before = m_selectedInstance->name();
        const QString after = QInputDialog::getText(this, tr("Rename Instance"), tr("Instance name:"), QLineEdit::Normal, before, &ok).trimmed();
        if (ok && !after.isEmpty() && after != before) {
            auto* instances = APPLICATION->instances();
            if (instances->setData(instances->index(instances->getInstIndex(m_selectedInstance)), after, Qt::EditRole)) {
                handleInstanceRename(before, m_selectedInstance->name());
                if (m_shell) {
                    m_shell->refreshAll();
                }
            }
        }
    });
    menu->addAction(ui->actionChangeInstIcon);
    menu->addAction(ui->actionChangeInstGroup);
    menu->addAction(ui->actionCopyInstance);
    menu->addAction(ui->actionExportInstance);
    auto* sharePack = menu->addAction(tr("Shared Pack / Invitation…"));
    connect(sharePack, &QAction::triggered, this, &MainWindow::openPackSharing);
    menu->addAction(ui->actionCreateInstanceShortcut);
    menu->addSeparator();
    menu->addAction(ui->actionDeleteInstance);

    menu->popup(globalPos);
}

void MainWindow::openPackSharing()
{
    PackSharingDialog dialog(m_selectedInstance, this);
    dialog.exec();
    if (m_shell) m_shell->refreshAll();
}

void MainWindow::maybeRunPreviewCapture()
{
    const QString previewDir = QString::fromLocal8Bit(qgetenv("FAUST_PREVIEW_DIR"));
    if (previewDir.isEmpty() || !m_shell) {
        return;
    }

    QDir().mkpath(previewDir);
    const QString originalTheme = APPLICATION->settings()->get("ApplicationTheme").toString();
    const bool originalCrossfade = APPLICATION->settings()->get("UiThemeCrossfade").toBool();
    const QString forcedTheme = QString::fromLocal8Bit(qgetenv("FAUST_PREVIEW_THEME"));

    APPLICATION->settings()->set("UiThemeCrossfade", false);
    resize(1280, 760);

    auto saveShot = [this, previewDir](const QString& fileName) {
        this->repaint();
        this->grab().save(previewDir + QLatin1Char('/') + fileName);
    };

    auto applyTempTheme = [](const QString& themeId) {
        if (!themeId.isEmpty()) {
            APPLICATION->themeManager()->setApplicationTheme(themeId);
        }
    };

    if (!forcedTheme.isEmpty()) {
        applyTempTheme(forcedTheme);
    } else {
        applyTempTheme(QStringLiteral("emerald_forge"));
    }
    m_shell->setActivePage(FaustNavRail::Page::Home, false);

    struct CaptureStep {
        int delayMs = 380;
        std::function<void()> run;
    };

    auto steps = std::make_shared<QList<CaptureStep>>();
    auto addStep = [steps](int delayMs, std::function<void()> fn) {
        steps->append(CaptureStep{ delayMs, std::move(fn) });
    };

    addStep(420, [this, saveShot, applyTempTheme] {
        saveShot(QStringLiteral("home_emerald.png"));
        applyTempTheme(QStringLiteral("neon_cyber"));
        m_shell->setActivePage(FaustNavRail::Page::Home, false);
    });
    addStep(380, [this, saveShot] {
        saveShot(QStringLiteral("home_presets.png"));
        m_shell->setActivePage(FaustNavRail::Page::Library, false);
    });
    addStep(360, [this, saveShot, applyTempTheme] {
        saveShot(QStringLiteral("library_cyber.png"));
        applyTempTheme(QStringLiteral("crimson_nether"));
        m_shell->setActivePage(FaustNavRail::Page::Themes, false);
    });
    addStep(360, [this, saveShot, applyTempTheme] {
        saveShot(QStringLiteral("themes_crimson.png"));
        const auto scrolls = m_shell->findChildren<QScrollArea*>();
        for (QScrollArea* s : scrolls) {
            if (s->isVisible() && s->verticalScrollBar() && s->verticalScrollBar()->maximum() > 200) {
                QScrollBar* vb = s->verticalScrollBar();
                for (int pos : { 100, 220, 340, 460, 560 }) {
                    vb->setValue(qMin(pos, vb->maximum()));
                    QApplication::processEvents();
                    this->repaint();
                }
                saveShot(QStringLiteral("themes_scrolled.png"));
                vb->setValue(vb->maximum());
                QApplication::processEvents();
                this->repaint();
                saveShot(QStringLiteral("themes_sounds.png"));
                vb->setValue(0);
                break;
            }
        }
        applyTempTheme(QStringLiteral("amethyst_end"));
        m_shell->setActivePage(FaustNavRail::Page::Home, false);
    });
    addStep(380, [this, saveShot, applyTempTheme] {
        saveShot(QStringLiteral("home_amethyst.png"));
        applyTempTheme(QStringLiteral("daylight_studio"));
        m_shell->setActivePage(FaustNavRail::Page::Home, false);
    });
    addStep(380, [this, saveShot, applyTempTheme] {
        saveShot(QStringLiteral("home_daylight.png"));
        applyTempTheme(QStringLiteral("winter_new_year"));
        m_shell->setActivePage(FaustNavRail::Page::Home, false);
    });
    addStep(380, [this, saveShot] {
        saveShot(QStringLiteral("home_newyear.png"));
        m_shell->setActivePage(FaustNavRail::Page::Accounts, false);
    });
    addStep(460, [this, saveShot] {
        saveShot(QStringLiteral("accounts_3d.png"));
        m_shell->setActivePage(FaustNavRail::Page::Themes, false);
    });
    addStep(380, [this, saveShot] {
        const auto scrolls = m_shell->findChildren<QScrollArea*>();
        for (QScrollArea* s : scrolls) {
            if (s->isVisible() && s->verticalScrollBar()) {
                s->verticalScrollBar()->setValue(0);
                QApplication::processEvents();
                this->repaint();
                break;
            }
        }
        saveShot(QStringLiteral("themes_newyear.png"));
        m_shell->setActivePage(FaustNavRail::Page::Library, false);
        m_shell->setLibrarySelectMode(true);
        m_shell->selectFirstInLibrary(4);
    });
    addStep(400, [this, saveShot, previewDir, originalTheme, originalCrossfade] {
        saveShot(QStringLiteral("library_multiselect.png"));
        m_shell->setLibrarySelectMode(false);
        m_shell->setActivePage(FaustNavRail::Page::Tools, false);
        QTimer::singleShot(380, this, [this, saveShot, previewDir, originalTheme, originalCrossfade] {
            saveShot(QStringLiteral("tools_hub.png"));
            DownloadSourceDialog dlg(this);
            dlg.show();
            QTimer::singleShot(2800, &dlg, [this, &dlg, previewDir, originalTheme, originalCrossfade] {
                dlg.repaint();
                dlg.grab().save(previewDir + QStringLiteral("/download_source_dialog.png"));
                dlg.setAdvancedExpanded(true, false);
                QApplication::processEvents();
                dlg.repaint();
                dlg.grab().save(previewDir + QStringLiteral("/download_source_expanded.png"));
                dlg.reject();
                APPLICATION->settings()->set("UiThemeCrossfade", originalCrossfade);
                APPLICATION->settings()->set("ApplicationTheme", originalTheme);
                if (!originalTheme.isEmpty()) {
                    APPLICATION->themeManager()->setApplicationTheme(originalTheme);
                }
                QApplication::quit();
            });
            dlg.exec();
        });
    });

    auto runStep = std::make_shared<std::function<void(int)>>();
    *runStep = [this, steps, runStep](int idx) {
        if (idx >= steps->size()) {
            return;
        }
        const CaptureStep& step = steps->at(idx);
        QTimer::singleShot(step.delayMs, this, [step, runStep, idx] {
            step.run();
            (*runStep)(idx + 1);
        });
    };
    (*runStep)(0);
}
