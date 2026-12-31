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
#include <QPair>
#include <QPointer>
#include <QString>
#include <QWidget>

class QTimer;
class QVariantAnimation;

enum class ToastKind {
    Info,
    Success,
    Warning,
    Error
};

class ToastNotification : public QWidget {
    Q_OBJECT
   public:
    static void showMessage(QWidget* host,
                            const QString& text,
                            ToastKind kind = ToastKind::Info,
                            int durationMs = 3000);

   protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

   private:
    explicit ToastNotification(QWidget* host, const QString& text, ToastKind kind, int durationMs);
    void updateMetricsAndPosition();
    void dismiss(bool immediate = false);
    QPair<QColor, QColor> accentGradient() const;

    QPointer<QWidget> m_host;
    QString m_text;
    ToastKind m_kind = ToastKind::Info;
    int m_displayDurationMs = 3000;
    qreal m_progress = 0.0;
    bool m_dismissing = false;
    QPointer<QVariantAnimation> m_animation;
    QPointer<QTimer> m_dismissTimer;
};
