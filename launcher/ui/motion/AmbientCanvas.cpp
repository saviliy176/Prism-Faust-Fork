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

#include "ui/motion/AmbientCanvas.h"

#include <QFileInfo>
#include <QHideEvent>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>
#include <QRandomGenerator>
#include <QResizeEvent>
#include <QShowEvent>
#include <QTimer>
#include <QtMath>
#include <algorithm>
#include <cmath>
#include <numbers>

#include "ui/motion/MotionSystem.h"

namespace {
constexpr qreal kMaxDtSec = 0.25;
constexpr qreal kPi = std::numbers::pi_v<qreal>;
constexpr qreal kTwoPi = 2.0 * kPi;

QColor withAlphaF(QColor c, qreal alpha)
{
    c.setAlphaF(static_cast<float>(std::clamp(alpha, 0.0, 1.0)));
    return c;
}

QColor safeColor(const QColor& c, const QColor& fallback)
{
    return c.isValid() ? c : fallback;
}
}  // namespace

AmbientCanvas::AmbientCanvas(QWidget* parent) : QWidget(parent)
{
    setAttribute(Qt::WA_OpaquePaintEvent, true);
    setAttribute(Qt::WA_TransparentForMouseEvents, true);
    setFocusPolicy(Qt::NoFocus);

    auto* timer = new QTimer(this);
    timer->setTimerType(Qt::PreciseTimer);
    timer->setObjectName(QStringLiteral("FaustAmbientFrameTimer"));
    m_timer = timer;
    connect(timer, &QTimer::timeout, this, &AmbientCanvas::tick);

    m_tokens = DesignTokens::current();
    m_effect = m_tokens.effectMode;
    m_intensity = std::clamp(m_tokens.effectIntensity, 0, 100);

    seedParticles();
    loadWallpaperIfNeeded(m_tokens.backgroundImagePath);
    MotionSystem::watchWindowState(this, [this] { updateTimerState(); });
}

AmbientCanvas::~AmbientCanvas()
{
    if (m_timer) {
        m_timer->stop();
    }
}

void AmbientCanvas::applyDesignTokens(const DesignTokens& tokens)
{
    const bool effectChanged = (m_effect != tokens.effectMode);
    m_tokens = tokens;
    m_effect = tokens.effectMode;
    m_intensity = std::clamp(tokens.effectIntensity, 0, 100);

    loadWallpaperIfNeeded(tokens.backgroundImagePath);
    if (effectChanged) {
        seedParticles();
    }
    m_staticDirty = true;
    m_frameDirty = true;
    updateTimerState();
    emit frameAdvanced();
    update();
}

void AmbientCanvas::setParallaxNorm(const QPointF& normXY)
{
    m_targetParallax = QPointF(std::clamp(normXY.x(), -1.0, 1.0), std::clamp(normXY.y(), -1.0, 1.0));
    updateTimerState();
}

void AmbientCanvas::setEffectOverride(AmbientEffect effect, int intensity)
{
    const bool effectChanged = (m_effect != effect);
    m_effect = effect;
    if (intensity >= 0) {
        m_intensity = std::clamp(intensity, 0, 100);
    }
    if (effectChanged) {
        seedParticles();
    }
    m_staticDirty = true;
    m_frameDirty = true;
    updateTimerState();
    emit frameAdvanced();
    update();
}

void AmbientCanvas::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    updateTimerState();
}

void AmbientCanvas::hideEvent(QHideEvent* event)
{
    if (m_timer) {
        m_timer->stop();
    }
    QWidget::hideEvent(event);
}

void AmbientCanvas::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    m_staticDirty = true;
    m_frameDirty = true;
    emit frameAdvanced();
    update();
}

void AmbientCanvas::updateTimerState()
{
    if (!m_timer) {
        return;
    }
    const int interval = MotionSystem::frameIntervalMs(this);
    const bool movingEffect = m_effect != AmbientEffect::None && m_intensity > 0;
    const QPointF delta = m_targetParallax - m_currentParallax;
    const bool movingParallax = std::abs(delta.x()) > 0.001 || std::abs(delta.y()) > 0.001;
    const bool wantRun = interval > 0 && MotionSystem::shouldAnimate() && !m_tokens.reducedMotion &&
                         m_tokens.animationSpeed > 0.0 && (movingEffect || movingParallax);
    if (wantRun) {
        if (m_timer->interval() != interval) {
            m_timer->setInterval(interval);
        }
        if (!m_timer->isActive()) {
            m_clock.start();
            m_timer->start();
        }
    } else {
        m_timer->stop();
    }
}

