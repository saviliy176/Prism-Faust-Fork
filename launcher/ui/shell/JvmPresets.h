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
#include <QString>

class MinecraftInstance;

enum class JvmPresetId {
    Default = 0,
    Balanced = 1,
    MaxFpsAikar = 2,
    LowRam = 3
};

struct JvmPresetInfo {
    JvmPresetId id;
    QString key;
    QString label;             // short chip text: "Default", "Balanced", "Max FPS", "Low RAM"
    QString tooltip;           // clear concise explanation
    QString jvmArgs;           // exact JVM args (empty for Default)
    int recommendedMaxMb = 0;  // 0 = don't override memory
    int recommendedMinMb = 0;
};

namespace JvmPresets {
quint64 systemTotalRamMb();
QList<JvmPresetInfo> all();
JvmPresetId detectPreset(MinecraftInstance* inst);
bool applyPreset(MinecraftInstance* inst, JvmPresetId id, QString* outSummary = nullptr);
bool boostMemory(MinecraftInstance* inst, int deltaMb = 2048, int* outNewMaxMb = nullptr);
}
