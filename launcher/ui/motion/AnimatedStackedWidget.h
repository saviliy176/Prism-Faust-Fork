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

#include <QPointer>
#include <QWidget>

class QStackedLayout;
class QVariantAnimation;

class AnimatedStackedWidget : public QWidget {
    Q_OBJECT
   public:
    explicit AnimatedStackedWidget(QWidget* parent = nullptr);
    ~AnimatedStackedWidget() override = default;

    int addWidget(QWidget* widget);
    void removeWidget(QWidget* widget);
    int count() const;
    int currentIndex() const;
    QWidget* currentWidget() const;
    QWidget* widget(int index) const;
    void setStackingMode(int stackingMode);  // mirrors QStackedLayout::StackingMode
    void setTransitionEnabled(bool enabled);

   public slots:
    void setCurrentIndex(int index);
    void setCurrentIndexImmediate(int index);
    void setCurrentWidget(QWidget* widget);

   signals:
    void currentChanged(int index);

   protected:
    void resizeEvent(QResizeEvent* event) override;
    void hideEvent(QHideEvent* event) override;

   private:
    void cancelTransition();

    class TransitionOverlay;

    QStackedLayout* m_stackLayout = nullptr;
    QPointer<TransitionOverlay> m_overlay;
    QPointer<QVariantAnimation> m_animation;
    bool m_transitionEnabled = true;
};