void AmbientCanvas::tick()
{
    if (MotionSystem::frameIntervalMs(this) == 0) {
        updateTimerState();
        return;
    }
    const qreal rawDt = m_clock.isValid() ? static_cast<qreal>(m_clock.restart()) / 1000.0 : 0.016;
    const qreal dt = std::clamp(rawDt, 0.0, kMaxDtSec);
    const qreal speed = MotionSystem::speedFactor();
    if (speed <= 0.0) {
        updateTimerState();
        return;
    }

    const qreal step = dt * speed;
    if (m_effect != AmbientEffect::None && m_intensity > 0) {
        m_time += step;
    }

    // Smooth exponential parallax easing
    const qreal lerp = std::clamp(dt * 4.5, 0.0, 1.0);
    m_currentParallax.setX(m_currentParallax.x() + (m_targetParallax.x() - m_currentParallax.x()) * lerp);
    m_currentParallax.setY(m_currentParallax.y() + (m_targetParallax.y() - m_currentParallax.y()) * lerp);
    if (std::abs(m_currentParallax.x() - m_targetParallax.x()) <= 0.001 &&
        std::abs(m_currentParallax.y() - m_targetParallax.y()) <= 0.001) {
        m_currentParallax = m_targetParallax;
    }

    // Advance particles cleanly per mode
    for (auto& pt : m_particles) {
        switch (m_effect) {
            case AmbientEffect::Voxels:
                pt.y -= pt.speed * step;
                pt.x += std::sin(m_time * 0.45 + pt.phase) * pt.drift * step;
                pt.rotation += pt.rotSpeed * step;
                if (pt.y < -0.18) {
                    pt.y = 1.15;
                    pt.x = QRandomGenerator::global()->generateDouble();
                }
                break;
            case AmbientEffect::Embers:
                pt.y -= pt.speed * step;
                pt.x += std::sin(m_time * (1.2 + pt.depth) + pt.phase) * pt.drift * step;
                if (pt.y < -0.06) {
                    pt.y = 1.06;
                    pt.x = QRandomGenerator::global()->generateDouble();
                }
                if (pt.x < -0.05)
                    pt.x = 1.05;
                if (pt.x > 1.05)
                    pt.x = -0.05;
                break;
            case AmbientEffect::Frost:
                pt.y += pt.speed * step;
                pt.x += std::sin(m_time * 0.7 + pt.phase) * pt.drift * step;
                pt.rotation += pt.rotSpeed * step;
                if (pt.y > 1.08) {
                    pt.y = -0.08;
                    pt.x = QRandomGenerator::global()->generateDouble();
                }
                if (pt.x < -0.06)
                    pt.x = 1.06;
                if (pt.x > 1.06)
                    pt.x = -0.06;
                break;
            case AmbientEffect::Aurora:
                pt.y -= pt.speed * step * 0.4;
                pt.x += std::cos(m_time * 0.35 + pt.phase) * pt.drift * step;
                if (pt.y < -0.04) {
                    pt.y = 1.04;
                    pt.x = QRandomGenerator::global()->generateDouble();
                }
                break;
            case AmbientEffect::CyberGrid:
                pt.y -= pt.speed * step;
                if (pt.y < 0.05) {
                    pt.y = 0.98;
                    pt.x = QRandomGenerator::global()->generateDouble();
                }
                break;
            case AmbientEffect::Starfield:
                // Shooting star cadence
                break;
            case AmbientEffect::NewYear:
                if (pt.tintIdx < 3) {
                    // Falling snow with gentle sinusoidal sway and slow rotation
                    pt.y += pt.speed * step;
                    pt.x += std::sin(m_time * 0.65 + pt.phase) * pt.drift * step;
                    pt.rotation += pt.rotSpeed * step;
                    if (pt.y > 1.08) {
                        pt.y = -0.08;
                        pt.x = QRandomGenerator::global()->generateDouble();
                    }
                    if (pt.x < -0.06)
                        pt.x = 1.06;
                    if (pt.x > 1.06)
                        pt.x = -0.06;
                } else {
                    // Rising golden champagne sparkles
                    pt.y -= pt.speed * step;
                    pt.x += std::sin(m_time * 1.15 + pt.phase) * pt.drift * step;
                    if (pt.y < -0.06) {
                        pt.y = 1.06;
                        pt.x = QRandomGenerator::global()->generateDouble();
                    }
                    if (pt.x < -0.05)
                        pt.x = 1.05;
                    if (pt.x > 1.05)
                        pt.x = -0.05;
                }
                break;
            case AmbientEffect::None:
                break;
        }
    }

    if (m_effect == AmbientEffect::NewYear) {
        if (m_fireworkProgress >= 0.0) {
            m_fireworkProgress += step * 0.42;
            if (m_fireworkProgress > 1.0) {
                m_fireworkProgress = -1.0;
                m_fireworkTimer = 2.6 + QRandomGenerator::global()->generateDouble() * 3.8;
            }
        } else {
            m_fireworkTimer -= step;
            if (m_fireworkTimer <= 0.0) {
                auto* rng = QRandomGenerator::global();
                m_fireworkCenter = QPointF(0.18 + rng->generateDouble() * 0.64, 0.16 + rng->generateDouble() * 0.19);
                m_fireworkColorIdx = (m_fireworkColorIdx + 1) % 3;
                m_fireworkProgress = 0.0;
            }
        }
    }

    if (m_effect == AmbientEffect::Starfield) {
        if (m_shootingProgress >= 0.0) {
            m_shootingProgress += step * 1.15;
            if (m_shootingProgress > 1.0) {
                m_shootingProgress = -1.0;
                m_shootingTimer = 3.2 + QRandomGenerator::global()->generateDouble() * 4.5;
            }
        } else {
            m_shootingTimer -= step;
            if (m_shootingTimer <= 0.0) {
                auto* rng = QRandomGenerator::global();
                m_shootingStart = QPointF(0.15 + rng->generateDouble() * 0.65, 0.06 + rng->generateDouble() * 0.30);
                m_shootingDir = QPointF(0.28 + rng->generateDouble() * 0.14, 0.14 + rng->generateDouble() * 0.08);
                m_shootingProgress = 0.0;
            }
        }
    }

    m_frameDirty = true;
    emit frameAdvanced();
    update();
    if (m_effect == AmbientEffect::None || m_intensity == 0) {
        updateTimerState();
    }
}

void AmbientCanvas::seedParticles()
{
    m_particles.clear();
    QRandomGenerator rng(0xFA570201u + static_cast<quint32>(m_effect) * 97u);

    auto rand01 = [&rng]() { return rng.generateDouble(); };

    switch (m_effect) {
        case AmbientEffect::Aurora: {
            m_particles.reserve(36);
            for (int i = 0; i < 36; ++i) {
                Particle pt;
                pt.x = rand01();
                pt.y = rand01();
                pt.size = 1.4 + rand01() * 3.0;
                pt.speed = 0.012 + rand01() * 0.025;
                pt.drift = 0.006 + rand01() * 0.012;
                pt.phase = rand01() * kTwoPi;
                pt.depth = 0.25 + rand01() * 0.75;
                pt.tintIdx = i % 3;
                m_particles.push_back(pt);
            }
            break;
        }
        case AmbientEffect::Voxels: {
            m_particles.reserve(22);
            for (int i = 0; i < 22; ++i) {
                Particle pt;
                pt.depth = static_cast<qreal>(i) / 22.0; // sorted back-to-front
                pt.x = rand01();
                pt.y = rand01();
                pt.size = 18.0 + pt.depth * 36.0;
                pt.speed = 0.014 + pt.depth * 0.028;
                pt.drift = 0.006 + rand01() * 0.010;
                pt.phase = rand01() * kTwoPi;
                pt.rotation = (rand01() - 0.5) * 0.35;
                pt.rotSpeed = (rand01() - 0.5) * 0.22;
                pt.tintIdx = i % 3;
                m_particles.push_back(pt);
            }
            break;
        }
        case AmbientEffect::Embers: {
            m_particles.reserve(56);
            for (int i = 0; i < 56; ++i) {
                Particle pt;
                pt.depth = rand01();
                pt.x = rand01();
                pt.y = rand01();
                pt.size = 1.8 + pt.depth * 4.4;
                pt.speed = 0.032 + pt.depth * 0.075;
                pt.drift = 0.012 + rand01() * 0.024;
                pt.phase = rand01() * kTwoPi;
                pt.tintIdx = i % 3;
                m_particles.push_back(pt);
            }
            break;
        }
        case AmbientEffect::Starfield: {
            m_particles.reserve(110);
            for (int i = 0; i < 110; ++i) {
                Particle pt;
                pt.depth = rand01();
                pt.x = rand01();
                pt.y = rand01();
                pt.size = (pt.depth > 0.90) ? (2.6 + rand01() * 1.8) : (0.9 + pt.depth * 1.9);
                pt.phase = rand01() * kTwoPi;
                pt.speed = 0.6 + rand01() * 1.9; // twinkle frequency
                pt.tintIdx = i % 3;
                m_particles.push_back(pt);
            }
            m_shootingStart = QPointF(0.24, 0.14);
            m_shootingDir = QPointF(0.32, 0.16);
            m_shootingProgress = 0.38; // visible in static preview
            break;
        }
        case AmbientEffect::Frost: {
            m_particles.reserve(52);
            for (int i = 0; i < 52; ++i) {
                Particle pt;
                pt.depth = rand01();
                pt.x = rand01();
                pt.y = rand01();
                pt.size = 2.0 + pt.depth * 9.5;
                pt.speed = 0.018 + pt.depth * 0.042;
                pt.drift = 0.010 + rand01() * 0.018;
                pt.phase = rand01() * kTwoPi;
                pt.rotation = rand01() * kTwoPi;
                pt.rotSpeed = (rand01() - 0.5) * 0.7;
                pt.tintIdx = i % 3;
                m_particles.push_back(pt);
            }
            break;
        }
        case AmbientEffect::CyberGrid: {
            m_particles.reserve(30);
            for (int i = 0; i < 30; ++i) {
                Particle pt;
                pt.depth = rand01();
                pt.x = rand01();
                pt.y = 0.10 + rand01() * 0.85;
                pt.size = 1.6 + pt.depth * 3.4;
                pt.speed = 0.030 + pt.depth * 0.055;
                pt.phase = rand01() * kTwoPi;
                pt.tintIdx = i % 2;
                m_particles.push_back(pt);
            }
            break;
        }
        case AmbientEffect::NewYear: {
            m_particles.reserve(76);
            // Layered snowflakes (tintIdx 0..2)
            for (int i = 0; i < 54; ++i) {
                Particle pt;
                pt.depth = rand01();
                pt.x = rand01();
                pt.y = rand01();
                pt.size = 2.0 + pt.depth * 9.0;
                pt.speed = 0.015 + pt.depth * 0.036;
                pt.drift = 0.008 + rand01() * 0.016;
                pt.phase = rand01() * kTwoPi;
                pt.rotation = rand01() * kTwoPi;
                pt.rotSpeed = (rand01() - 0.5) * 0.55;
                pt.tintIdx = i % 3;
                m_particles.push_back(pt);
            }
            // Rising champagne gold sparkles (tintIdx 3..4)
            for (int i = 0; i < 22; ++i) {
                Particle pt;
                pt.depth = 0.30 + rand01() * 0.70;
                pt.x = rand01();
                pt.y = rand01();
                pt.size = 2.2 + pt.depth * 3.2;
                pt.speed = 0.020 + pt.depth * 0.036;
                pt.drift = 0.009 + rand01() * 0.015;
                pt.phase = rand01() * kTwoPi;
                pt.tintIdx = 3 + (i % 2);
                m_particles.push_back(pt);
            }
            m_fireworkCenter = QPointF(0.72, 0.24);
            m_fireworkProgress = 0.35;
            m_fireworkTimer = 2.8;
            m_fireworkColorIdx = 0;
            break;
        }
        case AmbientEffect::None:
            break;
    }
}

