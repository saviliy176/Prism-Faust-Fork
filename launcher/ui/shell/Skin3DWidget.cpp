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

#include "Skin3DWidget.h"

#include <QFontMetrics>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPolygonF>
#include <QRadialGradient>
#include <QTimer>
#include <QTransform>
#include "ui/motion/MotionSystem.h"
#include <algorithm>
#include <cmath>

namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kMinPitch = -1.15f;
constexpr float kMaxPitch = 1.15f;
constexpr float kDefaultYaw = -0.46f;
constexpr float kDefaultPitch = 0.14f;

QColor withAlpha(const QColor& c, int alpha)
{
    QColor out = c;
    out.setAlpha(std::clamp(alpha, 0, 255));
    return out;
}

Skin3DWidget::Vec3 operator+(const Skin3DWidget::Vec3& a, const Skin3DWidget::Vec3& b)
{
    return { a.x + b.x, a.y + b.y, a.z + b.z };
}
Skin3DWidget::Vec3 operator-(const Skin3DWidget::Vec3& a, const Skin3DWidget::Vec3& b)
{
    return { a.x - b.x, a.y - b.y, a.z - b.z };
}

float dotVec(const Skin3DWidget::Vec3& a, const Skin3DWidget::Vec3& b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

Skin3DWidget::Vec3 normalizeVec(const Skin3DWidget::Vec3& v)
{
    const float len = std::sqrt(dotVec(v, v));
    if (len < 1e-6f) {
        return { 0.0f, 0.0f, 1.0f };
    }
    return { v.x / len, v.y / len, v.z / len };
}

Skin3DWidget::Vec3 rotX(const Skin3DWidget::Vec3& v, float angle)
{
    const float c = std::cos(angle);
    const float s = std::sin(angle);
    return { v.x, v.y * c - v.z * s, v.y * s + v.z * c };
}

Skin3DWidget::Vec3 rotY(const Skin3DWidget::Vec3& v, float angle)
{
    const float c = std::cos(angle);
    const float s = std::sin(angle);
    return { v.x * c + v.z * s, v.y, -v.x * s + v.z * c };
}

void fillRectColor(QImage& img, int x, int y, int w, int h, const QColor& c)
{
    for (int py = y; py < y + h; ++py) {
        for (int px = x; px < x + w; ++px) {
            if (px >= 0 && px < img.width() && py >= 0 && py < img.height()) {
                img.setPixelColor(px, py, c);
            }
        }
    }
}

void setPx(QImage& img, int x, int y, const QColor& c)
{
    if (x >= 0 && x < img.width() && y >= 0 && y < img.height()) {
        img.setPixelColor(x, y, c);
    }
}

// Slight deterministic shade jitter for crisp hand-crafted Minecraft pixel texture
void fillBoxNoise(QImage& img, int x, int y, int w, int h, const QColor& base, int variance)
{
    for (int py = 0; py < h; ++py) {
        for (int px = 0; px < w; ++px) {
            const int hash = ((x + px) * 73 + (y + py) * 151) & 15;
            const int delta = ((hash % (variance * 2 + 1)) - variance);
            QColor c(std::clamp(base.red() + delta, 0, 255),
                     std::clamp(base.green() + delta, 0, 255),
                     std::clamp(base.blue() + delta, 0, 255),
                     base.alpha());
            setPx(img, x + px, y + py, c);
        }
    }
}

}  // namespace

Skin3DWidget::Skin3DWidget(QWidget* parent) : QWidget(parent), m_tokens(DesignTokens::current())
{
    setAutoFillBackground(false);
    setMouseTracking(false);
    setCursor(Qt::OpenHandCursor);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

    m_animTimer = new QTimer(this);
    m_animTimer->setObjectName(QStringLiteral("FaustSkinFrameTimer"));
    m_animTimer->setTimerType(Qt::PreciseTimer);
    connect(m_animTimer, &QTimer::timeout, this, [this] {
        if (MotionSystem::frameIntervalMs(this) == 0 || m_tokens.reducedMotion || m_tokens.animationSpeed <= 0.0) {
            updateAnimationState();
            return;
        }
        const float dt = m_animClock.isValid() ? std::clamp(m_animClock.restart() * 0.001f, 0.0f, 0.25f) : 0.0f;
        const float speed = static_cast<float>(std::clamp(m_tokens.animationSpeed, 0.0, 2.0));

        if (!m_tokens.reducedMotion) {
            m_idlePhase += dt * 1.9f * speed;
            if (m_idlePhase > kPi * 200.0f) {
                m_idlePhase = std::fmod(m_idlePhase, kPi * 2.0f);
            }
        }

        if (m_dragCooldown > 0.0f) {
            m_dragCooldown = std::max(0.0f, m_dragCooldown - dt);
        }

        if (m_autoRotate && !m_dragging && m_dragCooldown <= 0.0f && !m_tokens.reducedMotion) {
            m_yaw += dt * 0.48f * speed;
            if (m_yaw > kPi) {
                m_yaw -= kPi * 2.0f;
            }
        }

        update();
    });

    generateFallbackSkin();
    rebuildGeometry();
    MotionSystem::watchWindowState(this, [this] { updateAnimationState(); });
    updateAnimationState();
}

