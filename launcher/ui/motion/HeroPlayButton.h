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
#include <QElapsedTimer>
#include <QPointF>
#include <QPointer>
#include <QString>
#include <QWidget>

#include "ui/themes/DesignTokens.h"

class QTimer;

/// Flagship large gradient PLAY button with glow bloom, hover sheen sweep,
/// click ripple, and live Launching / Running state morphing.
class HeroPlayButton : public QWidget {
    Q_OBJECT
   public:
    enum class State {
        Ready,
        Launching,
        Running,
        Disabled
    };

    explicit HeroPlayButton(QWidget* parent = nullptr);
    ~HeroPlayButton() override;

    void setState(State state);
    State state() const { return m_state; }

    void setLabel(const QString& label);
    void setSubLabel(const QString& subLabel);  // optional tiny subtitle (e.g., "1.21.4 · Fabric")
    void applyDesignTokens(const DesignTokens& tokens);

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

   signals:
    void clicked();

   protected:
    void paintEvent(QPaintEvent* event) override;
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;

   private:
    void ensureAnimationRunning();
    void tick();
    QString resolvedLabel() const;

    State m_state = State::Ready;
    QString m_label;
    QString m_subLabel;
    DesignTokens m_tokens;

    bool m_hovered = false;
    bool m_pressed = false;
    qreal m_hoverProg = 0.0;
    qreal m_pressProg = 0.0;
    qreal m_sheenPos = -1.0;       // active when [0..1]
    qreal m_idleSheenWait = 3.2;   // seconds until next subtle shimmer
    qreal m_rippleProg = -1.0;     // active when [0..1]
    QPointF m_rippleCenter;
    qreal m_phase = 0.0;           // continuous phase for Launching/Running

    QPointer<QTimer> m_timer;
    QElapsedTimer m_clock;
};
