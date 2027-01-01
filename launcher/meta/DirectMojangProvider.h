// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Prism Launcher - Minecraft Launcher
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

#include <QString>

#include "net/Mode.h"
#include "tasks/Task.h"

namespace Meta {
class BaseEntity;
class DirectMojangLoadTask;

namespace DirectMojangProvider {

inline constexpr const char* kModePrismMeta = "prism_meta";
inline constexpr const char* kModeMojangDirect = "mojang_direct";
inline constexpr const char* kDefaultManifestUrl = "https://piston-meta.mojang.com/mc/game/version_manifest_v2.json";
inline constexpr const char* kFallbackManifestUrl = "https://launchermeta.mojang.com/mc/game/version_manifest_v2.json";

bool isDirectMode();
QString manifestUrl();  // reads MojangManifestURLOverride setting or kDefaultManifestUrl
bool handlesEntity(const QString& localFilename);
Task::Ptr createLoadTask(BaseEntity* entity, Net::Mode mode, bool forceReload);
void clearMemoryCache();

}  // namespace DirectMojangProvider
}  // namespace Meta
