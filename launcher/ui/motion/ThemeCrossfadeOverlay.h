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

#include <QPixmap>
#include <QPointer>
#include <QWidget>

class QTimer;
class QVariantAnimation;

class ThemeCrossfadeOverlay : public QWidget {
    Q_OBJECT
   public:
    /// Captures a snapshot of `target` right now and returns an overlay ready to fade out.
    /// Call `start()` after the new theme/palette has been applied, or use `play()` for
    /// a convenient capture -> apply -> fade flow.
    static void play(QWidget* target, int durationMs = -1);
    static ThemeCrossfadeOverlay* capture(QWidget* target);
    void start(int durationMs = -1);

   protected:
    void paintEvent(QPaintEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

   private:
    explicit ThemeCrossfadeOverlay(QWidget* target, QPixmap snapshot);
    void finishImmediately();

    QPointer<QWidget> m_target;
    QPixmap m_snapshot;
    QPointer<QVariantAnimation> m_animation;
    QPointer<QTimer> m_safetyTimer;
    qreal m_opacity = 1.0;
    bool m_started = false;
    bool m_finishing = false;
};