Skin3DWidget::~Skin3DWidget()
{
    if (m_animTimer) {
        m_animTimer->stop();
    }
}

QSize Skin3DWidget::sizeHint() const
{
    return { 240, 320 };
}

QSize Skin3DWidget::minimumSizeHint() const
{
    return { 160, 220 };
}

void Skin3DWidget::setSkinData(const QByteArray& pngBytes, bool slimArms)
{
    m_slimArms = slimArms;
    QImage decoded;
    if (!pngBytes.isEmpty() && decoded.loadFromData(pngBytes, "PNG")) {
        decoded = decoded.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        const int w = decoded.width();
        const int h = decoded.height();
        if (w >= 64 && (h == w || h * 2 == w)) {
            m_isLegacy64x32 = (h * 2 == w);
            // Normalize to exact 64x or 128x grid so UV cell math is always exact
            if (w > 128 || (w % 64) != 0) {
                const int targetW = (w >= 128) ? 128 : 64;
                const int targetH = m_isLegacy64x32 ? (targetW / 2) : targetW;
                decoded = decoded.scaled(targetW, targetH, Qt::IgnoreAspectRatio, Qt::FastTransformation);
            }
            m_skinImage = decoded;
            rebuildGeometry();
            update();
            return;
        }
    }

    generateFallbackSkin();
    rebuildGeometry();
    update();
}

void Skin3DWidget::setPlayerName(const QString& name)
{
    m_playerName = name.trimmed();
    update();
}

void Skin3DWidget::setAutoRotate(bool enabled)
{
    m_autoRotate = enabled;
    updateAnimationState();
}

void Skin3DWidget::applyDesignTokens(const DesignTokens& tokens)
{
    m_tokens = tokens;
    updateAnimationState();
    update();
}

void Skin3DWidget::resetView()
{
    m_yaw = kDefaultYaw;
    m_pitch = kDefaultPitch;
    m_dragCooldown = 0.8f;
    update();
}

void Skin3DWidget::updateAnimationState()
{
    if (!m_animTimer) {
        return;
    }
    const int interval = MotionSystem::frameIntervalMs(this);
    const bool shouldTick = interval > 0 && !m_tokens.reducedMotion && m_tokens.animationSpeed > 0.0;
    if (shouldTick) {
        if (m_animTimer->interval() != interval) {
            m_animTimer->setInterval(interval);
        }
        if (!m_animTimer->isActive()) {
            m_animClock.start();
            m_animTimer->start();
        }
    } else {
        m_animTimer->stop();
        m_animClock.invalidate();
    }
}

void Skin3DWidget::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    updateAnimationState();
}

void Skin3DWidget::hideEvent(QHideEvent* event)
{
    if (m_animTimer) {
        m_animTimer->stop();
    }
    QWidget::hideEvent(event);
}

void Skin3DWidget::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton) {
        m_dragging = true;
        m_lastDragPos = event->position();
        setCursor(Qt::ClosedHandCursor);
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void Skin3DWidget::mouseMoveEvent(QMouseEvent* event)
{
    if (m_dragging) {
        const QPointF delta = event->position() - m_lastDragPos;
        m_lastDragPos = event->position();
        m_yaw += static_cast<float>(delta.x()) * 0.0115f;
        m_pitch = std::clamp(m_pitch + static_cast<float>(delta.y()) * 0.0095f, kMinPitch, kMaxPitch);
        m_dragCooldown = 2.0f;
        update();
        event->accept();
        return;
    }
    QWidget::mouseMoveEvent(event);
}

void Skin3DWidget::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && m_dragging) {
        m_dragging = false;
        setCursor(Qt::OpenHandCursor);
        event->accept();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}

void Skin3DWidget::mouseDoubleClickEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton) {
        resetView();
        event->accept();
        return;
    }
    QWidget::mouseDoubleClickEvent(event);
}

bool Skin3DWidget::imageHasAnyOpaque(const QImage& img)
{
    for (int y = 0; y < img.height(); ++y) {
        const QRgb* line = reinterpret_cast<const QRgb*>(img.constScanLine(y));
        for (int x = 0; x < img.width(); ++x) {
            if (qAlpha(line[x]) > 8) {
                return true;
            }
        }
    }
    return false;
}

bool Skin3DWidget::imageHasAnyTransparent(const QImage& img)
{
    for (int y = 0; y < img.height(); ++y) {
        const QRgb* line = reinterpret_cast<const QRgb*>(img.constScanLine(y));
        for (int x = 0; x < img.width(); ++x) {
            if (qAlpha(line[x]) < 248) {
                return true;
            }
        }
    }
    return false;
}

