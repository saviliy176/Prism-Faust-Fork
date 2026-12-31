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
#include <QWidget>

#include "ui/themes/DesignTokens.h"

class QVariantAnimation;

/// Translucent glass card surface with smooth hover elevation, animated rim glow,
/// optional selected state highlight, and child layout container support.
class HoverGlowCard : public QWidget {
    Q_OBJECT
   public:
    explicit HoverGlowCard(QWidget* parent = nullptr);

    void setSelected(bool selected);
    bool isSelected() const { return m_selected; }

    void setAccentOverride(const QColor& accent, const QColor& accent2 = QColor());
    void clearAccentOverride();

    void setClickable(bool clickable);
    void setCornerRadiusOverride(int radius);     // -1 = use tokens.cardRadius()
    void setGlassOpacity(qreal opacityMultiplier); // default 1.0
    void applyDesignTokens(const DesignTokens& tokens);

    qreal hoverProgress() const { return m_hoverProgress; }

   signals:
    void clicked();
    void doubleClicked();
    void contextMenuRequested(const QPoint& globalPos);

   protected:
    void paintEvent(QPaintEvent* event) override;
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;

   private:
    void animateHoverTo(qreal target);

    bool m_selected = false;
    bool m_clickable = true;
    bool m_pressed = false;
    qreal m_hoverProgress = 0.0;
    qreal m_glassMultiplier = 1.0;
    int m_radiusOverride = -1;
    QColor m_accentOverride;
    QColor m_accent2Override;
    DesignTokens m_tokens;
    QVariantAnimation* m_anim = nullptr;
};
