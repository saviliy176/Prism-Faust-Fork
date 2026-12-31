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
#include <QString>
#include <QWidget>

#include "ui/themes/DesignTokens.h"

class MinecraftInstance;
class QLabel;
class QPushButton;

struct CrashReportInfo {
    bool valid = false;
    QString category;        // e.g. "Out of Memory", "Java Version Mismatch", "Mod Conflict", "Graphics / Driver", "World / File", "Network / Auth", "Crash"
    QString title;           // short plain headline
    QString explanation;     // 1-2 clear sentences telling user what happened & what to do
    QString detailLine;      // extracted offending mod / exception / version line
    QString logPath;         // newest crash-report or latest.log path if found
    QString excerpt;         // short raw excerpt for Copy Report
    bool canBoostRam = false;
    bool canOpenMods = false;
    QColor severityColor;    // semantic color hint
};

namespace CrashAnalyzer {
CrashReportInfo analyzeInstance(MinecraftInstance* inst);
}

class CrashDiagnosisCard : public QWidget {
    Q_OBJECT
   public:
    explicit CrashDiagnosisCard(QWidget* parent = nullptr);

    void setReport(const CrashReportInfo& info);
    void clearReport();
    void applyDesignTokens(const DesignTokens& tokens);
    bool hasReport() const { return m_info.valid; }

   signals:
    void openModsClicked();
    void boostRamClicked();
    void openLogClicked();
    void copyReportClicked(const QString& text);
    void dismissClicked();

   protected:
    void paintEvent(QPaintEvent* event) override;

   private:
    void refreshStyles();
    QString buildCopyPayload() const;

    DesignTokens m_tokens;
    CrashReportInfo m_info;

    QWidget* m_iconBadge = nullptr;
    QLabel* m_titleLabel = nullptr;
    QLabel* m_categoryLabel = nullptr;
    QLabel* m_explanationLabel = nullptr;
    QLabel* m_detailLabel = nullptr;
    QPushButton* m_boostRamBtn = nullptr;
    QPushButton* m_openModsBtn = nullptr;
    QPushButton* m_openLogBtn = nullptr;
    QPushButton* m_copyBtn = nullptr;
    QPushButton* m_dismissBtn = nullptr;
};
