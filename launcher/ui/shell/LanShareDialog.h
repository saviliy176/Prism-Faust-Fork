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

#include "lan/LanInvite.h"

class LanShareDialog : public QDialog {
    Q_OBJECT
   public:
    enum class Tab { Join, Host };

    explicit LanShareDialog(Tab initialTab = Tab::Join, const QString& initialInvite = QString(), QWidget* parent = nullptr);
    ~LanShareDialog() override = default;

    /// Selects a tab cleanly (0 = Join, 1 = Host).
    void setTab(Tab tab);
    /// Pre-fills and parses an invite string or host:port into the Join tab.
    void setJoinInput(const QString& input);

   signals:
    void joinRequested(const QString& instanceId, const QString& host, quint16 port);

   protected:
    void paintEvent(QPaintEvent* event) override;
    void showEvent(QShowEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

   private:
    struct State;
    State* m_state = nullptr;
};
