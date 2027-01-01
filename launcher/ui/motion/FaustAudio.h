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
#include <QtGlobal>

namespace FaustAudio {

enum class Sound {
    Click = 0,
    Toggle = 1,
    TabSwitch = 2,
    ThemeSwitch = 3,
    Launch = 4,
    Success = 5,
    Warning = 6,
    Delete = 7
};

constexpr int kSoundCount = 8;

struct PackInfo {
    QString id;
    QString label;
    QString description;
};

struct EventInfo {
    Sound sound;
    QString key;
    QString label;
    bool defaultEnabled;
};

const QList<PackInfo>& packs();
const QList<EventInfo>& events();

bool isEnabled();
void setEnabled(bool enabled);

int volume();  // 0..100 (perceptual dB curve)
void setVolume(int vol);

QString packId();
void setPackId(const QString& id);

int pitchSemitones();  // -12..+12
void setPitchSemitones(int semitones);

int warmth();  // 0..100 (soft/dark <-> open/crisp)
void setWarmth(int value);

int reverb();  // 0..100 (dry <-> airy stereo room)
void setReverb(int value);

bool isEventEnabled(Sound sound);
void setEventEnabled(Sound sound, bool enabled);

int eventVolume(Sound sound);  // 0..150%
void setEventVolume(Sound sound, int percent);

QString customSoundPath(Sound sound);
void setCustomSoundPath(Sound sound, const QString& path);

void resetDefaults();

void play(Sound sound);
/// Plays regardless of the event's individual mute toggle (used by Sound Studio preview buttons).
void playPreview(Sound sound);
/// Cleanly stops audio worker before process teardown.
void shutdown();

}  // namespace FaustAudio