bool Skin3DWidget::isUniformOpaque(const QImage& img)
{
    if (img.isNull() || img.width() == 0 || img.height() == 0) {
        return false;
    }
    const QRgb first = img.pixel(0, 0);
    if (qAlpha(first) < 250) {
        return false;
    }
    for (int y = 0; y < img.height(); ++y) {
        const QRgb* line = reinterpret_cast<const QRgb*>(img.constScanLine(y));
        for (int x = 0; x < img.width(); ++x) {
            if (line[x] != first) {
                return false;
            }
        }
    }
    return true;
}

QImage Skin3DWidget::shadeFace(const QImage& src, float factor)
{
    const float clamped = std::clamp(factor, 0.55f, 1.0f);
    if (clamped >= 0.995f) {
        return src;
    }
    QImage out(src.size(), QImage::Format_ARGB32_Premultiplied);
    const int scale = static_cast<int>(clamped * 256.0f);
    for (int y = 0; y < src.height(); ++y) {
        const QRgb* inLine = reinterpret_cast<const QRgb*>(src.constScanLine(y));
        QRgb* outLine = reinterpret_cast<QRgb*>(out.scanLine(y));
        for (int x = 0; x < src.width(); ++x) {
            const QRgb p = inLine[x];
            const int a = qAlpha(p);
            if (a == 0) {
                outLine[x] = 0;
                continue;
            }
            const int r = (qRed(p) * scale) >> 8;
            const int g = (qGreen(p) * scale) >> 8;
            const int b = (qBlue(p) * scale) >> 8;
            outLine[x] = qRgba(r, g, b, a);
        }
    }
    return out;
}

