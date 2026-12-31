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

#include "JvmPresets.h"

#include <QObject>
#include <algorithm>

#include "minecraft/MinecraftInstance.h"
#include "settings/SettingsObject.h"

#ifdef Q_OS_WIN
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace {

int roundDownTo512(int mb)
{
    return (mb / 512) * 512;
}

QString aikarFlagsForRam(int maxMemMb)
{
    const bool largeHeap = maxMemMb >= 12288;
    const QString region = largeHeap ? QStringLiteral("16M") : QStringLiteral("8M");
    const QString newSize = largeHeap ? QStringLiteral("40") : QStringLiteral("30");
    const QString maxNewSize = largeHeap ? QStringLiteral("50") : QStringLiteral("40");
    const QString ihoc = largeHeap ? QStringLiteral("20") : QStringLiteral("15");
    const QString reserve = largeHeap ? QStringLiteral("15") : QStringLiteral("20");

    return QStringLiteral(
               "-XX:+UseG1GC -XX:+ParallelRefProcEnabled -XX:MaxGCPauseMillis=200 "
               "-XX:+UnlockExperimentalVMOptions -XX:+DisableExplicitGC -XX:+AlwaysPreTouch "
               "-XX:G1NewSizePercent=%1 -XX:G1MaxNewSizePercent=%2 -XX:G1HeapRegionSize=%3 "
               "-XX:G1ReservePercent=%4 -XX:G1HeapWastePercent=5 -XX:G1MixedGCCountTarget=4 "
               "-XX:InitiatingHeapOccupancyPercent=%5 -XX:G1MixedGCLiveThresholdPercent=90 "
               "-XX:G1RSetUpdatingPauseTimePercent=5 -XX:SurvivorRatio=32 "
               "-XX:+PerfDisableSharedMem -XX:MaxTenuringThreshold=1")
        .arg(newSize, maxNewSize, region, reserve, ihoc);
}

QString balancedFlags()
{
    return QStringLiteral(
        "-XX:+UseG1GC -XX:+UnlockExperimentalVMOptions -XX:G1NewSizePercent=25 "
        "-XX:G1ReservePercent=20 -XX:MaxGCPauseMillis=50 -XX:G1HeapRegionSize=32M "
        "-XX:+DisableExplicitGC");
}

QString lowRamFlags()
{
    return QStringLiteral(
        "-XX:+UseG1GC -XX:+UnlockExperimentalVMOptions -XX:G1NewSizePercent=20 "
        "-XX:G1ReservePercent=20 -XX:MaxGCPauseMillis=50 -XX:G1HeapRegionSize=16M "
        "-XX:+DisableExplicitGC");
}

}  // namespace