void AmbientCanvas::loadWallpaperIfNeeded(const QString& path)
{
    if (path == m_loadedWallpaperPath) {
        return;
    }
    m_loadedWallpaperPath = path;
    m_wallpaper = QImage();
    if (!path.isEmpty() && QFileInfo::exists(path)) {
        QImage img(path);
        if (!img.isNull()) {
            m_wallpaper = img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        }
    }
}

void AmbientCanvas::paintSubRect(QPainter* target, const QPoint& originInCanvas, const QSize& targetSize)
{
    if (!target || targetSize.isEmpty() || width() <= 0 || height() <= 0) {
        return;
    }
    ensureFrameCache();
    if (m_frameCache.isNull()) {
        target->fillRect(QRect(QPoint(0, 0), targetSize), safeColor(m_tokens.bgDeep, QColor(QStringLiteral("#071110"))));
        return;
    }
    const qreal dpr = m_frameCache.devicePixelRatio();
    const QRectF srcRect(static_cast<qreal>(originInCanvas.x()) * dpr, static_cast<qreal>(originInCanvas.y()) * dpr,
                         static_cast<qreal>(targetSize.width()) * dpr, static_cast<qreal>(targetSize.height()) * dpr);
    target->drawPixmap(QRectF(0.0, 0.0, static_cast<qreal>(targetSize.width()), static_cast<qreal>(targetSize.height())),
                       m_frameCache, srcRect);
}

void AmbientCanvas::paintEvent(QPaintEvent* /*event*/)
{
    ensureFrameCache();
    if (m_frameCache.isNull()) {
        return;
    }
    QPainter p(this);
    p.drawPixmap(0, 0, m_frameCache);
}

void AmbientCanvas::ensureStaticLayers(const QSize& targetPx, qreal dpr)
{
    if (!m_staticDirty && m_staticCacheSize == targetPx && qAbs(m_staticCacheDpr - dpr) < 0.01) {
        return;
    }
    m_staticCacheSize = targetPx;
    m_staticCacheDpr = dpr;
    m_staticDirty = false;
    const qreal w = width();
    const qreal h = height();
    const qreal maxDim = std::max(w, h);
    const QColor bgDeep = safeColor(m_tokens.bgDeep, QColor(QStringLiteral("#071110")));
    const QColor bgMid = safeColor(m_tokens.bgMid, QColor(QStringLiteral("#0B1F1B")));
    const QColor glow1 = safeColor(m_tokens.bgGlow1, QColor(QStringLiteral("#10B981")));
    const QColor glow2 = safeColor(m_tokens.bgGlow2, QColor(QStringLiteral("#06B6D4")));
    const QColor accent2 = safeColor(m_tokens.accent2, glow2);
    const qreal intensity = static_cast<qreal>(std::clamp(m_intensity, 0, 100)) / 100.0;

    m_baseLayer = QPixmap(targetPx);
    m_baseLayer.setDevicePixelRatio(dpr);
    {
        QPainter p(&m_baseLayer);
        QLinearGradient base(0.0, 0.0, w, h);
        base.setColorAt(0.0, bgDeep);
        base.setColorAt(0.55, QColor::fromRgbF(bgDeep.redF() * 0.45f + bgMid.redF() * 0.55f,
            bgDeep.greenF() * 0.45f + bgMid.greenF() * 0.55f, bgDeep.blueF() * 0.45f + bgMid.blueF() * 0.55f));
        base.setColorAt(1.0, bgMid);
        p.fillRect(rect(), base);
    }

    m_wallpaperLayer = QPixmap();
    if (!m_wallpaper.isNull()) {
        const QSizeF target(w + 40.0, h + 40.0);
        m_wallpaperLayer = QPixmap(qMax(1, qRound(target.width() * dpr)), qMax(1, qRound(target.height() * dpr)));
        m_wallpaperLayer.setDevicePixelRatio(dpr);
        m_wallpaperLayer.fill(bgDeep);
        QPainter p(&m_wallpaperLayer);
        const qreal scale = std::max(target.width() / m_wallpaper.width(), target.height() / m_wallpaper.height());
        const QSizeF scaled(m_wallpaper.width() * scale, m_wallpaper.height() * scale);
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);
        p.drawImage(QRectF((target.width() - scaled.width()) * 0.5, (target.height() - scaled.height()) * 0.5,
            scaled.width(), scaled.height()), m_wallpaper);
        p.fillRect(QRectF(QPointF(), target), withAlphaF(bgDeep, std::clamp(m_tokens.backgroundDim, 0, 90) / 100.0));
    }

    const qreal bloomScale = m_tokens.isDark ? 0.16 + intensity * 0.16 : 0.12 + intensity * 0.12;
    const QColor colors[] = { glow1, glow2, accent2 };
    const qreal radii[] = { maxDim * 0.48, maxDim * 0.52, maxDim * 0.40 };
    const qreal alphas[] = { bloomScale, bloomScale * 0.90, bloomScale * 0.65 };
    for (size_t i = 0; i < m_bloomSprites.size(); ++i) {
        const qreal diameter = radii[i] * 2.0;
        auto& sprite = m_bloomSprites[i];
        sprite = QPixmap(qMax(1, qCeil(diameter * dpr)), qMax(1, qCeil(diameter * dpr)));
        sprite.setDevicePixelRatio(dpr);
        sprite.fill(Qt::transparent);
        QPainter p(&sprite);
        p.setRenderHint(QPainter::Antialiasing, true);
        const QPointF center(radii[i], radii[i]);
        QRadialGradient gradient(center, radii[i]);
        gradient.setColorAt(0.0, withAlphaF(colors[i], alphas[i]));
        gradient.setColorAt(0.45, withAlphaF(colors[i], alphas[i] * 0.42));
        gradient.setColorAt(1.0, withAlphaF(colors[i], 0.0));
        p.setPen(Qt::NoPen);
        p.setBrush(gradient);
        p.drawEllipse(center, radii[i], radii[i]);
    }

    m_vignetteLayer = QPixmap();
    if (m_tokens.isDark) {
        m_vignetteLayer = QPixmap(targetPx);
        m_vignetteLayer.setDevicePixelRatio(dpr);
        m_vignetteLayer.fill(Qt::transparent);
        QPainter p(&m_vignetteLayer);
        QRadialGradient vignette(QPointF(w * 0.5, h * 0.48), maxDim * 0.72);
        vignette.setColorAt(0.0, QColor(0, 0, 0, 0));
        vignette.setColorAt(0.75, QColor(0, 0, 0, 18));
        vignette.setColorAt(1.0, QColor(0, 0, 0, 78));
        p.fillRect(rect(), vignette);
    }
}