void Skin3DWidget::generateFallbackSkin()
{
    m_isLegacy64x32 = false;
    m_skinImage = QImage(64, 64, QImage::Format_ARGB32_Premultiplied);
    m_skinImage.fill(Qt::transparent);

    const QColor skinBase(QStringLiteral("#C99672"));
    const QColor skinShade(QStringLiteral("#B07D5C"));
    const QColor skinNose(QStringLiteral("#A16A4C"));
    const QColor hairBase(QStringLiteral("#462E20"));
    const QColor hairDark(QStringLiteral("#362217"));
    const QColor eyeWhite(QStringLiteral("#F0F2F5"));
    const QColor eyeIris(QStringLiteral("#4848B8"));
    const QColor shirtBase(QStringLiteral("#1FA6A8"));
    const QColor shirtShade(QStringLiteral("#15858A"));
    const QColor jeansBase(QStringLiteral("#3F4E8F"));
    const QColor jeansShade(QStringLiteral("#313E75"));
    const QColor shoeBase(QStringLiteral("#5C5F66"));
    const QColor shoeSole(QStringLiteral("#3B3E44"));

    // Head base (0, 0, 8, 8, 8)
    fillBoxNoise(m_skinImage, 8, 0, 8, 8, hairBase, 8);       // Top
    fillBoxNoise(m_skinImage, 16, 0, 8, 8, skinShade, 5);     // Bottom
    fillBoxNoise(m_skinImage, 0, 8, 8, 8, skinBase, 5);       // Right
    fillBoxNoise(m_skinImage, 8, 8, 8, 8, skinBase, 5);       // Front
    fillBoxNoise(m_skinImage, 16, 8, 8, 8, skinBase, 5);      // Left
    fillBoxNoise(m_skinImage, 24, 8, 8, 8, hairBase, 8);      // Back

    // Hair sides & fringe
    fillBoxNoise(m_skinImage, 0, 8, 8, 3, hairBase, 7);
    fillBoxNoise(m_skinImage, 0, 11, 4, 1, hairDark, 4);
    fillBoxNoise(m_skinImage, 16, 8, 8, 3, hairBase, 7);
    fillBoxNoise(m_skinImage, 20, 11, 4, 1, hairDark, 4);
    fillBoxNoise(m_skinImage, 8, 8, 8, 2, hairBase, 7);
    setPx(m_skinImage, 8, 10, hairBase);
    setPx(m_skinImage, 15, 10, hairBase);
    fillBoxNoise(m_skinImage, 24, 14, 8, 2, hairDark, 5);

    // Eyes, nose, jawline
    setPx(m_skinImage, 9, 12, eyeWhite);
    setPx(m_skinImage, 10, 12, eyeIris);
    setPx(m_skinImage, 13, 12, eyeIris);
    setPx(m_skinImage, 14, 12, eyeWhite);
    fillRectColor(m_skinImage, 11, 13, 2, 1, skinNose);
    fillRectColor(m_skinImage, 10, 14, 4, 1, hairDark);
    setPx(m_skinImage, 10, 15, hairDark);
    setPx(m_skinImage, 13, 15, hairDark);
    fillRectColor(m_skinImage, 11, 15, 2, 1, skinShade);

    // Torso (16, 16, 8, 12, 4)
    fillBoxNoise(m_skinImage, 20, 16, 8, 4, shirtBase, 6);
    fillBoxNoise(m_skinImage, 28, 16, 8, 4, jeansBase, 6);
    fillBoxNoise(m_skinImage, 16, 20, 4, 12, shirtShade, 6);
    fillBoxNoise(m_skinImage, 20, 20, 8, 12, shirtBase, 8);
    fillBoxNoise(m_skinImage, 28, 20, 4, 12, shirtShade, 6);
    fillBoxNoise(m_skinImage, 32, 20, 8, 12, shirtBase, 7);
    // Collar notch & tucked waist
    fillRectColor(m_skinImage, 22, 20, 4, 1, skinBase);
    fillRectColor(m_skinImage, 23, 21, 2, 1, skinShade);
    fillRectColor(m_skinImage, 20, 31, 8, 1, jeansBase);
    fillRectColor(m_skinImage, 32, 31, 8, 1, jeansShade);

    // Helper for arms (sleeve + forearm/hand)
    auto paintArm = [&](int uvX, int uvY, int w) {
        fillBoxNoise(m_skinImage, uvX + 4, uvY, w, 4, shirtBase, 6);
        fillBoxNoise(m_skinImage, uvX + 4 + w, uvY, w, 4, skinShade, 4);
        fillBoxNoise(m_skinImage, uvX, uvY + 4, 4, 4, shirtShade, 6);
        fillBoxNoise(m_skinImage, uvX, uvY + 8, 4, 8, skinBase, 5);
        fillBoxNoise(m_skinImage, uvX + 4, uvY + 4, w, 4, shirtBase, 6);
        fillBoxNoise(m_skinImage, uvX + 4, uvY + 8, w, 8, skinBase, 5);
        fillBoxNoise(m_skinImage, uvX + 4 + w, uvY + 4, 4, 4, shirtShade, 6);
        fillBoxNoise(m_skinImage, uvX + 4 + w, uvY + 8, 4, 8, skinBase, 5);
        fillBoxNoise(m_skinImage, uvX + 8 + w, uvY + 4, w, 4, shirtBase, 6);
        fillBoxNoise(m_skinImage, uvX + 8 + w, uvY + 8, w, 8, skinBase, 5);
    };

    const int armW = m_slimArms ? 3 : 4;
    paintArm(40, 16, armW);
    paintArm(32, 48, armW);

    // Helper for legs (jeans + shoes)
    auto paintLeg = [&](int uvX, int uvY) {
        fillBoxNoise(m_skinImage, uvX + 4, uvY, 4, 4, jeansShade, 5);
        fillBoxNoise(m_skinImage, uvX + 8, uvY, 4, 4, shoeSole, 4);
        for (int face = 0; face < 4; ++face) {
            const int fx = uvX + face * 4;
            fillBoxNoise(m_skinImage, fx, uvY + 4, 4, 10, (face == 0 || face == 2) ? jeansShade : jeansBase, 6);
            fillBoxNoise(m_skinImage, fx, uvY + 14, 4, 1, shoeBase, 4);
            fillBoxNoise(m_skinImage, fx, uvY + 15, 4, 1, shoeSole, 4);
        }
    };

    paintLeg(0, 16);
    paintLeg(16, 48);
}

