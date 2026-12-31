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
#include <QtGlobal>

namespace FaustAudio {

enum class Sound {
    Click,       // crisp soft tactile pop (~35ms)
    Toggle,      // subtle double-pip (~55ms)
    TabSwitch,   // airy soft whoosh-click (~65ms)
    ThemeSwitch, // warm gentle two-note chime (~220ms)
    Launch,      // uplifting crisp three-note chord (~360ms)
    Success,     // clean bright confirm ping (~180ms)
    Warning,     // calm low muted double-tone (~200ms)
    Delete       // soft muffled thud (~140ms)
};

bool isEnabled();
void setEnabled(bool enabled);
int volume(); // 0..100
void setVolume(int vol);
void play(Sound sound);

} // namespace FaustAudio
