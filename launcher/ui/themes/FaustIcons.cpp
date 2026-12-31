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
#include "FaustIcons.h"

#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPixmap>
#include <QPolygonF>
#include <algorithm>
#include <cmath>

namespace {

constexpr qreal kViewBox = 24.0;

QPen makePen(const QColor& color, qreal strokeWidth)
{
    QPen pen(color, strokeWidth, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    return pen;
}

void drawIcon24(QPainter& p, FaustIcons::Icon icon, const QColor& color, qreal strokeWidth)
{
    p.setRenderHint(QPainter::Antialiasing, true);
    const QPen pen = makePen(color, strokeWidth);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);

    using I = FaustIcons::Icon;
    switch (icon) {
        case I::BrandMark: {
            const QColor secondary = color.lighter(135);
            FaustIcons::renderBrandMark(&p, QRectF(0.0, 0.0, kViewBox, kViewBox), color, secondary);
            break;
        }
        case I::Play: {
            QPainterPath path;
            path.moveTo(7.8, 5.1);
            path.quadTo(6.6, 4.4, 6.6, 5.8);
            path.lineTo(6.6, 18.2);
            path.quadTo(6.6, 19.6, 7.8, 18.9);
            path.lineTo(18.5, 12.7);
            path.quadTo(19.7, 12.0, 18.5, 11.3);
            path.closeSubpath();
            p.setPen(Qt::NoPen);
            p.setBrush(color);
            p.drawPath(path);
            break;
        }
        case I::Stop: {
            p.setPen(Qt::NoPen);
            p.setBrush(color);
            p.drawRoundedRect(QRectF(5.5, 5.5, 13.0, 13.0), 2.8, 2.8);
            break;
        }
        case I::Home: {
            QPainterPath roof;
            roof.moveTo(3.2, 10.6);
            roof.lineTo(12.0, 3.3);
            roof.lineTo(20.8, 10.6);
            p.drawPath(roof);
            QPainterPath base;
            base.moveTo(5.4, 9.6);
            base.lineTo(5.4, 19.2);
            base.quadTo(5.4, 20.4, 6.6, 20.4);
            base.lineTo(17.4, 20.4);
            base.quadTo(18.6, 20.4, 18.6, 19.2);
            base.lineTo(18.6, 9.6);
            p.drawPath(base);
            QPainterPath door;
            door.moveTo(9.8, 20.4);
            door.lineTo(9.8, 14.8);
            door.quadTo(9.8, 13.8, 10.8, 13.8);
            door.lineTo(13.2, 13.8);
            door.quadTo(14.2, 13.8, 14.2, 14.8);
            door.lineTo(14.2, 20.4);
            p.drawPath(door);
            break;
        }
        case I::Library: {
            p.drawRoundedRect(QRectF(4.0, 4.0, 3.6, 16.0), 1.0, 1.0);
            p.drawRoundedRect(QRectF(9.6, 4.0, 3.6, 16.0), 1.0, 1.0);
            QPainterPath slant;
            slant.moveTo(15.2, 5.2);
            slant.lineTo(18.6, 4.2);
            slant.lineTo(20.8, 19.2);
            slant.lineTo(17.4, 20.2);
            slant.closeSubpath();
            p.drawPath(slant);
            break;
        }
        case I::Themes:
        case I::Palette: {
            QPainterPath pal;
            pal.moveTo(12.0, 3.0);
            pal.cubicTo(17.2, 3.0, 21.0, 6.8, 21.0, 11.4);
            pal.cubicTo(21.0, 13.8, 19.3, 15.2, 17.2, 15.2);
            pal.lineTo(15.2, 15.2);
            pal.cubicTo(14.2, 15.2, 13.5, 16.0, 13.7, 17.1);
            pal.cubicTo(13.9, 18.2, 14.4, 19.1, 13.9, 20.0);
            pal.cubicTo(13.4, 20.8, 12.6, 21.0, 11.7, 21.0);
            pal.cubicTo(6.8, 21.0, 3.0, 17.1, 3.0, 12.1);
            pal.cubicTo(3.0, 7.0, 7.0, 3.0, 12.0, 3.0);
            p.drawPath(pal);
            p.setPen(Qt::NoPen);
            p.setBrush(color);
            p.drawEllipse(QPointF(7.6, 11.0), 1.25, 1.25);
            p.drawEllipse(QPointF(9.9, 7.5), 1.25, 1.25);
            p.drawEllipse(QPointF(14.2, 7.3), 1.25, 1.25);
            p.drawEllipse(QPointF(16.8, 10.6), 1.25, 1.25);
            break;
        }
        case I::Accounts:
        case I::User: {
            p.drawEllipse(QPointF(12.0, 8.2), 3.7, 3.7);
            QPainterPath body;
            body.moveTo(4.6, 20.0);
            body.cubicTo(4.6, 15.9, 7.9, 13.8, 12.0, 13.8);
            body.cubicTo(16.1, 13.8, 19.4, 15.9, 19.4, 20.0);
            p.drawPath(body);
            break;
        }
        case I::Tools: {
            QPainterPath wrench;
            wrench.moveTo(14.7, 6.3);
            wrench.cubicTo(15.6, 4.1, 18.0, 3.2, 20.0, 4.4);
            wrench.lineTo(17.1, 7.3);
            wrench.lineTo(16.7, 9.3);
            wrench.lineTo(18.7, 9.7);
            wrench.lineTo(20.6, 7.8);
            wrench.cubicTo(21.1, 9.9, 19.9, 12.2, 17.7, 13.0);
            wrench.cubicTo(16.4, 13.4, 15.0, 13.2, 13.9, 12.5);
            wrench.lineTo(7.5, 18.9);
            wrench.cubicTo(6.6, 19.8, 5.2, 19.8, 4.3, 18.9);
            wrench.cubicTo(3.4, 18.0, 3.4, 16.6, 4.3, 15.7);
            wrench.lineTo(10.7, 9.3);
            wrench.cubicTo(10.0, 8.2, 9.8, 6.8, 10.2, 5.5);
            p.drawPath(wrench);
            break;
        }
        case I::Settings: {
            p.drawEllipse(QPointF(12.0, 12.0), 3.1, 3.1);
            QPainterPath gear;
            constexpr int teeth = 8;
            constexpr qreal pi = 3.14159265358979323846;
            for (int i = 0; i < teeth * 2; ++i) {
                const qreal angle = (pi / teeth) * i - pi / 2.0;
                const qreal r = (i % 2 == 0) ? 8.8 : 6.7;
                const qreal x = 12.0 + std::cos(angle) * r;
                const qreal y = 12.0 + std::sin(angle) * r;
                if (i == 0) {
                    gear.moveTo(x, y);
                } else {
                    gear.lineTo(x, y);
                }
            }
            gear.closeSubpath();
            p.drawPath(gear);
            break;
        }
        case I::Plus: {
            p.drawLine(QPointF(12.0, 5.0), QPointF(12.0, 19.0));
            p.drawLine(QPointF(5.0, 12.0), QPointF(19.0, 12.0));
            break;
        }
        case I::Search: {
            p.drawEllipse(QPointF(10.6, 10.6), 6.2, 6.2);
            p.drawLine(QPointF(15.2, 15.2), QPointF(19.8, 19.8));
            break;
        }
        case I::Folder: {
            QPainterPath path;
            path.moveTo(3.5, 7.2);
            path.quadTo(3.5, 5.6, 5.1, 5.6);
            path.lineTo(9.4, 5.6);
            path.lineTo(11.3, 7.8);
            path.lineTo(18.9, 7.8);
            path.quadTo(20.5, 7.8, 20.5, 9.4);
            path.lineTo(20.5, 17.6);
            path.quadTo(20.5, 19.2, 18.9, 19.2);
            path.lineTo(5.1, 19.2);
            path.quadTo(3.5, 19.2, 3.5, 17.6);
            path.closeSubpath();
            p.drawPath(path);
            break;
        }
        case I::Mods: {
            QPainterPath cube;
            cube.moveTo(12.0, 3.2);
            cube.lineTo(19.8, 7.6);
            cube.lineTo(19.8, 16.4);
            cube.lineTo(12.0, 20.8);
            cube.lineTo(4.2, 16.4);
            cube.lineTo(4.2, 7.6);
            cube.closeSubpath();
            p.drawPath(cube);
            p.drawLine(QPointF(12.0, 12.0), QPointF(19.8, 7.6));
            p.drawLine(QPointF(12.0, 12.0), QPointF(4.2, 7.6));
            p.drawLine(QPointF(12.0, 12.0), QPointF(12.0, 20.8));
            break;
        }
        case I::Edit: {
            QPainterPath pencil;
            pencil.moveTo(4.2, 19.8);
            pencil.lineTo(5.1, 15.2);
            pencil.lineTo(15.8, 4.5);
            pencil.quadTo(17.1, 3.2, 18.4, 4.5);
            pencil.lineTo(19.5, 5.6);
            pencil.quadTo(20.8, 6.9, 19.5, 8.2);
            pencil.lineTo(8.8, 18.9);
            pencil.closeSubpath();
            p.drawPath(pencil);
            p.drawLine(QPointF(14.0, 6.3), QPointF(17.7, 10.0));
            break;
        }
        case I::Console: {
            p.drawRoundedRect(QRectF(3.2, 4.4, 17.6, 15.2), 2.4, 2.4);
            QPainterPath prompt;
            prompt.moveTo(7.2, 9.6);
            prompt.lineTo(10.4, 12.2);
            prompt.lineTo(7.2, 14.8);
            p.drawPath(prompt);
            p.drawLine(QPointF(12.2, 14.8), QPointF(16.6, 14.8));
            break;
        }
        case I::Copy: {
            p.drawRoundedRect(QRectF(8.8, 8.8, 11.2, 11.2), 2.0, 2.0);
            QPainterPath back;
            back.moveTo(15.2, 8.8);
            back.lineTo(15.2, 5.8);
            back.quadTo(15.2, 4.0, 13.4, 4.0);
            back.lineTo(5.8, 4.0);
            back.quadTo(4.0, 4.0, 4.0, 5.8);
            back.lineTo(4.0, 13.4);
            back.quadTo(4.0, 15.2, 5.8, 15.2);
            back.lineTo(8.8, 15.2);
            p.drawPath(back);
            break;
        }
        case I::Export: {
            QPainterPath tray;
            tray.moveTo(4.5, 14.8);
            tray.lineTo(4.5, 18.2);
            tray.quadTo(4.5, 19.8, 6.1, 19.8);
            tray.lineTo(17.9, 19.8);
            tray.quadTo(19.5, 19.8, 19.5, 18.2);
            tray.lineTo(19.5, 14.8);
            p.drawPath(tray);
            p.drawLine(QPointF(12.0, 15.2), QPointF(12.0, 4.4));
            QPainterPath head;
            head.moveTo(7.8, 8.4);
            head.lineTo(12.0, 4.2);
            head.lineTo(16.2, 8.4);
            p.drawPath(head);
            break;
        }
        case I::Shortcut:
        case I::External: {
            QPainterPath box;
            box.moveTo(13.2, 4.8);
            box.lineTo(6.2, 4.8);
            box.quadTo(4.6, 4.8, 4.6, 6.4);
            box.lineTo(4.6, 17.8);
            box.quadTo(4.6, 19.4, 6.2, 19.4);
            box.lineTo(17.6, 19.4);
            box.quadTo(19.2, 19.4, 19.2, 17.8);
            box.lineTo(19.2, 10.8);
            p.drawPath(box);
            p.drawLine(QPointF(10.8, 13.2), QPointF(19.6, 4.4));
            QPainterPath arrow;
            arrow.moveTo(14.8, 4.4);
            arrow.lineTo(19.6, 4.4);
            arrow.lineTo(19.6, 9.2);
            p.drawPath(arrow);
            break;
        }
        case I::Trash: {
            p.drawLine(QPointF(4.4, 6.6), QPointF(19.6, 6.6));
            QPainterPath cap;
            cap.moveTo(9.0, 6.6);
            cap.lineTo(9.4, 4.2);
            cap.quadTo(9.6, 3.6, 10.3, 3.6);
            cap.lineTo(13.7, 3.6);
            cap.quadTo(14.4, 3.6, 14.6, 4.2);
            cap.lineTo(15.0, 6.6);
            p.drawPath(cap);
            QPainterPath bin;
            bin.moveTo(6.6, 6.6);
            bin.lineTo(7.4, 18.8);
            bin.quadTo(7.5, 20.2, 8.9, 20.2);
            bin.lineTo(15.1, 20.2);
            bin.quadTo(16.5, 20.2, 16.6, 18.8);
            bin.lineTo(17.4, 6.6);
            p.drawPath(bin);
            p.drawLine(QPointF(10.2, 10.4), QPointF(10.4, 16.6));
            p.drawLine(QPointF(13.8, 10.4), QPointF(13.6, 16.6));
            break;
        }
        case I::Sparkles: {
            QPainterPath big;
            big.moveTo(11.0, 3.2);
            big.quadTo(11.4, 10.2, 18.0, 10.6);
            big.quadTo(11.4, 11.0, 11.0, 18.0);
            big.quadTo(10.6, 11.0, 4.0, 10.6);
            big.quadTo(10.6, 10.2, 11.0, 3.2);
            big.closeSubpath();
            p.drawPath(big);
            QPainterPath small;
            small.moveTo(18.0, 14.0);
            small.quadTo(18.2, 16.8, 20.8, 17.0);
            small.quadTo(18.2, 17.2, 18.0, 20.0);
            small.quadTo(17.8, 17.2, 15.2, 17.0);
            small.quadTo(17.8, 16.8, 18.0, 14.0);
            small.closeSubpath();
            p.drawPath(small);
            break;
        }
        case I::Sliders: {
            p.drawLine(QPointF(4.2, 7.0), QPointF(19.8, 7.0));
            p.drawLine(QPointF(4.2, 12.0), QPointF(19.8, 12.0));
            p.drawLine(QPointF(4.2, 17.0), QPointF(19.8, 17.0));
            p.setBrush(color);
            p.drawEllipse(QPointF(9.0, 7.0), 2.1, 2.1);
            p.drawEllipse(QPointF(15.2, 12.0), 2.1, 2.1);
            p.drawEllipse(QPointF(10.2, 17.0), 2.1, 2.1);
            break;
        }
        case I::Image: {
            p.drawRoundedRect(QRectF(3.4, 4.8, 17.2, 14.4), 2.2, 2.2);
            p.drawEllipse(QPointF(8.6, 9.6), 1.6, 1.6);
            QPainterPath mtn;
            mtn.moveTo(4.0, 17.8);
            mtn.lineTo(10.0, 12.4);
            mtn.lineTo(13.8, 15.8);
            mtn.lineTo(16.6, 13.0);
            mtn.lineTo(20.2, 16.8);
            p.drawPath(mtn);
            break;
        }
        case I::Check: {
            QPainterPath tick;
            tick.moveTo(4.8, 12.6);
            tick.lineTo(9.8, 17.6);
            tick.lineTo(19.4, 6.8);
            p.drawPath(tick);
            break;
        }
        case I::ChevronRight: {
            QPainterPath ch;
            ch.moveTo(9.2, 5.6);
            ch.lineTo(15.6, 12.0);
            ch.lineTo(9.2, 18.4);
            p.drawPath(ch);
            break;
        }
        case I::ChevronLeft: {
            QPainterPath ch;
            ch.moveTo(14.8, 5.6);
            ch.lineTo(8.4, 12.0);
            ch.lineTo(14.8, 18.4);
            p.drawPath(ch);
            break;
        }
        case I::ChevronDown: {
            QPainterPath ch;
            ch.moveTo(5.6, 9.2);
            ch.lineTo(12.0, 15.6);
            ch.lineTo(18.4, 9.2);
            p.drawPath(ch);
            break;
        }
        case I::Clock: {
            p.drawEllipse(QPointF(12.0, 12.0), 8.5, 8.5);
            QPainterPath hands;
            hands.moveTo(12.0, 7.2);
            hands.lineTo(12.0, 12.2);
            hands.lineTo(15.6, 14.2);
            p.drawPath(hands);
            break;
        }
        case I::Calendar: {
            p.drawRoundedRect(QRectF(3.8, 5.4, 16.4, 14.8), 2.2, 2.2);
            p.drawLine(QPointF(3.8, 10.2), QPointF(20.2, 10.2));
            p.drawLine(QPointF(8.2, 3.4), QPointF(8.2, 7.2));
            p.drawLine(QPointF(15.8, 3.4), QPointF(15.8, 7.2));
            break;
        }
        case I::Menu: {
            p.drawLine(QPointF(4.2, 6.8), QPointF(19.8, 6.8));
            p.drawLine(QPointF(4.2, 12.0), QPointF(19.8, 12.0));
            p.drawLine(QPointF(4.2, 17.2), QPointF(19.8, 17.2));
            break;
        }
        case I::Refresh: {
            p.drawArc(QRectF(4.2, 4.2, 15.6, 15.6), 35 * 16, 290 * 16);
            QPainterPath head;
            head.moveTo(16.0, 4.2);
            head.lineTo(19.6, 6.8);
            head.lineTo(16.4, 9.8);
            p.drawPath(head);
            break;
        }
        case I::Layers: {
            QPainterPath top;
            top.moveTo(12.0, 3.8);
            top.lineTo(20.2, 8.2);
            top.lineTo(12.0, 12.6);
            top.lineTo(3.8, 8.2);
            top.closeSubpath();
            p.drawPath(top);
            QPainterPath mid;
            mid.moveTo(3.8, 12.4);
            mid.lineTo(12.0, 16.8);
            mid.lineTo(20.2, 12.4);
            p.drawPath(mid);
            QPainterPath bot;
            bot.moveTo(3.8, 16.2);
            bot.lineTo(12.0, 20.4);
            bot.lineTo(20.2, 16.2);
            p.drawPath(bot);
            break;
        }
        case I::Cpu: {
            p.drawRoundedRect(QRectF(6.4, 6.4, 11.2, 11.2), 1.8, 1.8);
            p.drawRoundedRect(QRectF(9.6, 9.6, 4.8, 4.8), 0.8, 0.8);
            for (qreal v : { 9.0, 12.0, 15.0 }) {
                p.drawLine(QPointF(v, 3.4), QPointF(v, 6.4));
                p.drawLine(QPointF(v, 17.6), QPointF(v, 20.6));
                p.drawLine(QPointF(3.4, v), QPointF(6.4, v));
                p.drawLine(QPointF(17.6, v), QPointF(20.6, v));
            }
            break;
        }
        case I::Download: {
            p.drawLine(QPointF(12.0, 4.2), QPointF(12.0, 15.0));
            QPainterPath head;
            head.moveTo(7.6, 11.0);
            head.lineTo(12.0, 15.4);
            head.lineTo(16.4, 11.0);
            p.drawPath(head);
            QPainterPath base;
            base.moveTo(4.5, 16.4);
            base.lineTo(4.5, 18.6);
            base.quadTo(4.5, 19.8, 5.7, 19.8);
            base.lineTo(18.3, 19.8);
            base.quadTo(19.5, 19.8, 19.5, 18.6);
            base.lineTo(19.5, 16.4);
            p.drawPath(base);
            break;
        }
        case I::Star: {
            QPainterPath star;
            constexpr qreal pi = 3.14159265358979323846;
            for (int i = 0; i < 10; ++i) {
                const qreal angle = -pi / 2.0 + i * (pi / 5.0);
                const qreal r = (i % 2 == 0) ? 8.8 : 4.1;
                const qreal x = 12.0 + std::cos(angle) * r;
                const qreal y = 12.2 + std::sin(angle) * r;
                if (i == 0) {
                    star.moveTo(x, y);
                } else {
                    star.lineTo(x, y);
                }
            }
            star.closeSubpath();
            p.drawPath(star);
            break;
        }
        case I::Grid: {
            p.drawRoundedRect(QRectF(4.0, 4.0, 6.8, 6.8), 1.6, 1.6);
            p.drawRoundedRect(QRectF(13.2, 4.0, 6.8, 6.8), 1.6, 1.6);
            p.drawRoundedRect(QRectF(4.0, 13.2, 6.8, 6.8), 1.6, 1.6);
            p.drawRoundedRect(QRectF(13.2, 13.2, 6.8, 6.8), 1.6, 1.6);
            break;
        }
        case I::List: {
            for (qreal y : { 7.0, 12.0, 17.0 }) {
                p.setPen(Qt::NoPen);
                p.setBrush(color);
                p.drawEllipse(QPointF(5.2, y), 1.25, 1.25);
                p.setPen(pen);
                p.drawLine(QPointF(9.0, y), QPointF(19.6, y));
            }
            break;
        }
        case I::Kill: {
            p.drawEllipse(QPointF(12.0, 12.0), 8.2, 8.2);
            p.drawLine(QPointF(9.0, 9.0), QPointF(15.0, 15.0));
            p.drawLine(QPointF(15.0, 9.0), QPointF(9.0, 15.0));
            break;
        }
        case I::News: {
            p.drawRoundedRect(QRectF(3.6, 5.2, 16.8, 13.6), 2.0, 2.0);
            p.drawLine(QPointF(7.2, 9.6), QPointF(16.8, 9.6));
            p.drawLine(QPointF(7.2, 13.0), QPointF(14.0, 13.0));
            p.drawLine(QPointF(7.2, 16.0), QPointF(11.6, 16.0));
            break;
        }
        case I::Info: {
            p.drawEllipse(QPointF(12.0, 12.0), 8.5, 8.5);
            p.drawLine(QPointF(12.0, 11.2), QPointF(12.0, 16.4));
            p.setPen(Qt::NoPen);
            p.setBrush(color);
            p.drawEllipse(QPointF(12.0, 7.8), 1.15, 1.15);
            break;
        }
        case I::Flame: {
            QPainterPath flame;
            flame.moveTo(12.4, 3.2);
            flame.cubicTo(15.0, 6.4, 18.6, 9.2, 18.6, 13.6);
            flame.cubicTo(18.6, 17.6, 15.6, 20.6, 12.0, 20.6);
            flame.cubicTo(8.4, 20.6, 5.4, 17.8, 5.4, 14.0);
            flame.cubicTo(5.4, 11.3, 6.8, 9.4, 8.2, 8.0);
            flame.cubicTo(8.3, 9.8, 9.1, 10.8, 10.0, 11.2);
            flame.cubicTo(9.8, 8.4, 10.6, 5.4, 12.4, 3.2);
            flame.closeSubpath();
            p.drawPath(flame);
            break;
        }
        case I::Shield: {
            QPainterPath sh;
            sh.moveTo(12.0, 3.4);
            sh.lineTo(19.0, 6.2);
            sh.lineTo(19.0, 11.8);
            sh.cubicTo(19.0, 16.2, 15.8, 19.3, 12.0, 20.6);
            sh.cubicTo(8.2, 19.3, 5.0, 16.2, 5.0, 11.8);
            sh.lineTo(5.0, 6.2);
            sh.closeSubpath();
            p.drawPath(sh);
            break;
        }
        case I::Keyboard: {
            p.drawRoundedRect(QRectF(2.8, 6.0, 18.4, 12.0), 2.2, 2.2);
            p.drawLine(QPointF(6.4, 10.0), QPointF(6.6, 10.0));
            p.drawLine(QPointF(10.0, 10.0), QPointF(10.2, 10.0));
            p.drawLine(QPointF(13.8, 10.0), QPointF(14.0, 10.0));
            p.drawLine(QPointF(17.4, 10.0), QPointF(17.6, 10.0));
            p.drawLine(QPointF(7.4, 14.2), QPointF(16.6, 14.2));
            break;
        }
        case I::Reset: {
            p.drawArc(QRectF(4.4, 4.4, 15.2, 15.2), 145 * 16, -280 * 16);
            QPainterPath arrow;
            arrow.moveTo(4.2, 5.2);
            arrow.lineTo(4.2, 9.8);
            arrow.lineTo(8.8, 9.8);
            p.drawPath(arrow);
            break;
        }
    }
}

}  // namespace