Skin3DWidget::PartBox Skin3DWidget::makeBox(const Vec3& pivot,
                                            const Vec3& centerRel,
                                            float w,
                                            float h,
                                            float d,
                                            int uvX,
                                            int uvY,
                                            int uvW,
                                            int uvH,
                                            int uvD,
                                            bool mirrorLegacy,
                                            bool isOverlay,
                                            int swingKind,
                                            float inflate) const
{
    PartBox box;
    box.pivot = pivot;
    box.offset = centerRel;
    box.isOverlay = isOverlay;
    box.swingKind = swingKind;

    const float hw = w * 0.5f + inflate;
    const float hh = h * 0.5f + inflate;
    const float hd = d * 0.5f + inflate;

    const int texScaleX = m_skinImage.width() / 64;
    const int texScaleY = m_isLegacy64x32 ? (m_skinImage.height() / 32) : (m_skinImage.height() / 64);

    auto cropUV = [&](int x, int y, int cw, int ch) -> QImage {
        const QRect rect(x * texScaleX, y * texScaleY, cw * texScaleX, ch * texScaleY);
        if (!QRect(0, 0, m_skinImage.width(), m_skinImage.height()).contains(rect)) {
            return {};
        }
        return m_skinImage.copy(rect);
    };

    QImage imgTop = cropUV(uvX + uvD, uvY, uvW, uvD);
    QImage imgBottom = cropUV(uvX + uvD + uvW, uvY, uvW, uvD);
    QImage imgRight = cropUV(uvX, uvY + uvD, uvD, uvH);
    QImage imgFront = cropUV(uvX + uvD, uvY + uvD, uvW, uvH);
    QImage imgLeft = cropUV(uvX + uvD + uvW, uvY + uvD, uvD, uvH);
    QImage imgBack = cropUV(uvX + uvD + uvW + uvD, uvY + uvD, uvW, uvH);

    if (mirrorLegacy) {
        imgTop = imgTop.flipped(Qt::Horizontal);
        imgBottom = imgBottom.flipped(Qt::Horizontal);
        imgFront = imgFront.flipped(Qt::Horizontal);
        imgBack = imgBack.flipped(Qt::Horizontal);
        QImage oldLeft = imgLeft.flipped(Qt::Horizontal);
        imgLeft = imgRight.flipped(Qt::Horizontal);
        imgRight = oldLeft;
    }

    // If this is the overlay Hat region of a legacy skin and it's entirely uniform opaque, skip it
    if (isOverlay && m_isLegacy64x32 && isUniformOpaque(imgFront) && isUniformOpaque(imgTop)) {
        return box;
    }

    auto assignFace = [&](FaceDir dir, const std::array<Vec3, 4>& corners, const Vec3& normal, const QImage& img) {
        auto& f = box.faces[static_cast<size_t>(dir)];
        f.corners = corners;
        f.normal = normal;
        f.texture = img;
        f.visible = !img.isNull() && (!isOverlay || imageHasAnyOpaque(img));
        f.hasTransparency = isOverlay && f.visible && imageHasAnyTransparent(img);
    };

    // Corners ordered [TL, TR, BR, BL] looking straight at each face from outside
    assignFace(FaceDir::Front,
               { Vec3{ -hw, +hh, +hd }, Vec3{ +hw, +hh, +hd }, Vec3{ +hw, -hh, +hd }, Vec3{ -hw, -hh, +hd } },
               { 0.0f, 0.0f, 1.0f },
               imgFront);
    assignFace(FaceDir::Back,
               { Vec3{ +hw, +hh, -hd }, Vec3{ -hw, +hh, -hd }, Vec3{ -hw, -hh, -hd }, Vec3{ +hw, -hh, -hd } },
               { 0.0f, 0.0f, -1.0f },
               imgBack);
    assignFace(FaceDir::Left,
               { Vec3{ +hw, +hh, +hd }, Vec3{ +hw, +hh, -hd }, Vec3{ +hw, -hh, -hd }, Vec3{ +hw, -hh, +hd } },
               { 1.0f, 0.0f, 0.0f },
               imgLeft);
    assignFace(FaceDir::Right,
               { Vec3{ -hw, +hh, -hd }, Vec3{ -hw, +hh, +hd }, Vec3{ -hw, -hh, +hd }, Vec3{ -hw, -hh, -hd } },
               { -1.0f, 0.0f, 0.0f },
               imgRight);
    assignFace(FaceDir::Top,
               { Vec3{ -hw, +hh, -hd }, Vec3{ +hw, +hh, -hd }, Vec3{ +hw, +hh, +hd }, Vec3{ -hw, +hh, +hd } },
               { 0.0f, 1.0f, 0.0f },
               imgTop);
    assignFace(FaceDir::Bottom,
               { Vec3{ -hw, -hh, +hd }, Vec3{ +hw, -hh, +hd }, Vec3{ +hw, -hh, -hd }, Vec3{ -hw, -hh, -hd } },
               { 0.0f, -1.0f, 0.0f },
               imgBottom);

    return box;
}

