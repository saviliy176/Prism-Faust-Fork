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

#include <QList>
#include <QPixmap>
#include <QPointer>
#include <QWidget>

class QVariantAnimation;

/// Smooth directional slide + fade page stack for FaustShell top-level pages.
class SmoothPageHost : public QWidget {
    Q_OBJECT
   public:
    explicit SmoothPageHost(QWidget* parent = nullptr);

    int addPage(QWidget* page);
    void setCurrentIndex(int index, bool animate = true);
    int currentIndex() const { return m_currentIndex; }
    QWidget* currentPage() const;
    int count() const { return static_cast<int>(m_pages.size()); }

   signals:
    void currentChanged(int index);

   protected:
    void resizeEvent(QResizeEvent* event) override;
    void paintEvent(QPaintEvent* event) override;

   private:
    QPixmap captureTransparent(QWidget* page) const;
    void finishTransition();

    QList<QPointer<QWidget>> m_pages;
    int m_currentIndex = -1;
    int m_pendingIndex = -1;
    QPixmap m_oldSnap;
    QPixmap m_newSnap;
    qreal m_progress = 1.0;
    int m_direction = 1;  // +1 slide left, -1 slide right
    QPointer<QVariantAnimation> m_anim;
};
