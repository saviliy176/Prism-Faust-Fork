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

#include <QEvent>
#include <QPainter>
#include <QPointer>
#include <QScrollArea>
#include <QScrollBar>
#include <QShowEvent>

#include "ui/motion/AmbientCanvas.h"
#include "ui/themes/DesignTokens.h"

/**
 * Opaque live-backdrop QScrollArea for FaustShell pages.
 *
 * Uses a strictly opaque viewport (WA_OpaquePaintEvent) that blits the exact
 * window-aligned sub-rect of AmbientCanvas's cached frame on every paintEvent
 * before any child cards/widgets render on top.
 *
 * IMPORTANT: QScrollArea::setWidget() forces inner->setAutoFillBackground(true)
 * inside Qt itself (qscrollarea.cpp). We explicitly clear that flag on show
 * and scroll so the inner container never paints an opaque rectangle over our
 * live backdrop and never triggers QBackingStore ghost trails.
 */
class TransparentScrollArea : public QScrollArea {
   public:
    explicit TransparentScrollArea(QWidget* parent = nullptr) : QScrollArea(parent)
    {
        setFrameShape(QFrame::NoFrame);
        setAutoFillBackground(false);
        setStyleSheet(QStringLiteral("QScrollArea { background: transparent; border: none; }"));

        viewport()->setAutoFillBackground(false);
        viewport()->setAttribute(Qt::WA_OpaquePaintEvent, true);
        viewport()->installEventFilter(this);
    }

    void setAmbientCanvas(AmbientCanvas* canvas)
    {
        if (m_canvas == canvas) {
            return;
        }
        m_canvas = canvas;
        if (m_canvas) {
            connect(m_canvas.data(), &AmbientCanvas::frameAdvanced, this, [this] {
                if (isVisible() && viewport()) {
                    viewport()->update();
                }
            });
            if (viewport()) {
                viewport()->update();
            }
        }
    }

   protected:
    void showEvent(QShowEvent* event) override
    {
        QScrollArea::showEvent(event);
        clearInnerAutoFill();
        attachCanvas();
        if (viewport()) {
            viewport()->update();
        }
    }

    void scrollContentsBy(int dx, int dy) override
    {
        Q_UNUSED(dx);
        Q_UNUSED(dy);

        clearInnerAutoFill();
        if (QWidget* inner = widget()) {
            const int x = horizontalScrollBar() ? -horizontalScrollBar()->value() : 0;
            const int y = verticalScrollBar() ? -verticalScrollBar()->value() : 0;
            inner->move(x, y);
        }
        if (viewport()) {
            viewport()->update();
        }
    }

    bool eventFilter(QObject* watched, QEvent* event) override
    {
        if (watched == viewport() && event->type() == QEvent::Paint) {
            clearInnerAutoFill();
            attachCanvas();
            QPainter p(viewport());
            if (m_canvas && m_canvas->width() > 0 && m_canvas->height() > 0) {
                const QPoint origin = m_canvas->mapFromGlobal(viewport()->mapToGlobal(QPoint(0, 0)));
                m_canvas->paintSubRect(&p, origin, viewport()->size());
            } else {
                const DesignTokens& tokens = DesignTokens::current();
                p.fillRect(viewport()->rect(), tokens.bgDeep.isValid() ? tokens.bgDeep : QColor(QStringLiteral("#071110")));
            }
            return true;
        }
        return QScrollArea::eventFilter(watched, event);
    }

   private:
    void clearInnerAutoFill()
    {
        if (QWidget* inner = widget()) {
            if (inner->autoFillBackground()) {
                inner->setAutoFillBackground(false);
            }
        }
    }

    void attachCanvas()
    {
        if (m_canvas) {
            return;
        }
        if (QWidget* topWin = window()) {
            if (auto* found = topWin->findChild<AmbientCanvas*>()) {
                setAmbientCanvas(found);
            }
        }
    }

    QPointer<AmbientCanvas> m_canvas;
};
