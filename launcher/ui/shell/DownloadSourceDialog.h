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

#include <QDialog>

#include "ui/themes/DesignTokens.h"

class DownloadSourceDialog : public QDialog {
    Q_OBJECT
   public:
    explicit DownloadSourceDialog(QWidget* parent = nullptr);
    ~DownloadSourceDialog() override = default;

    /// Returns true if the user applied settings and the mode changed.
    bool modeChanged() const { return m_modeChanged; }
    /// Trigger an immediate live ping test across all official endpoints.
    void runDiagnostics();
    /// Toggle the expandable Advanced URLs drawer (useful for preview/UX).
    void setAdvancedExpanded(bool expanded, bool animate = true);

   protected:
    void paintEvent(QPaintEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;
    void closeEvent(QCloseEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

   private:
    struct State;

    void applyTokens(const DesignTokens& tokens);
    void setSelectedMode(const QString& mode, bool playSound);
    void updateActiveBadges();
    void updateAdvancedCustomCount();
    void updateRecommendationBadge();
    void updateSourceCardStatuses();
    void startBackgroundAnim();
    void stopBackgroundAnim();
    void paintBackdrop(QPainter& p, const QSize& size, const QPoint& originOffset);
    void resetDefaults();
    void applyAndSave();

    bool m_modeChanged = false;
    State* m_state = nullptr;
};
