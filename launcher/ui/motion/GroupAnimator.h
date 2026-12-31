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

#include <QHash>
#include <QObject>
#include <QPointer>
#include <QString>

class QVariantAnimation;

class GroupAnimator : public QObject {
    Q_OBJECT
   public:
    explicit GroupAnimator(QObject* parent = nullptr);
    ~GroupAnimator() override;

    void animateGroup(const QString& groupKey, bool collapsed);
    qreal expandProgress(const QString& groupKey, bool fallbackCollapsed) const;
    bool isAnimating(const QString& groupKey) const;

   signals:
    void frameUpdated(const QString& groupKey, qreal progress);
    void finished(const QString& groupKey);

   private:
    QHash<QString, QPointer<QVariantAnimation>> m_animations;
    QHash<QString, qreal> m_progress;
};
