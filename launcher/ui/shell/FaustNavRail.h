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

#pragma once

#include <QColor>
#include <QPixmap>
#include <QString>
#include <QWidget>

#include "ui/themes/DesignTokens.h"

class QVariantAnimation;

class FaustNavRail : public QWidget {
    Q_OBJECT
   public:
    enum class Page {
        Home = 0,
        Library = 1,
        Themes = 2,
        Accounts = 3,
        Tools = 4
    };

    explicit FaustNavRail(QWidget* parent = nullptr);
    ~FaustNavRail() override = default;

    void setActivePage(Page page, bool animate = true);
    Page activePage() const { return m_activePage; }

    void setExpanded(bool expanded, bool animate = true);
    bool isExpanded() const { return m_expanded; }

    void setAccountSummary(const QString& displayName, const QPixmap& face, const QColor& statusColor, const QString& statusText);
    void applyDesignTokens(const DesignTokens& tokens);

    QSize sizeHint() const override;

   signals:
    void pageSelected(FaustNavRail::Page page);
    void expandToggled(bool expanded);
    void accountClicked();
    void settingsClicked();
    void moreClicked(const QPoint& globalPos);

   protected:
    void paintEvent(QPaintEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

   private:
    enum class HitZone {
        None,
        NavItem,
        ExpandToggle,
        AccountCard,
        SettingsBtn,
        MoreBtn
    };

    struct HitResult {
        HitZone zone = HitZone::None;
        int index = -1;
    };

    QRectF navItemRect(int index) const;
    QRectF expandToggleRect() const;
    QRectF accountCardRect() const;
    QRectF settingsBtnRect() const;
    QRectF moreBtnRect() const;
    HitResult hitTest(const QPointF& pos) const;
    qreal expandFactor() const { return m_expandProgress; }
    void syncPillTarget(bool animate);

    DesignTokens m_tokens;
    Page m_activePage = Page::Home;
    bool m_expanded = false;
    qreal m_expandProgress = 0.0;  // 0 = collapsed (84px), 1 = expanded (216px)
    qreal m_pillY = 0.0;
    qreal m_pillStartY = 0.0;
    qreal m_pillTargetY = 0.0;
    bool m_pillInitialized = false;

    HitResult m_hovered;
    HitResult m_pressed;

    QString m_accountName;
    QPixmap m_accountFace;
    QColor m_accountStatusColor;
    QString m_accountStatusText;

    QVariantAnimation* m_pillAnim = nullptr;
    QVariantAnimation* m_expandAnim = nullptr;
};
