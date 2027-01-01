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
#include <QImage>
#include <QPointF>
#include <QString>
#include <QWidget>
#include <array>
#include <vector>

#include "ui/themes/DesignTokens.h"

class QTimer;

class Skin3DWidget : public QWidget {
    Q_OBJECT
   public:
    explicit Skin3DWidget(QWidget* parent = nullptr);
    ~Skin3DWidget() override;

    void setSkinData(const QByteArray& pngBytes, bool slimArms = false);
    void setPlayerName(const QString& name);
    void setAutoRotate(bool enabled);
    void applyDesignTokens(const DesignTokens& tokens);
    void resetView();

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

   protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;

   public:
    struct Vec3 {
        float x = 0.0f;
        float y = 0.0f;
        float z = 0.0f;
    };

   private:

    enum class FaceDir {
        Front = 0,
        Back = 1,
        Left = 2,   // Character's left (+X)
        Right = 3,  // Character's right (-X)
        Top = 4,
        Bottom = 5
    };

    struct FaceData {
        std::array<Vec3, 4> corners{};
        Vec3 normal{};
        QImage texture;
        bool visible = false;
        bool hasTransparency = false;
    };

    struct PartBox {
        Vec3 pivot{};       // Rotation pivot in character space
        Vec3 offset{};      // Box center relative to pivot
        std::array<FaceData, 6> faces{};
        bool isOverlay = false;
        int swingKind = 0;  // 0=none, 1=leftArm, 2=rightArm, 3=leftLeg, 4=rightLeg, 5=head
    };

    void rebuildGeometry();
    void generateFallbackSkin();
    void updateAnimationState();
    static bool imageHasAnyOpaque(const QImage& img);
    static bool imageHasAnyTransparent(const QImage& img);
    static bool isUniformOpaque(const QImage& img);
    static QImage shadeFace(const QImage& src, float factor);
    PartBox makeBox(const Vec3& pivot,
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
                    float inflate) const;

    DesignTokens m_tokens;
    QImage m_skinImage;
    QString m_playerName;
    bool m_slimArms = false;
    bool m_isLegacy64x32 = false;
    bool m_autoRotate = true;

    std::vector<PartBox> m_parts;

    float m_yaw = -0.46f;     // Slight 3/4 hero angle
    float m_pitch = 0.14f;    // Slight downward tilt
    float m_idlePhase = 0.0f;

    bool m_dragging = false;
    QPointF m_lastDragPos;
    float m_dragCooldown = 0.0f;

    QTimer* m_animTimer = nullptr;
    QElapsedTimer m_animClock;
};