void AmbientCanvas::ensureFrameCache()
{
    const qreal w = width();
    const qreal h = height();
    if (w <= 0.0 || h <= 0.0) {
        m_frameCache = QPixmap();
        return;
    }
    const qreal dpr = std::max(1.0, devicePixelRatioF());
    const QSize targetPx(qMax(1, qRound(w * dpr)), qMax(1, qRound(h * dpr)));
    if (!m_frameDirty && !m_frameCache.isNull() && m_frameCache.size() == targetPx && qAbs(m_cacheDpr - dpr) < 0.01) {
        return;
    }
    ensureStaticLayers(targetPx, dpr);
    if (m_frameCache.isNull() || m_frameCache.size() != targetPx || qAbs(m_cacheDpr - dpr) >= 0.01) {
        m_frameCache = QPixmap(targetPx);
        m_frameCache.setDevicePixelRatio(dpr);
    }
    m_cacheDpr = dpr;
    m_frameDirty = false;
    QPainter p(&m_frameCache);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.drawPixmap(0, 0, m_baseLayer);
    if (!m_wallpaperLayer.isNull()) {
        p.drawPixmap(QPointF(-20.0 - m_currentParallax.x() * 14.0, -20.0 - m_currentParallax.y() * 10.0), m_wallpaperLayer);
    }
    const qreal maxDim = std::max(w, h);
    const qreal parX = m_currentParallax.x() * 28.0;
    const qreal parY = m_currentParallax.y() * 20.0;
    const QPointF centers[] = {
        QPointF(w * (0.24 + 0.07 * std::sin(m_time * 0.21)) + parX, h * (0.28 + 0.06 * std::cos(m_time * 0.17)) + parY),
        QPointF(w * (0.78 + 0.06 * std::cos(m_time * 0.19)) - parX * 0.8, h * (0.68 + 0.08 * std::sin(m_time * 0.15)) - parY * 0.8),
        QPointF(w * (0.52 + 0.09 * std::sin(m_time * 0.13 + 1.4)) + parX * 0.4, h * (0.90 + 0.04 * std::cos(m_time * 0.23)) + parY * 0.4)
    };
    const qreal radii[] = { maxDim * 0.48, maxDim * 0.52, maxDim * 0.40 };
    for (size_t i = 0; i < m_bloomSprites.size(); ++i) {
        p.drawPixmap(centers[i] - QPointF(radii[i], radii[i]), m_bloomSprites[i]);
    }
    const qreal intensity = static_cast<qreal>(std::clamp(m_intensity, 0, 100)) / 100.0;
    if (intensity > 0.01) {
        switch (m_effect) {
            case AmbientEffect::Aurora: paintAurora(p, w, h, intensity); break;
            case AmbientEffect::Voxels: paintVoxels(p, w, h, intensity); break;
            case AmbientEffect::Embers: paintEmbers(p, w, h, intensity); break;
            case AmbientEffect::Starfield: paintStarfield(p, w, h, intensity); break;
            case AmbientEffect::Frost: paintFrost(p, w, h, intensity); break;
            case AmbientEffect::CyberGrid: paintCyberGrid(p, w, h, intensity); break;
            case AmbientEffect::NewYear: paintNewYear(p, w, h, intensity); break;
            case AmbientEffect::None: break;
        }
    }
    if (!m_vignetteLayer.isNull()) {
        p.drawPixmap(0, 0, m_vignetteLayer);
    }
}


void AmbientCanvas::paintAurora(QPainter& p, qreal w, qreal h, qreal intensity)
{
    const QColor c1 = safeColor(m_tokens.bgGlow1, QColor(QStringLiteral("#2DD4BF")));
    const QColor c2 = safeColor(m_tokens.bgGlow2, QColor(QStringLiteral("#38BDF8")));
    const QColor c3 = safeColor(m_tokens.accent, c1);
    const QColor colors[4] = { c1, c2, c3, c2 };

    const qreal parX = m_currentParallax.x() * 18.0;
    const qreal parY = m_currentParallax.y() * 12.0;

    for (int band = 0; band < 4; ++band) {
        const qreal baseY = h * (0.20 + band * 0.14) + parY * (0.5 + band * 0.15);
        const qreal amp = h * (0.045 + band * 0.012);
        const qreal freq = 1.6 + band * 0.35;
        const qreal phase = m_time * (0.28 + band * 0.07) + band * 1.4;
        const qreal ribbonH = h * (0.14 + band * 0.025);

        QPainterPath path;
        const int steps = 28;
        for (int i = 0; i <= steps; ++i) {
            const qreal u = static_cast<qreal>(i) / static_cast<qreal>(steps);
            const qreal x = u * (w + 40.0) - 20.0 + parX * (band * 0.25);
            const qreal y = baseY + std::sin(u * kTwoPi * freq + phase) * amp + std::cos(u * kTwoPi * 0.9 - phase * 0.7) * (amp * 0.45);
            if (i == 0)
                path.moveTo(x, y);
            else
                path.lineTo(x, y);
        }

        // Crest highlight line
        const QColor col = colors[band];
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(withAlphaF(col, (m_tokens.isDark ? 0.22 : 0.18) * intensity), 2.2));
        p.drawPath(path);

        // Filled translucent ribbon fading downward
        QPainterPath fillPath = path;
        for (int i = steps; i >= 0; --i) {
            const qreal u = static_cast<qreal>(i) / static_cast<qreal>(steps);
            const qreal x = u * (w + 40.0) - 20.0 + parX * (band * 0.25);
            const qreal y = baseY + ribbonH + std::sin(u * kTwoPi * freq + phase + 0.5) * (amp * 0.75);
            fillPath.lineTo(x, y);
        }
        fillPath.closeSubpath();

        QLinearGradient grad(0.0, baseY - amp, 0.0, baseY + ribbonH + amp);
        const qreal aTop = (m_tokens.isDark ? 0.15 : 0.12) * intensity;
        grad.setColorAt(0.0, withAlphaF(col, 0.0));
        grad.setColorAt(0.22, withAlphaF(col, aTop));
        grad.setColorAt(0.75, withAlphaF(col, aTop * 0.35));
        grad.setColorAt(1.0, withAlphaF(col, 0.0));
        p.setPen(Qt::NoPen);
        p.setBrush(grad);
        p.drawPath(fillPath);
    }

    // Subtle floating shimmer dust
    for (const auto& pt : m_particles) {
        const qreal twinkle = 0.5 + 0.5 * std::sin(m_time * 2.2 + pt.phase);
        const QColor col = (pt.tintIdx == 0) ? c1 : (pt.tintIdx == 1 ? c2 : c3);
        const qreal alpha = (0.18 + 0.45 * twinkle) * pt.depth * intensity;
        const qreal px = pt.x * w + parX * pt.depth;
        const qreal py = pt.y * h + parY * pt.depth;
        p.setPen(Qt::NoPen);
        p.setBrush(withAlphaF(col, alpha));
        p.drawEllipse(QPointF(px, py), pt.size, pt.size);
    }
}