namespace FaustIcons {

void render(QPainter* painter, const QRectF& rect, Icon icon, const QColor& color, qreal strokeWidth)
{
    if (!painter || rect.isEmpty()) {
        return;
    }

    if (icon == Icon::BrandMark) {
        renderBrandMark(painter, rect, color, color.lighter(135));
        return;
    }

    const qreal side = std::min(rect.width(), rect.height());
    if (side <= 0.0) {
        return;
    }

    const qreal scale = side / kViewBox;
    const qreal tx = rect.left() + (rect.width() - side) * 0.5;
    const qreal ty = rect.top() + (rect.height() - side) * 0.5;

    painter->save();
    painter->translate(tx, ty);
    painter->scale(scale, scale);
    drawIcon24(*painter, icon, color, strokeWidth);
    painter->restore();
}

void renderBrandMark(QPainter* painter, const QRectF& rect, const QColor& accent, const QColor& accent2)
{
    if (!painter || rect.isEmpty()) {
        return;
    }

    const qreal side = std::min(rect.width(), rect.height());
    if (side <= 0.0) {
        return;
    }

    const qreal scale = side / kViewBox;
    const qreal tx = rect.left() + (rect.width() - side) * 0.5;
    const qreal ty = rect.top() + (rect.height() - side) * 0.5;

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->translate(tx, ty);
    painter->scale(scale, scale);

    // Outer radiant prism-diamond silhouette
    QPolygonF outer;
    outer << QPointF(12.0, 1.8) << QPointF(21.0, 10.6) << QPointF(12.0, 22.2) << QPointF(3.0, 10.6);
    QLinearGradient mainGrad(3.0, 2.0, 21.0, 22.0);
    mainGrad.setColorAt(0.0, accent);
    mainGrad.setColorAt(1.0, accent2);
    painter->setPen(Qt::NoPen);
    painter->setBrush(mainGrad);
    painter->drawPolygon(outer);

    // Right shadow facet for crisp 3D depth
    QPolygonF rightFacet;
    rightFacet << QPointF(12.0, 1.8) << QPointF(21.0, 10.6) << QPointF(12.0, 22.2) << QPointF(13.2, 11.4);
    painter->setBrush(QColor(0, 0, 0, 56));
    painter->drawPolygon(rightFacet);

    // Top-left luminous highlight bevel
    QPolygonF topLeft;
    topLeft << QPointF(12.0, 1.8) << QPointF(12.0, 11.2) << QPointF(3.0, 10.6);
    painter->setBrush(QColor(255, 255, 255, 92));
    painter->drawPolygon(topLeft);

    // Inner bright core diamond
    QPolygonF core;
    core << QPointF(12.0, 6.2) << QPointF(16.0, 10.8) << QPointF(12.0, 16.4) << QPointF(8.0, 10.8);
    QLinearGradient coreGrad(8.0, 6.0, 16.0, 16.5);
    coreGrad.setColorAt(0.0, QColor(255, 255, 255, 225));
    coreGrad.setColorAt(1.0, QColor(255, 255, 255, 95));
    painter->setBrush(coreGrad);
    painter->drawPolygon(core);

    painter->restore();
}

QIcon makeIcon(Icon icon, const QColor& color, int logicalSize, qreal strokeWidth)
{
    QIcon result;
    const int size = std::max(12, logicalSize);
    for (const qreal dpr : { 1.0, 2.0, 3.0 }) {
        const int px = qRound(size * dpr);
        QPixmap pm(px, px);
        pm.fill(Qt::transparent);
        pm.setDevicePixelRatio(dpr);
        {
            QPainter p(&pm);
            p.setRenderHint(QPainter::Antialiasing, true);
            render(&p, QRectF(0.0, 0.0, size, size), icon, color, strokeWidth);
        }
        result.addPixmap(pm);
    }
    return result;
}

}  // namespace FaustIcons
