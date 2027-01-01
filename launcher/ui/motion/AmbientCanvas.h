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

#include <QElapsedTimer>
#include <QImage>
#include <QPixmap>
#include <QPointF>
#include <QPointer>
#include <QString>
#include <QWidget>
#include <vector>
#include <array>

#include "ui/themes/DesignTokens.h"

class QTimer;

/// Full-window animated atmospheric backdrop rendered behind FaustShell.
class AmbientCanvas : public QWidget {
    Q_OBJECT
   public:
    explicit AmbientCanvas(QWidget* parent = nullptr);
    ~AmbientCanvas() override;

    void applyDesignTokens(const DesignTokens& tokens);
    void setParallaxNorm(const QPointF& normXY);                      // [-1..+1, -1..+1] subtle mouse parallax
    void setEffectOverride(AmbientEffect effect, int intensity = -1); // live preview helper

    /// Blits the current live frame (aligned to canvas coordinates) into an opaque target painter.
    void paintSubRect(QPainter* target, const QPoint& originInCanvas, const QSize& targetSize);

   signals:
    void frameAdvanced();

   protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;

   private:
    struct Particle {
        qreal x = 0.0;        // normalized [0..1]
        qreal y = 0.0;        // normalized [0..1]
        qreal size = 1.0;     // logical px or scale factor
        qreal speed = 0.05;   // normalized units/sec
        qreal drift = 0.0;    // horizontal drift/sway amplitude
        qreal phase = 0.0;    // radians
        qreal rotation = 0.0; // radians
        qreal rotSpeed = 0.0; // rad/sec
        qreal depth = 0.5;    // [0..1] parallax & opacity layer
        int tintIdx = 0;      // 0..2 selects theme color
    };

    void tick();
    void updateTimerState();
    void seedParticles();
    void loadWallpaperIfNeeded(const QString& path);
    void paintAurora(QPainter& p, qreal w, qreal h, qreal intensity);
    void paintVoxels(QPainter& p, qreal w, qreal h, qreal intensity);
    void paintEmbers(QPainter& p, qreal w, qreal h, qreal intensity);
    void paintStarfield(QPainter& p, qreal w, qreal h, qreal intensity);
    void paintFrost(QPainter& p, qreal w, qreal h, qreal intensity);
    void paintCyberGrid(QPainter& p, qreal w, qreal h, qreal intensity);
    void paintNewYear(QPainter& p, qreal w, qreal h, qreal intensity);
    void ensureFrameCache();
    void ensureStaticLayers(const QSize& targetPx, qreal dpr);

    QPixmap m_frameCache;
    qreal m_cacheDpr = 1.0;
    bool m_frameDirty = true;
    QPixmap m_baseLayer;
    QPixmap m_wallpaperLayer;
    QPixmap m_vignetteLayer;
    std::array<QPixmap, 3> m_bloomSprites;
    QSize m_staticCacheSize;
    qreal m_staticCacheDpr = 0.0;
    bool m_staticDirty = true;

    QPointer<QTimer> m_timer;
    QElapsedTimer m_clock;
    qreal m_time = 2.5; // non-zero initial phase so static/reduced-motion snapshots look vivid

    DesignTokens m_tokens;
    AmbientEffect m_effect = AmbientEffect::Aurora;
    int m_intensity = 75;

    QPointF m_targetParallax;
    QPointF m_currentParallax;

    QImage m_wallpaper;
    QString m_loadedWallpaperPath;

    std::vector<Particle> m_particles;
    qreal m_shootingTimer = 2.2;
    qreal m_shootingProgress = -1.0;
    QPointF m_shootingStart;
    QPointF m_shootingDir;

    qreal m_fireworkTimer = 2.8;
    qreal m_fireworkProgress = 0.35; // initial mid-burst phase so static previews look festive immediately
    QPointF m_fireworkCenter{ 0.72, 0.24 };
    int m_fireworkColorIdx = 0;
};