namespace JvmPresets {

quint64 systemTotalRamMb()
{
#ifdef Q_OS_WIN
    MEMORYSTATUSEX status{};
    status.dwLength = sizeof(status);
    if (GlobalMemoryStatusEx(&status) && status.ullTotalPhys > 0) {
        return static_cast<quint64>(status.ullTotalPhys / (1024ULL * 1024ULL));
    }
#endif
    return 8192ULL;
}

QList<JvmPresetInfo> all()
{
    const int totalMb = static_cast<int>(std::min<quint64>(systemTotalRamMb(), 1024ULL * 1024ULL));

    const int balancedMax = std::clamp(roundDownTo512(totalMb / 2), 2048, 6144);
    const int balancedMin = std::min(1024, balancedMax / 2);

    const int aikarMax = std::clamp(roundDownTo512(totalMb / 2), 4096, 8192);
    const int aikarMin = std::min(2048, aikarMax / 2);

    QList<JvmPresetInfo> presets;
    presets.reserve(4);

    presets.append({
        JvmPresetId::Default,
        QStringLiteral("default"),
        QObject::tr("Default"),
        QObject::tr("Uses Prism global memory and JVM flags without per-instance overrides."),
        QString(),
        0,
        0,
    });

    presets.append({
        JvmPresetId::Balanced,
        QStringLiteral("balanced"),
        QObject::tr("Balanced"),
        QObject::tr("Low-pause G1GC with safe memory allocation (%1 MB max) that leaves breathing room for your OS.")
            .arg(balancedMax),
        balancedFlags(),
        balancedMax,
        balancedMin,
    });

    presets.append({
        JvmPresetId::MaxFpsAikar,
        QStringLiteral("max_fps_aikar"),
        QObject::tr("Max FPS"),
        QObject::tr("Battle-tested Aikar G1GC flags tuned for smooth frame times and heavy modpacks (%1 MB max).")
            .arg(aikarMax),
        aikarFlagsForRam(aikarMax),
        aikarMax,
        aikarMin,
    });

    presets.append({
        JvmPresetId::LowRam,
        QStringLiteral("low_ram"),
        QObject::tr("Low RAM"),
        QObject::tr("Lightweight G1GC profile capped at 2048 MB for older systems or light vanilla setups."),
        lowRamFlags(),
        2048,
        512,
    });

    return presets;
}

JvmPresetId detectPreset(MinecraftInstance* inst)
{
    if (!inst) {
        return JvmPresetId::Default;
    }
    SettingsObject* s = inst->settings();
    if (!s) {
        return JvmPresetId::Default;
    }

    const bool overrideArgs = s->get(QStringLiteral("OverrideJavaArgs")).toBool();
    const bool overrideMem = s->get(QStringLiteral("OverrideMemory")).toBool();
    if (!overrideArgs && !overrideMem) {
        return JvmPresetId::Default;
    }

    const QString args = s->get(QStringLiteral("JvmArgs")).toString();
    const int maxMem = s->get(QStringLiteral("MaxMemAlloc")).toInt();

    if (args.contains(QStringLiteral("G1MixedGCLiveThresholdPercent=90")) || args.contains(QStringLiteral("AlwaysPreTouch"))) {
        return JvmPresetId::MaxFpsAikar;
    }
    if (args.contains(QStringLiteral("G1HeapRegionSize=16M")) && (!overrideMem || maxMem <= 2560)) {
        return JvmPresetId::LowRam;
    }
    if (args.contains(QStringLiteral("UseG1GC")) && args.contains(QStringLiteral("MaxGCPauseMillis=50"))) {
        return JvmPresetId::Balanced;
    }
    return JvmPresetId::Default;
}

bool applyPreset(MinecraftInstance* inst, JvmPresetId id, QString* outSummary)
{
    if (!inst) {
        return false;
    }
    SettingsObject* s = inst->settings();
    if (!s) {
        return false;
    }

    const QList<JvmPresetInfo> presets = all();
    const auto it = std::find_if(presets.cbegin(), presets.cend(), [id](const JvmPresetInfo& p) { return p.id == id; });
    if (it == presets.cend()) {
        return false;
    }

    SettingsObject::Lock lock(s);

    if (id == JvmPresetId::Default) {
        s->set(QStringLiteral("OverrideJavaArgs"), false);
        s->set(QStringLiteral("OverrideMemory"), false);
        if (outSummary) {
            *outSummary = QObject::tr("Reverted to global JVM and memory defaults.");
        }
        return true;
    }

    QString args = it->jvmArgs;
    if (id == JvmPresetId::MaxFpsAikar && it->recommendedMaxMb >= 12288) {
        args = aikarFlagsForRam(it->recommendedMaxMb);
    }

    s->set(QStringLiteral("OverrideJavaArgs"), true);
    s->set(QStringLiteral("JvmArgs"), args);

    if (it->recommendedMaxMb > 0) {
        s->set(QStringLiteral("OverrideMemory"), true);
        s->set(QStringLiteral("MaxMemAlloc"), it->recommendedMaxMb);
        s->set(QStringLiteral("MinMemAlloc"), std::max(512, it->recommendedMinMb));
    }

    if (outSummary) {
        *outSummary = QObject::tr("Applied %1 preset (%2 MB max).").arg(it->label).arg(it->recommendedMaxMb);
    }
    return true;
}

bool boostMemory(MinecraftInstance* inst, int deltaMb, int* outNewMaxMb)
{
    if (!inst || deltaMb <= 0) {
        return false;
    }
    SettingsObject* s = inst->settings();
    if (!s) {
        return false;
    }

    const int totalMb = static_cast<int>(std::min<quint64>(systemTotalRamMb(), 1024ULL * 1024ULL));
    const int safeCapMb = std::max(2048, static_cast<int>(totalMb * 0.75));
    const int currentMax = std::max(1024, s->get(QStringLiteral("MaxMemAlloc")).toInt());
    const int newMax = std::clamp(currentMax + deltaMb, 1024, safeCapMb);
    const int currentMin = s->get(QStringLiteral("MinMemAlloc")).toInt();
    const int newMin = std::clamp(std::max(currentMin, 512), 512, std::min(newMax, 2048));

    SettingsObject::Lock lock(s);
    s->set(QStringLiteral("OverrideMemory"), true);
    s->set(QStringLiteral("MaxMemAlloc"), newMax);
    s->set(QStringLiteral("MinMemAlloc"), newMin);

    if (outNewMaxMb) {
        *outNewMaxMb = newMax;
    }
    return true;
}

}  // namespace JvmPresets