void Skin3DWidget::rebuildGeometry()
{
    m_parts.clear();
    if (m_skinImage.isNull()) {
        return;
    }

    const int armW = m_slimArms ? 3 : 4;
    const float armCenterOffsetX = 4.0f + static_cast<float>(armW) * 0.5f;

    // Legs (y: 0..12, hip pivot at y=12)
    m_parts.push_back(makeBox({ -2.0f, 12.0f, 0.0f }, { 0.0f, -6.0f, 0.0f }, 4.0f, 12.0f, 4.0f, 0, 16, 4, 12, 4, false, false, 4, 0.0f));
    m_parts.push_back(makeBox({ 2.0f, 12.0f, 0.0f },
                              { 0.0f, -6.0f, 0.0f },
                              4.0f,
                              12.0f,
                              4.0f,
                              m_isLegacy64x32 ? 0 : 16,
                              m_isLegacy64x32 ? 16 : 48,
                              4,
                              12,
                              4,
                              m_isLegacy64x32,
                              false,
                              3,
                              0.0f));

    // Torso (y: 12..24)
    m_parts.push_back(makeBox({ 0.0f, 18.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, 8.0f, 12.0f, 4.0f, 16, 16, 8, 12, 4, false, false, 0, 0.0f));

    // Arms (y: 12..24, shoulder pivot at y=22)
    m_parts.push_back(makeBox({ -armCenterOffsetX, 22.0f, 0.0f }, { 0.0f, -4.0f, 0.0f }, static_cast<float>(armW), 12.0f, 4.0f, 40, 16, armW, 12, 4, false, false, 2, 0.0f));
    m_parts.push_back(makeBox({ armCenterOffsetX, 22.0f, 0.0f },
                              { 0.0f, -4.0f, 0.0f },
                              static_cast<float>(armW),
                              12.0f,
                              4.0f,
                              m_isLegacy64x32 ? 40 : 32,
                              m_isLegacy64x32 ? 16 : 48,
                              armW,
                              12,
                              4,
                              m_isLegacy64x32,
                              false,
                              1,
                              0.0f));

    // Head (y: 24..32, neck pivot at y=24)
    m_parts.push_back(makeBox({ 0.0f, 24.0f, 0.0f }, { 0.0f, 4.0f, 0.0f }, 8.0f, 8.0f, 8.0f, 0, 0, 8, 8, 8, false, false, 5, 0.0f));

    // Outer layers (Hat always supported; Jacket/Sleeves/Pants on modern 64x64 skins)
    m_parts.push_back(makeBox({ 0.0f, 24.0f, 0.0f }, { 0.0f, 4.0f, 0.0f }, 8.0f, 8.0f, 8.0f, 32, 0, 8, 8, 8, false, true, 5, 0.5f));
    if (!m_isLegacy64x32) {
        m_parts.push_back(makeBox({ -2.0f, 12.0f, 0.0f }, { 0.0f, -6.0f, 0.0f }, 4.0f, 12.0f, 4.0f, 0, 32, 4, 12, 4, false, true, 4, 0.25f));
        m_parts.push_back(makeBox({ 2.0f, 12.0f, 0.0f }, { 0.0f, -6.0f, 0.0f }, 4.0f, 12.0f, 4.0f, 0, 48, 4, 12, 4, false, true, 3, 0.25f));
        m_parts.push_back(makeBox({ 0.0f, 18.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, 8.0f, 12.0f, 4.0f, 16, 32, 8, 12, 4, false, true, 0, 0.25f));
        m_parts.push_back(makeBox({ -armCenterOffsetX, 22.0f, 0.0f }, { 0.0f, -4.0f, 0.0f }, static_cast<float>(armW), 12.0f, 4.0f, 40, 32, armW, 12, 4, false, true, 2, 0.25f));
        m_parts.push_back(makeBox({ armCenterOffsetX, 22.0f, 0.0f }, { 0.0f, -4.0f, 0.0f }, static_cast<float>(armW), 12.0f, 4.0f, 48, 48, armW, 12, 4, false, true, 1, 0.25f));
    }
}

void Skin3DWidget::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const float w = static_cast<float>(width());
    const float h = static_cast<float>(height());
    if (w < 16.0f || h < 16.0f) {
        return;
    }

    const bool hasCaption = !m_playerName.isEmpty();
    const float bottomReserve = hasCaption ? 46.0f : 28.0f;
    const float stageH = std::max(60.0f, h - bottomReserve);
    const float cx = w * 0.5f;
    const float cy = stageH * 0.49f;

    // Fit full 32-unit tall character comfortably with generous halo headroom
    const float unitScale = std::min(w / 24.0f, stageH / 41.0f);
    const float cameraDist = 72.0f;
    const float focal = unitScale * (cameraDist - 4.0f);

    const float breathY = m_tokens.reducedMotion ? 0.0f : std::sin(m_idlePhase) * 0.24f;
    const float armSwing = m_tokens.reducedMotion ? 0.0f : std::sin(m_idlePhase * 0.85f) * 0.08f;
    const float legSwing = m_tokens.reducedMotion ? 0.0f : std::sin(m_idlePhase * 0.85f) * 0.045f;
    const float headBob = m_tokens.reducedMotion ? 0.0f : std::sin(m_idlePhase * 0.5f) * 0.035f;

    // Draw theme pedestal / spotlight halo beneath feet
    const QColor accent1 = m_tokens.accent.isValid() ? m_tokens.accent : QColor(QStringLiteral("#4F8CFF"));
    const QColor accent2 = m_tokens.accent2.isValid() ? m_tokens.accent2 : accent1;

    // Soft ambient backdrop aura behind the character
    QRadialGradient aura(cx, cy - unitScale * 2.0f, std::min(w, stageH) * 0.54f);
    aura.setColorAt(0.0, withAlpha(accent1, m_tokens.isDark ? 36 : 26));
    aura.setColorAt(0.55, withAlpha(accent2, m_tokens.isDark ? 14 : 10));
    aura.setColorAt(1.0, Qt::transparent);
    p.fillRect(rect(), aura);

    // Project pedestal origin (0, 0, 0) onto screen
    const Vec3 pedestalCenterWorld = { 0.0f, -16.0f, 0.0f };
    const Vec3 pedRot = rotX(pedestalCenterWorld, m_pitch);
    const float pedDepth = cameraDist - pedRot.z;
    const float pedY = cy - pedRot.y * (focal / std::max(8.0f, pedDepth));
    const float pedRx = std::clamp(unitScale * 10.6f, 28.0f, w * 0.44f);
    const float pedRy = pedRx * (0.20f + 0.16f * std::clamp(std::abs(std::sin(m_pitch)), 0.0f, 1.0f));

    QRadialGradient halo(cx, pedY, pedRx * 1.15f);
    halo.setColorAt(0.0, withAlpha(accent1, m_tokens.isDark ? 92 : 64));
    halo.setColorAt(0.45, withAlpha(accent2, m_tokens.isDark ? 38 : 26));
    halo.setColorAt(1.0, Qt::transparent);
    p.save();
    p.translate(cx, pedY);
    p.scale(1.0, pedRy / pedRx);
    p.setPen(Qt::NoPen);
    p.setBrush(halo);
    p.drawEllipse(QPointF(0.0, 0.0), pedRx * 1.15, pedRx * 1.15);
    p.restore();

    // Subtle crisp concentric pedestal rings
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(withAlpha(accent1, m_tokens.isDark ? 95 : 80), 1.2));
    p.drawEllipse(QPointF(cx, pedY), pedRx * 0.72, pedRy * 0.72);
    p.setPen(QPen(withAlpha(accent2, m_tokens.isDark ? 48 : 40), 1.0));
    p.drawEllipse(QPointF(cx, pedY), pedRx * 0.96, pedRy * 0.96);

    // Contact shadow right below feet
    QRadialGradient shadow(cx, pedY, pedRx * 0.46f);
    shadow.setColorAt(0.0, QColor(0, 0, 0, m_tokens.isDark ? 120 : 68));
    shadow.setColorAt(1.0, Qt::transparent);
    p.save();
    p.translate(cx, pedY);
    p.scale(1.0, (pedRy * 0.46) / (pedRx * 0.46));
    p.setPen(Qt::NoPen);
    p.setBrush(shadow);
    p.drawEllipse(QPointF(0.0, 0.0), pedRx * 0.46, pedRx * 0.46);
    p.restore();

    // Transform & gather visible faces
    struct RenderFace {
        QPolygonF quad;
        QImage tex;
        float depth = 0.0f;
        float shade = 1.0f;
        bool isOverlay = false;
        bool hasTransparency = false;
    };

    std::vector<RenderFace> drawList;
    drawList.reserve(m_parts.size() * 4);

    const Vec3 lightDir = normalizeVec({ 0.36f, 0.68f, 0.72f });
    const Vec3 camPos = { 0.0f, 0.0f, cameraDist };

    for (const auto& part : m_parts) {
        float swingAngle = 0.0f;
        float headYaw = 0.0f;
        float yShift = 0.0f;

        switch (part.swingKind) {
            case 1:
                swingAngle = armSwing;
                yShift = breathY;
                break;
            case 2:
                swingAngle = -armSwing;
                yShift = breathY;
                break;
            case 3:
                swingAngle = -legSwing;
                break;
            case 4:
                swingAngle = legSwing;
                break;
            case 5:
                headYaw = headBob;
                yShift = breathY;
                break;
            default:
                yShift = breathY;
                break;
        }

        for (const auto& face : part.faces) {
            if (!face.visible) {
                continue;
            }

            std::array<Vec3, 4> worldCorners{};
            Vec3 center{ 0.0f, 0.0f, 0.0f };

            for (size_t i = 0; i < 4; ++i) {
                Vec3 local = face.corners[i] + part.offset;
                if (part.swingKind >= 1 && part.swingKind <= 4) {
                    local = rotX(local, swingAngle);
                } else if (part.swingKind == 5) {
                    local = rotY(local, headYaw);
                }
                Vec3 model = local + part.pivot;
                model.y += (yShift - 16.0f);  // Center vertically around waist/chest
                Vec3 world = rotX(rotY(model, m_yaw), m_pitch);
                worldCorners[i] = world;
                center = center + world;
            }
            center = { center.x * 0.25f, center.y * 0.25f, center.z * 0.25f };

            Vec3 n = face.normal;
            if (part.swingKind >= 1 && part.swingKind <= 4) {
                n = rotX(n, swingAngle);
            } else if (part.swingKind == 5) {
                n = rotY(n, headYaw);
            }
            n = normalizeVec(rotX(rotY(n, m_yaw), m_pitch));

            const Vec3 toCam = camPos - center;
            const float facing = dotVec(n, toCam);

            // Back-face cull solid parts; keep transparent overlay faces so hat rims show depth
            if (!face.hasTransparency && facing <= 0.0f) {
                continue;
            }

            // Flip normal lighting for interior back-side of transparent overlays
            const Vec3 litNormal = (facing < 0.0f) ? Vec3{ -n.x, -n.y, -n.z } : n;
            const float lambert = std::max(0.0f, dotVec(litNormal, lightDir));
            const float shade = std::clamp(0.68f + 0.32f * lambert, 0.68f, 1.0f);

            QPolygonF poly;
            poly.reserve(4);
            float avgZ = 0.0f;
            bool behindCam = false;
            for (const auto& wc : worldCorners) {
                const float zDist = cameraDist - wc.z;
                if (zDist < 4.0f) {
                    behindCam = true;
                    break;
                }
                const float proj = focal / zDist;
                poly << QPointF(cx + wc.x * proj, cy - wc.y * proj);
                avgZ += wc.z;
            }
            if (behindCam) {
                continue;
            }

            avgZ *= 0.25f;
            // Subtle bias ensures overlay faces always sort cleanly above their base face
            if (part.isOverlay) {
                avgZ += 0.14f;
            }

            RenderFace rf;
            rf.quad = std::move(poly);
            rf.tex = face.texture;
            rf.depth = avgZ;
            rf.shade = shade;
            rf.isOverlay = part.isOverlay;
            rf.hasTransparency = face.hasTransparency;
            drawList.push_back(std::move(rf));
        }
    }

    // Painter's algorithm: farthest first (lowest Z first since camera is at +Z)
    std::sort(drawList.begin(), drawList.end(), [](const RenderFace& a, const RenderFace& b) {
        return a.depth < b.depth;
    });

    // Crisp Minecraft pixel art: disable SmoothPixmapTransform!
    p.setRenderHint(QPainter::SmoothPixmapTransform, false);
    p.setRenderHint(QPainter::Antialiasing, true);

    for (const auto& rf : drawList) {
        const QImage shaded = shadeFace(rf.tex, rf.shade);
        const QRectF srcRect(0.0, 0.0, static_cast<qreal>(shaded.width()), static_cast<qreal>(shaded.height()));
        const QPolygonF srcQuad({
            QPointF(srcRect.left(), srcRect.top()),
            QPointF(srcRect.right(), srcRect.top()),
            QPointF(srcRect.right(), srcRect.bottom()),
            QPointF(srcRect.left(), srcRect.bottom()),
        });

        QPolygonF dstQuad = rf.quad;
        // Tiny outward seam expansion for opaque inner faces eliminates subpixel gaps between box faces
        if (!rf.isOverlay && !rf.hasTransparency && dstQuad.size() == 4) {
            QPointF c(0.0, 0.0);
            for (const auto& pt : dstQuad) {
                c += pt;
            }
            c /= 4.0;
            for (auto& pt : dstQuad) {
                const QPointF dir = pt - c;
                const qreal len = std::hypot(dir.x(), dir.y());
                if (len > 1e-3) {
                    pt += dir * (0.35 / len);
                }
            }
        }

        QTransform xform;
        if (!QTransform::quadToQuad(srcQuad, dstQuad, xform)) {
            continue;
        }

        p.save();
        p.setTransform(xform, true);
        p.drawImage(QPointF(0.0, 0.0), shaded);
        p.restore();
    }

    // Bottom caption: player name + calm muted drag hint
    p.setRenderHint(QPainter::TextAntialiasing, true);
    const QColor titleColor = m_tokens.textPrimary.isValid() ? m_tokens.textPrimary : QColor(QStringLiteral("#F5F6F8"));
    const QColor mutedColor = m_tokens.textMuted.isValid() ? m_tokens.textMuted : QColor(QStringLiteral("#9CA3AF"));

    if (hasCaption) {
        QFont nameFont = font();
        nameFont.setWeight(QFont::DemiBold);
        nameFont.setPointSizeF(std::max(10.0, nameFont.pointSizeF()));
        p.setFont(nameFont);
        p.setPen(titleColor);
        const QRectF nameRect(8.0, h - 42.0, w - 16.0, 20.0);
        const QFontMetrics fm(nameFont);
        p.drawText(nameRect, Qt::AlignCenter, fm.elidedText(m_playerName, Qt::ElideRight, static_cast<int>(nameRect.width())));
    }

    QFont hintFont = font();
    hintFont.setPointSizeF(std::max(8.5, hintFont.pointSizeF() - 1.0));
    p.setFont(hintFont);
    p.setPen(withAlpha(mutedColor, 200));
    const QRectF hintRect(8.0, h - 22.0, w - 16.0, 16.0);
    p.drawText(hintRect, Qt::AlignCenter, tr("Drag to rotate"));
}