void AmbientCanvas::paintVoxels(QPainter& p, qreal w, qreal h, qreal intensity)
{
    const QColor c1 = safeColor(m_tokens.accent, QColor(QStringLiteral("#10B981")));
    const QColor c2 = safeColor(m_tokens.accent2, QColor(QStringLiteral("#06B6D4")));
    const QColor c3 = safeColor(m_tokens.bgGlow1, c1);
    const QColor rimBase = m_tokens.isDark ? QColor(255, 255, 255) : c1;

    const qreal parX = m_currentParallax.x() * 32.0;
    const qreal parY = m_currentParallax.y() * 24.0;

    for (const auto& pt : m_particles) {
        const QColor col = (pt.tintIdx == 0) ? c1 : (pt.tintIdx == 1 ? c2 : c3);
        const qreal alpha = (m_tokens.isDark ? 0.09 + pt.depth * 0.14 : 0.08 + pt.depth * 0.12) * intensity;
        const qreal cx = pt.x * w + parX * (0.25 + pt.depth * 0.75);
        const qreal cy = pt.y * h + parY * (0.25 + pt.depth * 0.75);
        const qreal s = pt.size * 0.5;

        p.save();
        p.translate(cx, cy);
        p.rotate(pt.rotation * 180.0 / kPi);

        // Isometric cube vertices
        const qreal dx = s * 0.866;
        const qreal dy = s * 0.5;
        const QPointF center(0.0, 0.0);
        const QPointF top(0.0, -s);
        const QPointF rightTop(dx, -dy);
        const QPointF rightBot(dx, dy);
        const QPointF bot(0.0, s);
        const QPointF leftBot(-dx, dy);
        const QPointF leftTop(-dx, -dy);

        // Soft outer glow halo on nearer cubes
        if (pt.depth > 0.55) {
            QRadialGradient halo(center, s * 1.9);
            halo.setColorAt(0.0, withAlphaF(col, alpha * 0.55));
            halo.setColorAt(1.0, withAlphaF(col, 0.0));
            p.setPen(Qt::NoPen);
            p.setBrush(halo);
            p.drawEllipse(center, s * 1.9, s * 1.9);
        }

        // Top face (brightest)
        QPolygonF fTop({ top, rightTop, center, leftTop });
        p.setBrush(withAlphaF(col.lighter(m_tokens.isDark ? 128 : 112), alpha * 1.25));
        p.setPen(Qt::NoPen);
        p.drawPolygon(fTop);

        // Left face (medium)
        QPolygonF fLeft({ leftTop, center, bot, leftBot });
        p.setBrush(withAlphaF(col, alpha * 0.90));
        p.drawPolygon(fLeft);

        // Right face (shadow)
        QPolygonF fRight({ center, rightTop, rightBot, bot });
        p.setBrush(withAlphaF(col.darker(m_tokens.isDark ? 145 : 118), alpha * 0.78));
        p.drawPolygon(fRight);

        // Crisp glowing wireframe rim
        const QPen rimPen(withAlphaF(rimBase, alpha * (m_tokens.isDark ? 1.55 : 0.9)), 1.0);
        p.setPen(rimPen);
        p.setBrush(Qt::NoBrush);
        QPolygonF outline({ top, rightTop, rightBot, bot, leftBot, leftTop });
        p.drawPolygon(outline);
        p.drawLine(leftTop, center);
        p.drawLine(rightTop, center);
        p.drawLine(center, bot);

        p.restore();
    }
}

void AmbientCanvas::paintEmbers(QPainter& p, qreal w, qreal h, qreal intensity)
{
    const QColor c1 = safeColor(m_tokens.accent, QColor(QStringLiteral("#FF6B2B")));
    const QColor c2 = safeColor(m_tokens.accent2, QColor(QStringLiteral("#E61E4D")));
    const QColor c3 = safeColor(m_tokens.warning, QColor(QStringLiteral("#FACC15")));

    const qreal parX = m_currentParallax.x() * 26.0;
    const qreal parY = m_currentParallax.y() * 18.0;

    // Warm lower hearth glow
    QLinearGradient hearth(0.0, h * 0.55, 0.0, h);
    hearth.setColorAt(0.0, withAlphaF(c1, 0.0));
    hearth.setColorAt(1.0, withAlphaF(c1, (m_tokens.isDark ? 0.14 : 0.08) * intensity));
    p.fillRect(QRectF(0.0, h * 0.55, w, h * 0.45), hearth);

    p.setPen(Qt::NoPen);
    for (const auto& pt : m_particles) {
        const QColor col = (pt.tintIdx == 0) ? c1 : (pt.tintIdx == 1 ? c2 : c3);
        const qreal pulse = 0.65 + 0.35 * std::sin(m_time * 3.4 + pt.phase);
        const qreal fadeEdge = std::clamp(std::min(pt.y * 3.5, (1.0 - pt.y) * 4.5 + 0.25), 0.0, 1.0);
        const qreal alpha = (0.35 + 0.55 * pt.depth) * pulse * fadeEdge * intensity;

        const qreal px = pt.x * w + parX * pt.depth;
        const qreal py = pt.y * h + parY * pt.depth;

        // Soft glowing halo
        const qreal haloR = pt.size * 4.2;
        QRadialGradient rg(QPointF(px, py), haloR);
        rg.setColorAt(0.0, withAlphaF(col, alpha * 0.65));
        rg.setColorAt(0.45, withAlphaF(col, alpha * 0.22));
        rg.setColorAt(1.0, withAlphaF(col, 0.0));
        p.setBrush(rg);
        p.drawEllipse(QPointF(px, py), haloR, haloR);

        // Bright core
        const QColor core = col.lighter(155);
        p.setBrush(withAlphaF(core, std::min(1.0, alpha * 1.35)));
        p.drawEllipse(QPointF(px, py), pt.size * 0.62, pt.size * 0.62);
    }
}

void AmbientCanvas::paintStarfield(QPainter& p, qreal w, qreal h, qreal intensity)
{
    const QColor c1 = safeColor(m_tokens.accent, QColor(QStringLiteral("#A855F7")));
    const QColor c2 = safeColor(m_tokens.accent2, QColor(QStringLiteral("#6366F1")));
    const QColor starWhite = m_tokens.isDark ? QColor(245, 248, 255) : c1;

    const qreal parX = m_currentParallax.x() * 34.0;
    const qreal parY = m_currentParallax.y() * 24.0;

    p.setPen(Qt::NoPen);
    for (const auto& pt : m_particles) {
        const qreal twinkle = 0.45 + 0.55 * std::sin(m_time * pt.speed + pt.phase);
        const QColor col = (pt.tintIdx == 0) ? starWhite : (pt.tintIdx == 1 ? c1.lighter(145) : c2.lighter(145));
        const qreal alpha = (0.28 + 0.68 * twinkle) * (0.4 + 0.6 * pt.depth) * intensity;

        const qreal px = pt.x * w + parX * (0.15 + pt.depth * 0.85);
        const qreal py = pt.y * h + parY * (0.15 + pt.depth * 0.85);

        if (pt.depth > 0.88) {
            // Hero star with subtle halo + crisp 4-point sparkle
            const qreal r = pt.size * 3.8;
            QRadialGradient halo(QPointF(px, py), r);
            halo.setColorAt(0.0, withAlphaF(col, alpha * 0.6));
            halo.setColorAt(1.0, withAlphaF(col, 0.0));
            p.setBrush(halo);
            p.drawEllipse(QPointF(px, py), r, r);

            p.setBrush(withAlphaF(col, std::min(1.0, alpha * 1.25)));
            const qreal spike = pt.size * 2.4;
            const qreal thin = pt.size * 0.34;
            QPainterPath star;
            star.moveTo(px, py - spike);
            star.lineTo(px + thin, py - thin);
            star.lineTo(px + spike, py);
            star.lineTo(px + thin, py + thin);
            star.lineTo(px, py + spike);
            star.lineTo(px - thin, py + thin);
            star.lineTo(px - spike, py);
            star.lineTo(px - thin, py - thin);
            star.closeSubpath();
            p.drawPath(star);
        } else {
            p.setBrush(withAlphaF(col, alpha));
            p.drawEllipse(QPointF(px, py), pt.size * 0.65, pt.size * 0.65);
        }
    }

    // Smooth shooting star streak
    if (m_shootingProgress >= 0.0 && m_shootingProgress <= 1.0) {
        const qreal t = m_shootingProgress;
        const QPointF head((m_shootingStart.x() + m_shootingDir.x() * t) * w, (m_shootingStart.y() + m_shootingDir.y() * t) * h);
        const qreal tailT = std::max(0.0, t - 0.28);
        const QPointF tail((m_shootingStart.x() + m_shootingDir.x() * tailT) * w, (m_shootingStart.y() + m_shootingDir.y() * tailT) * h);
        const qreal env = std::sin(t * kPi) * intensity;

        QLinearGradient streak(tail, head);
        streak.setColorAt(0.0, withAlphaF(c1, 0.0));
        streak.setColorAt(0.7, withAlphaF(c2.lighter(150), 0.55 * env));
        streak.setColorAt(1.0, withAlphaF(starWhite, 0.95 * env));

        p.setPen(QPen(streak, 2.2, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(tail, head);
        p.setPen(Qt::NoPen);
        p.setBrush(withAlphaF(starWhite, env));
        p.drawEllipse(head, 2.6, 2.6);
    }
}

void AmbientCanvas::paintFrost(QPainter& p, qreal w, qreal h, qreal intensity)
{
    const QColor c1 = safeColor(m_tokens.accent, QColor(QStringLiteral("#F472B6")));
    const QColor c2 = safeColor(m_tokens.accent2, QColor(QStringLiteral("#FB7185")));
    const QColor flakeBase = m_tokens.isDark ? QColor(255, 248, 255) : c1;

    const qreal parX = m_currentParallax.x() * 24.0;
    const qreal parY = m_currentParallax.y() * 18.0;

    for (const auto& pt : m_particles) {
        const qreal px = pt.x * w + parX * (0.2 + pt.depth * 0.8);
        const qreal py = pt.y * h + parY * (0.2 + pt.depth * 0.8);
        const QColor col = (pt.tintIdx == 0) ? flakeBase : (pt.tintIdx == 1 ? c1.lighter(135) : c2.lighter(135));
        const qreal alpha = (0.20 + pt.depth * 0.45) * intensity;

        if (pt.depth < 0.55) {
            p.setPen(Qt::NoPen);
            p.setBrush(withAlphaF(col, alpha * 0.75));
            p.drawEllipse(QPointF(px, py), pt.size * 0.45, pt.size * 0.45);
        } else {
            p.save();
            p.translate(px, py);
            p.rotate(pt.rotation * 180.0 / kPi);
            const qreal r = pt.size * 0.75;
            p.setPen(QPen(withAlphaF(col, alpha), 1.15, Qt::SolidLine, Qt::RoundCap));
            for (int arm = 0; arm < 3; ++arm) {
                const qreal ang = arm * (kPi / 3.0);
                const qreal ax = std::cos(ang) * r;
                const qreal ay = std::sin(ang) * r;
                p.drawLine(QPointF(-ax, -ay), QPointF(ax, ay));
            }
            p.setPen(Qt::NoPen);
            p.setBrush(withAlphaF(col, std::min(1.0, alpha * 1.2)));
            p.drawEllipse(QPointF(0.0, 0.0), 1.4, 1.4);
            p.restore();
        }
    }
}

void AmbientCanvas::paintCyberGrid(QPainter& p, qreal w, qreal h, qreal intensity)
{
    const QColor c1 = safeColor(m_tokens.accent, QColor(QStringLiteral("#00E5FF")));
    const QColor c2 = safeColor(m_tokens.accent2, QColor(QStringLiteral("#FF2EA6")));

    const qreal horizonY = h * 0.48 + m_currentParallax.y() * 14.0;
    const qreal vanishX = w * 0.5 + m_currentParallax.x() * 34.0;
    const qreal gridH = h - horizonY;

    // Horizon atmospheric glow band
    QLinearGradient haze(0.0, horizonY - 56.0, 0.0, horizonY + 56.0);
    haze.setColorAt(0.0, withAlphaF(c2, 0.0));
    haze.setColorAt(0.5, withAlphaF(c2, 0.22 * intensity));
    haze.setColorAt(1.0, withAlphaF(c1, 0.0));
    p.fillRect(QRectF(0.0, horizonY - 56.0, w, 112.0), haze);

    // Clip perspective lines to below horizon
    p.save();
    p.setClipRect(QRectF(0.0, horizonY, w, gridH));

    // Converging vertical perspective lines
    const int numCols = 14;
    for (int i = -numCols; i <= numCols; ++i) {
        const qreal bottomX = vanishX + static_cast<qreal>(i) * (w / 10.0);
        QLinearGradient lineGrad(QPointF(vanishX, horizonY), QPointF(bottomX, h));
        lineGrad.setColorAt(0.0, withAlphaF(c1, 0.04 * intensity));
        lineGrad.setColorAt(1.0, withAlphaF(c1, 0.30 * intensity));
        p.setPen(QPen(lineGrad, 1.0));
        p.drawLine(QPointF(vanishX, horizonY), QPointF(bottomX, h));
    }

    // Scrolling exponential horizontal lines
    const int numRows = 12;
    const qreal scroll = std::fmod(m_time * 0.42, 1.0);
    for (int r = 0; r < numRows; ++r) {
        const qreal t = (static_cast<qreal>(r) + scroll) / static_cast<qreal>(numRows);
        const qreal persp = t * t * t; // sharp perspective compression near horizon
        const qreal y = horizonY + persp * gridH;
        const qreal alpha = (0.08 + 0.32 * t) * intensity;
        const QColor rowCol = (r % 3 == 0) ? c2 : c1;
        p.setPen(QPen(withAlphaF(rowCol, alpha), 1.0 + t * 0.6));
        p.drawLine(QPointF(0.0, y), QPointF(w, y));
    }

    p.restore();

    // Crisp horizon line
    QLinearGradient hLine(0.0, horizonY, w, horizonY);
    hLine.setColorAt(0.0, withAlphaF(c1, 0.05 * intensity));
    hLine.setColorAt(0.5, withAlphaF(c2, 0.55 * intensity));
    hLine.setColorAt(1.0, withAlphaF(c1, 0.05 * intensity));
    p.setPen(QPen(hLine, 1.4));
    p.drawLine(QPointF(0.0, horizonY), QPointF(w, horizonY));

    // Floating glowing data motes
    p.setPen(Qt::NoPen);
    for (const auto& pt : m_particles) {
        const QColor col = (pt.tintIdx == 0) ? c1 : c2;
        const qreal pulse = 0.5 + 0.5 * std::sin(m_time * 3.0 + pt.phase);
        const qreal alpha = (0.20 + 0.55 * pulse) * pt.depth * intensity;
        const qreal px = pt.x * w + m_currentParallax.x() * 20.0 * pt.depth;
        const qreal py = pt.y * h;
        p.setBrush(withAlphaF(col, alpha * 0.35));
        p.drawRect(QRectF(px - pt.size * 1.4, py - pt.size * 1.4, pt.size * 2.8, pt.size * 2.8));
        p.setBrush(withAlphaF(col.lighter(145), alpha));
        p.drawRect(QRectF(px - pt.size * 0.55, py - pt.size * 0.55, pt.size * 1.1, pt.size * 1.1));
    }
}

void AmbientCanvas::paintNewYear(QPainter& p, qreal w, qreal h, qreal intensity)
{
    const QColor gold(QStringLiteral("#FBBF24"));
    const QColor champagne(QStringLiteral("#FEF3C7"));
    const QColor ruby(QStringLiteral("#FB7185"));
    const QColor emerald(QStringLiteral("#34D399"));
    const QColor icySky(QStringLiteral("#7DD3FC"));
    const QColor snowWhite = m_tokens.isDark ? QColor(255, 250, 240) : safeColor(m_tokens.accent, gold);
    const QColor bulbPalette[4] = { gold, ruby, emerald, icySky };

    const qreal parX = m_currentParallax.x() * 22.0;
    const qreal parY = m_currentParallax.y() * 14.0;

    // 1. Soft festive firework starburst in upper sky (drawn behind foreground snow)
    if (m_fireworkProgress >= 0.0 && m_fireworkProgress <= 1.0) {
        const qreal t = m_fireworkProgress;
        const qreal easeOut = 1.0 - std::pow(1.0 - t, 2.4);
        const qreal fadeEnv = std::sin(t * kPi) * (1.0 - t * 0.42) * intensity;
        const qreal maxR = std::min(w, h) * 0.145;
        const qreal cx = m_fireworkCenter.x() * w + parX * 0.35;
        const qreal cy = m_fireworkCenter.y() * h + parY * 0.35;

        const QColor primary = (m_fireworkColorIdx == 0) ? gold : ((m_fireworkColorIdx == 1) ? ruby : icySky);
        const QColor secondary = (m_fireworkColorIdx == 0) ? ruby : ((m_fireworkColorIdx == 1) ? gold : emerald);

        // Radial center glow
        const qreal glowR = maxR * (0.45 + easeOut * 0.85);
        QRadialGradient burstGlow(QPointF(cx, cy), glowR);
        burstGlow.setColorAt(0.0, withAlphaF(champagne, 0.24 * fadeEnv));
        burstGlow.setColorAt(0.35, withAlphaF(primary, 0.14 * fadeEnv));
        burstGlow.setColorAt(1.0, withAlphaF(primary, 0.0));
        p.setPen(Qt::NoPen);
        p.setBrush(burstGlow);
        p.drawEllipse(QPointF(cx, cy), glowR, glowR);

        // Primary radiating dotted spark trails
        const int primaryRays = 18;
        const qreal droop = t * t * maxR * 0.22;
        for (int r = 0; r < primaryRays; ++r) {
            const qreal ang = static_cast<qreal>(r) * (kTwoPi / static_cast<qreal>(primaryRays)) + (m_fireworkColorIdx * 0.17);
            const qreal rayScale = 0.88 + 0.18 * std::sin(static_cast<qreal>(r) * 2.7);
            const qreal cosA = std::cos(ang);
            const qreal sinA = std::sin(ang);
            const QColor sparkCol = (r % 3 == 0) ? secondary : primary;

            constexpr int kDots = 5;
            for (int d = 0; d < kDots; ++d) {
                const qreal frac = static_cast<qreal>(d + 1) / static_cast<qreal>(kDots);
                const qreal dist = maxR * easeOut * rayScale * (0.30 + frac * 0.70);
                const qreal sx = cx + cosA * dist;
                const qreal sy = cy + sinA * dist + droop * frac;
                const qreal dotR = (0.9 + frac * 1.45) * (1.0 - t * 0.35);
                const qreal dotAlpha = (0.28 + 0.72 * frac) * fadeEnv;
                p.setBrush(withAlphaF(d == kDots - 1 ? champagne : sparkCol, dotAlpha));
                p.drawEllipse(QPointF(sx, sy), dotR, dotR);
            }
        }

        // Inner offset delicate spark ring
        const int innerRays = 12;
        for (int r = 0; r < innerRays; ++r) {
            const qreal ang = (static_cast<qreal>(r) + 0.5) * (kTwoPi / static_cast<qreal>(innerRays));
            const qreal dist = maxR * easeOut * 0.56;
            const qreal sx = cx + std::cos(ang) * dist;
            const qreal sy = cy + std::sin(ang) * dist + droop * 0.45;
            const qreal dotR = 1.45 * (1.0 - t * 0.30);
            p.setBrush(withAlphaF(secondary.lighter(135), 0.78 * fadeEnv));
            p.drawEllipse(QPointF(sx, sy), dotR, dotR);
        }
    }

    // 2. Falling layered crystalline snowflakes & rising champagne sparkles
    for (const auto& pt : m_particles) {
        if (pt.tintIdx < 3) {
            // Snowflake
            const qreal px = pt.x * w + parX * (0.2 + pt.depth * 0.8);
            const qreal py = pt.y * h + parY * (0.2 + pt.depth * 0.8);
            const QColor col = (pt.tintIdx == 0) ? snowWhite : (pt.tintIdx == 1 ? champagne : icySky.lighter(145));
            const qreal alpha = (0.20 + pt.depth * 0.48) * intensity;

            if (pt.depth < 0.55) {
                p.setPen(Qt::NoPen);
                p.setBrush(withAlphaF(col, alpha * 0.78));
                p.drawEllipse(QPointF(px, py), pt.size * 0.44, pt.size * 0.44);
            } else {
                p.save();
                p.translate(px, py);
                p.rotate(pt.rotation * 180.0 / kPi);
                const qreal r = pt.size * 0.76;
                p.setPen(QPen(withAlphaF(col, alpha), 1.15, Qt::SolidLine, Qt::RoundCap));
                for (int arm = 0; arm < 3; ++arm) {
                    const qreal ang = arm * (kPi / 3.0);
                    const qreal ax = std::cos(ang) * r;
                    const qreal ay = std::sin(ang) * r;
                    p.drawLine(QPointF(-ax, -ay), QPointF(ax, ay));
                }
                if (pt.size > 7.4) {
                    // Subtle crystal side-barbs on hero foreground flakes
                    p.setPen(QPen(withAlphaF(col, alpha * 0.8), 0.9, Qt::SolidLine, Qt::RoundCap));
                    for (int arm = 0; arm < 6; ++arm) {
                        const qreal ang = arm * (kPi / 3.0);
                        const qreal bx = std::cos(ang) * (r * 0.62);
                        const qreal by = std::sin(ang) * (r * 0.62);
                        const qreal twig = r * 0.28;
                        p.drawLine(QPointF(bx, by), QPointF(bx + std::cos(ang + 0.75) * twig, by + std::sin(ang + 0.75) * twig));
                        p.drawLine(QPointF(bx, by), QPointF(bx + std::cos(ang - 0.75) * twig, by + std::sin(ang - 0.75) * twig));
                    }
                }
                p.setPen(Qt::NoPen);
                p.setBrush(withAlphaF(col, std::min(1.0, alpha * 1.25)));
                p.drawEllipse(QPointF(0.0, 0.0), 1.35, 1.35);
                p.restore();
            }
        } else {
            // Rising golden champagne sparkle (4-point twinkle star)
            const qreal twinkle = 0.42 + 0.58 * std::sin(m_time * 2.8 + pt.phase);
            const qreal fadeEdge = std::clamp(std::min(pt.y * 3.0, (1.0 - pt.y) * 4.0 + 0.25), 0.0, 1.0);
            const qreal alpha = (0.28 + 0.58 * pt.depth) * twinkle * fadeEdge * intensity;
            const QColor col = (pt.tintIdx == 3) ? gold : champagne;
            const qreal px = pt.x * w + parX * (0.25 + pt.depth * 0.75);
            const qreal py = pt.y * h + parY * (0.25 + pt.depth * 0.75);

            const qreal haloR = pt.size * 3.2;
            QRadialGradient halo(QPointF(px, py), haloR);
            halo.setColorAt(0.0, withAlphaF(col, alpha * 0.52));
            halo.setColorAt(0.5, withAlphaF(col, alpha * 0.16));
            halo.setColorAt(1.0, withAlphaF(col, 0.0));
            p.setPen(Qt::NoPen);
            p.setBrush(halo);
            p.drawEllipse(QPointF(px, py), haloR, haloR);

            p.setBrush(withAlphaF(champagne, std::min(1.0, alpha * 1.2)));
            const qreal spike = pt.size * (1.2 + 0.45 * twinkle);
            const qreal thin = pt.size * 0.26;
            QPainterPath star;
            star.moveTo(px, py - spike);
            star.lineTo(px + thin, py - thin);
            star.lineTo(px + spike, py);
            star.lineTo(px + thin, py + thin);
            star.lineTo(px, py + spike);
            star.lineTo(px - thin, py + thin);
            star.lineTo(px - spike, py);
            star.lineTo(px - thin, py - thin);
            star.closeSubpath();
            p.drawPath(star);
        }
    }

    // 3. Draped fairy-light garland across the top edge (two gentle catenary strands)
    const int numSwoops = (w >= 900.0) ? 3 : 2;
    const qreal strandMargin = 20.0;
    const qreal totalSpan = w + strandMargin * 2.0;

    auto paintGarlandStrand = [&](qreal anchorY, qreal sag, int bulbsPerSwoop, qreal wireAlpha, qreal glowScale, int phaseOffset) {
        const qreal spanW = totalSpan / static_cast<qreal>(numSwoops);
        const qreal sway = parX * 0.14;
        const QColor wireCol(176, 154, 106);

        // Wire path
        QPainterPath wire;
        for (int s = 0; s < numSwoops; ++s) {
            const qreal x0 = -strandMargin + static_cast<qreal>(s) * spanW + sway;
            const qreal x1 = x0 + spanW;
            const qreal ctrlX = (x0 + x1) * 0.5;
            const qreal ctrlY = anchorY + sag * 2.0;
            if (s == 0) {
                wire.moveTo(x0, anchorY);
            }
            wire.quadTo(ctrlX, ctrlY, x1, anchorY);
        }
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(withAlphaF(wireCol, wireAlpha * intensity), 1.15));
        p.drawPath(wire);

        // Bulbs evenly distributed along each quadratic Bezier swoop
        for (int s = 0; s < numSwoops; ++s) {
            const qreal x0 = -strandMargin + static_cast<qreal>(s) * spanW + sway;
            const qreal x1 = x0 + spanW;
            const qreal ctrlX = (x0 + x1) * 0.5;
            const qreal ctrlY = anchorY + sag * 2.0;

            for (int b = 0; b < bulbsPerSwoop; ++b) {
                const qreal u = static_cast<qreal>(b + 1) / static_cast<qreal>(bulbsPerSwoop + 1);
                const qreal inv = 1.0 - u;
                const qreal bx = inv * inv * x0 + 2.0 * inv * u * ctrlX + u * u * x1;
                const qreal by = inv * inv * anchorY + 2.0 * inv * u * ctrlY + u * u * anchorY;

                const int idx = s * bulbsPerSwoop + b + phaseOffset;
                const QColor bulbCol = bulbPalette[idx % 4];
                const qreal twinkle = 0.68 + 0.32 * std::sin(m_time * (1.8 + static_cast<qreal>(idx % 5) * 0.27) + static_cast<qreal>(idx) * 1.3);
                const qreal alpha = twinkle * intensity * glowScale;

                // Soft radial halo
                const qreal haloR = 13.5 * glowScale;
                QRadialGradient halo(QPointF(bx, by + 2.5), haloR);
                halo.setColorAt(0.0, withAlphaF(bulbCol, 0.42 * alpha));
                halo.setColorAt(0.42, withAlphaF(bulbCol, 0.14 * alpha));
                halo.setColorAt(1.0, withAlphaF(bulbCol, 0.0));
                p.setPen(Qt::NoPen);
                p.setBrush(halo);
                p.drawEllipse(QPointF(bx, by + 2.5), haloR, haloR);

                // Subtle socket cap
                p.setBrush(withAlphaF(QColor(34, 42, 38), 0.72 * intensity));
                p.drawRoundedRect(QRectF(bx - 1.4, by - 0.8, 2.8, 2.6), 0.8, 0.8);

                // Round bulb glass + pinprick highlight
                p.setBrush(withAlphaF(bulbCol, std::min(1.0, 0.88 * alpha)));
                p.drawEllipse(QPointF(bx, by + 3.0), 2.75 * glowScale, 2.75 * glowScale);
                p.setBrush(withAlphaF(QColor(255, 253, 245), std::min(1.0, 0.82 * alpha)));
                p.drawEllipse(QPointF(bx - 0.75, by + 2.1), 0.95 * glowScale, 0.95 * glowScale);
            }
        }
    };

    // Subtle secondary counter-draped strand behind main strand
    paintGarlandStrand(8.0 + parY * 0.08, 34.0, 6, 0.22, 0.78, 2);
    // Crisp foreground primary garland strand
    paintGarlandStrand(1.5 + parY * 0.12, 22.0, 7, 0.34, 1.0, 0);
}
