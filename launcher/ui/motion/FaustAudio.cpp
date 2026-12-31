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

#include "ui/motion/FaustAudio.h"

#include <QByteArray>
#include <QElapsedTimer>
#include <QMutex>
#include <QMutexLocker>
#include <QVariant>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <vector>

#include "Application.h"
#include "settings/SettingsObject.h"

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <mmsystem.h>

namespace {

constexpr int kSampleRate = 44100;
constexpr uint16_t kNumChannels = 1;
constexpr uint16_t kBitsPerSample = 16;
constexpr std::size_t kSoundCount = 8;
constexpr qint64 kRateLimitMs = 25;
constexpr double kTwoPi = 2.0 * std::numbers::pi_v<double>;

inline std::size_t soundIndex(FaustAudio::Sound sound)
{
    return static_cast<std::size_t>(sound);
}

inline int msToSamples(double ms)
{
    return std::max(1, static_cast<int>(std::lround(ms * static_cast<double>(kSampleRate) / 1000.0)));
}

// Smooth half-cosine attack + exponential decay with clean tail fade to zero.
inline double smoothEnv(double tSec, double durSec, double attackSec, double decayRate)
{
    if (tSec < 0.0 || tSec >= durSec) {
        return 0.0;
    }
    double attack = 1.0;
    if (attackSec > 0.0 && tSec < attackSec) {
        attack = 0.5 * (1.0 - std::cos(std::numbers::pi_v<double> * (tSec / attackSec)));
    }
    const double decay = std::exp(-decayRate * std::max(0.0, tSec - attackSec));
    const double tailFadeSec = std::min(0.012, durSec * 0.25);
    double tail = 1.0;
    if (tailFadeSec > 0.0 && tSec > durSec - tailFadeSec) {
        const double rem = std::clamp((durSec - tSec) / tailFadeSec, 0.0, 1.0);
        tail = 0.5 * (1.0 - std::cos(std::numbers::pi_v<double> * rem));
    }
    return attack * decay * tail;
}

// Deterministic xorshift32 noise source in [-1, 1] for subtle filtered air transients.
struct SoftNoise {
    uint32_t state = 0x5A3C9E21u;
    double next()
    {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return (static_cast<double>(state) / 2147483647.5) - 1.0;
    }
};

void addWarmTone(std::vector<float>& buf,
                 double startMs,
                 double durMs,
                 double startHz,
                 double endHz,
                 double gain,
                 double attackMs,
                 double decayRate,
                 double h2Gain = 0.14,
                 double h3Gain = 0.0)
{
    const int startIdx = std::max(0, static_cast<int>(std::lround(startMs * static_cast<double>(kSampleRate) / 1000.0)));
    const int len = msToSamples(durMs);
    const int endIdx = std::min(static_cast<int>(buf.size()), startIdx + len);
    const double durSec = durMs / 1000.0;
    const double attackSec = attackMs / 1000.0;
    const double dt = 1.0 / static_cast<double>(kSampleRate);

    double phase = 0.0;
    for (int i = startIdx; i < endIdx; ++i) {
        const double tSec = static_cast<double>(i - startIdx) * dt;
        const double u = std::clamp(tSec / durSec, 0.0, 1.0);
        const double freq = startHz + (endHz - startHz) * u;
        phase += kTwoPi * freq * dt;

        const double env = smoothEnv(tSec, durSec, attackSec, decayRate);
        const double hDecay = std::exp(-decayRate * 0.65 * tSec);
        double sample = std::sin(phase);
        if (h2Gain > 0.0) {
            sample += h2Gain * hDecay * std::sin(phase * 2.0);
        }
        if (h3Gain > 0.0) {
            sample += h3Gain * hDecay * hDecay * std::sin(phase * 3.0);
        }
        buf[static_cast<std::size_t>(i)] += static_cast<float>(sample * env * gain);
    }
}

void addFilteredNoise(std::vector<float>& buf,
                      double startMs,
                      double durMs,
                      double gain,
                      double attackMs,
                      double decayRate,
                      double lpAlphaStart,
                      double lpAlphaEnd,
                      double hpAlpha)
{
    const int startIdx = std::max(0, static_cast<int>(std::lround(startMs * static_cast<double>(kSampleRate) / 1000.0)));
    const int len = msToSamples(durMs);
    const int endIdx = std::min(static_cast<int>(buf.size()), startIdx + len);
    const double durSec = durMs / 1000.0;
    const double attackSec = attackMs / 1000.0;
    const double dt = 1.0 / static_cast<double>(kSampleRate);

    SoftNoise rng;
    double lp = 0.0;
    double hp = 0.0;
    double prevLp = 0.0;

    for (int i = startIdx; i < endIdx; ++i) {
        const double tSec = static_cast<double>(i - startIdx) * dt;
        const double u = std::clamp(tSec / durSec, 0.0, 1.0);
        const double lpAlpha = lpAlphaStart + (lpAlphaEnd - lpAlphaStart) * u;
        const double x = rng.next();
        lp += lpAlpha * (x - lp);
        hp = hpAlpha * (hp + lp - prevLp);
        prevLp = lp;

        const double env = smoothEnv(tSec, durSec, attackSec, decayRate);
        buf[static_cast<std::size_t>(i)] += static_cast<float>(hp * env * gain);
    }
}

void removeDcAndSoftNormalize(std::vector<float>& buf, float targetPeak)
{
    if (buf.empty()) {
        return;
    }
    double sum = 0.0;
    for (float s : buf) {
        sum += static_cast<double>(s);
    }
    const float mean = static_cast<float>(sum / static_cast<double>(buf.size()));

    float peak = 0.0f;
    for (float& s : buf) {
        s -= mean;
        peak = std::max(peak, std::abs(s));
    }
    if (peak > 1e-5f) {
        const float scale = targetPeak / peak;
        for (float& s : buf) {
            s *= scale;
        }
    }
    // Guarantee exact zero endpoints so WinMM never pops on start/stop.
    buf.front() = 0.0f;
    buf.back() = 0.0f;
}

std::vector<float> synthesize(FaustAudio::Sound sound)
{
    std::vector<float> buf;
    switch (sound) {
        case FaustAudio::Sound::Click:
            // Crisp soft tactile pop (~35ms)
            buf.assign(static_cast<std::size_t>(msToSamples(35.0)), 0.0f);
            addWarmTone(buf, 0.0, 34.0, 680.0, 260.0, 0.85, 1.2, 85.0, 0.16, 0.0);
            addFilteredNoise(buf, 0.0, 9.0, 0.22, 0.5, 210.0, 0.45, 0.18, 0.72);
            removeDcAndSoftNormalize(buf, 0.55f);
            break;

        case FaustAudio::Sound::Toggle:
            // Subtle double-pip (~55ms)
            buf.assign(static_cast<std::size_t>(msToSamples(55.0)), 0.0f);
            addWarmTone(buf, 0.0, 24.0, 520.0, 540.0, 0.55, 1.5, 95.0, 0.12, 0.0);
            addWarmTone(buf, 22.0, 33.0, 740.0, 760.0, 0.72, 1.6, 80.0, 0.14, 0.0);
            removeDcAndSoftNormalize(buf, 0.50f);
            break;

        case FaustAudio::Sound::TabSwitch:
            // Airy soft whoosh-click (~65ms)
            buf.assign(static_cast<std::size_t>(msToSamples(65.0)), 0.0f);
            addFilteredNoise(buf, 0.0, 62.0, 0.42, 8.0, 42.0, 0.10, 0.34, 0.80);
            addWarmTone(buf, 6.0, 44.0, 390.0, 590.0, 0.35, 3.0, 58.0, 0.10, 0.0);
            removeDcAndSoftNormalize(buf, 0.46f);
            break;

        case FaustAudio::Sound::ThemeSwitch:
            // Warm gentle two-note chime (~220ms) — E5 -> B5
            buf.assign(static_cast<std::size_t>(msToSamples(220.0)), 0.0f);
            addWarmTone(buf, 0.0, 175.0, 659.25, 659.25, 0.65, 3.5, 15.0, 0.16, 0.04);
            addWarmTone(buf, 62.0, 158.0, 987.77, 987.77, 0.58, 4.0, 16.5, 0.12, 0.03);
            removeDcAndSoftNormalize(buf, 0.54f);
            break;

        case FaustAudio::Sound::Launch:
            // Uplifting crisp three-note chord (~360ms) — C5 / E5 / G5 + subtle C6 halo
            buf.assign(static_cast<std::size_t>(msToSamples(360.0)), 0.0f);
            addWarmTone(buf, 0.0, 340.0, 523.25, 523.25, 0.55, 4.0, 8.2, 0.16, 0.03);
            addWarmTone(buf, 52.0, 300.0, 659.25, 659.25, 0.50, 4.0, 8.8, 0.14, 0.03);
            addWarmTone(buf, 108.0, 252.0, 783.99, 783.99, 0.52, 4.5, 9.6, 0.12, 0.02);
            addWarmTone(buf, 118.0, 240.0, 1046.50, 1046.50, 0.24, 6.0, 11.5, 0.08, 0.0);
            removeDcAndSoftNormalize(buf, 0.60f);
            break;

        case FaustAudio::Sound::Success:
            // Clean bright confirm ping (~180ms) — G5 with soft D6 overtone
            buf.assign(static_cast<std::size_t>(msToSamples(180.0)), 0.0f);
            addWarmTone(buf, 0.0, 178.0, 783.99, 783.99, 0.72, 2.5, 19.0, 0.10, 0.0);
            addWarmTone(buf, 0.0, 145.0, 1174.66, 1174.66, 0.26, 2.5, 24.0, 0.06, 0.0);
            removeDcAndSoftNormalize(buf, 0.54f);
            break;

        case FaustAudio::Sound::Warning:
            // Calm low muted double-tone (~200ms) — E4 -> D4
            buf.assign(static_cast<std::size_t>(msToSamples(200.0)), 0.0f);
            addWarmTone(buf, 0.0, 88.0, 329.63, 326.0, 0.72, 4.5, 28.0, 0.08, 0.0);
            addWarmTone(buf, 88.0, 110.0, 293.66, 290.0, 0.78, 4.5, 24.0, 0.08, 0.0);
            removeDcAndSoftNormalize(buf, 0.52f);
            break;

        case FaustAudio::Sound::Delete:
            // Soft muffled thud (~140ms)
            buf.assign(static_cast<std::size_t>(msToSamples(140.0)), 0.0f);
            addWarmTone(buf, 0.0, 136.0, 195.0, 72.0, 0.90, 2.5, 29.0, 0.08, 0.0);
            addFilteredNoise(buf, 0.0, 22.0, 0.20, 1.0, 95.0, 0.12, 0.05, 0.45);
            removeDcAndSoftNormalize(buf, 0.58f);
            break;
    }
    return buf;
}

inline void writeU16LE(char* dst, uint16_t v)
{
    dst[0] = static_cast<char>(v & 0xFFu);
    dst[1] = static_cast<char>((v >> 8) & 0xFFu);
}

inline void writeU32LE(char* dst, uint32_t v)
{
    dst[0] = static_cast<char>(v & 0xFFu);
    dst[1] = static_cast<char>((v >> 8) & 0xFFu);
    dst[2] = static_cast<char>((v >> 16) & 0xFFu);
    dst[3] = static_cast<char>((v >> 24) & 0xFFu);
}

QByteArray buildWav(const std::vector<float>& normalizedSamples, int volumePercent)
{
    const uint32_t sampleCount = static_cast<uint32_t>(normalizedSamples.size());
    const uint32_t dataBytes = sampleCount * static_cast<uint32_t>(sizeof(int16_t));
    const uint32_t byteRate = static_cast<uint32_t>(kSampleRate) * static_cast<uint32_t>(kNumChannels) * static_cast<uint32_t>(sizeof(int16_t));
    const uint16_t blockAlign = static_cast<uint16_t>(kNumChannels * static_cast<uint16_t>(sizeof(int16_t)));

    QByteArray wav(static_cast<qsizetype>(44u + dataBytes), '\0');
    char* out = wav.data();

    // RIFF header
    out[0] = 'R';
    out[1] = 'I';
    out[2] = 'F';
    out[3] = 'F';
    writeU32LE(out + 4, 36u + dataBytes);
    out[8] = 'W';
    out[9] = 'A';
    out[10] = 'V';
    out[11] = 'E';

    // fmt chunk
    out[12] = 'f';
    out[13] = 'm';
    out[14] = 't';
    out[15] = ' ';
    writeU32LE(out + 16, 16u);
    writeU16LE(out + 20, 1u); // PCM
    writeU16LE(out + 22, kNumChannels);
    writeU32LE(out + 24, static_cast<uint32_t>(kSampleRate));
    writeU32LE(out + 28, byteRate);
    writeU16LE(out + 32, blockAlign);
    writeU16LE(out + 34, kBitsPerSample);

    // data chunk
    out[36] = 'd';
    out[37] = 'a';
    out[38] = 't';
    out[39] = 'a';
    writeU32LE(out + 40, dataBytes);

    const float gain = static_cast<float>(std::clamp(volumePercent, 0, 100)) / 100.0f;
    char* pcm = out + 44;
    for (uint32_t i = 0; i < sampleCount; ++i) {
        const float s = std::clamp(normalizedSamples[i] * gain, -1.0f, 1.0f);
        const int16_t sample = static_cast<int16_t>(std::lround(s * 32767.0f));
        writeU16LE(pcm + (i * 2u), static_cast<uint16_t>(sample));
    }

    return wav;
}

struct AudioState {
    QMutex mutex;
    QElapsedTimer clock;
    std::array<std::vector<float>, kSoundCount> baseSamples;
    std::array<QByteArray, kSoundCount> wavCache;
    std::array<int, kSoundCount> cachedVolumes;
    std::array<qint64, kSoundCount> lastPlayMs;

    QByteArray activeWav;
    struct PlaybackStopper {
        ~PlaybackStopper() { PlaySoundW(nullptr, nullptr, 0); }
    } stopper;

    AudioState()
    {
        cachedVolumes.fill(-1);
        lastPlayMs.fill(-1);
    }
};

AudioState& audioState()
{
    static AudioState state;
    return state;
}

} // namespace
#endif // Q_OS_WIN

namespace FaustAudio {

bool isEnabled()
{
    if (auto* app = APPLICATION_DYN) {
        if (auto* settings = app->settings()) {
            const QVariant val = settings->get("UiSoundsEnabled");
            if (val.isValid()) {
                return val.toBool();
            }
        }
    }
    return true;
}

void setEnabled(bool enabled)
{
    if (auto* app = APPLICATION_DYN) {
        if (auto* settings = app->settings()) {
            settings->set("UiSoundsEnabled", enabled);
        }
    }
}

int volume()
{
    if (auto* app = APPLICATION_DYN) {
        if (auto* settings = app->settings()) {
            const QVariant val = settings->get("UiSoundVolume");
            if (val.isValid()) {
                return std::clamp(val.toInt(), 0, 100);
            }
        }
    }
    return 45;
}

void setVolume(int vol)
{
    const int clamped = std::clamp(vol, 0, 100);
    if (auto* app = APPLICATION_DYN) {
        if (auto* settings = app->settings()) {
            settings->set("UiSoundVolume", clamped);
        }
    }
}

void play(Sound sound)
{
    if (!isEnabled()) {
        return;
    }
    const int vol = volume();
    if (vol <= 0) {
        return;
    }

#ifdef Q_OS_WIN
    const std::size_t idx = soundIndex(sound);
    if (idx >= kSoundCount) {
        return;
    }

    AudioState& state = audioState();
    QMutexLocker locker(&state.mutex);

    if (!state.clock.isValid()) {
        state.clock.start();
    }
    const qint64 nowMs = state.clock.elapsed();
    if (state.lastPlayMs[idx] >= 0 && (nowMs - state.lastPlayMs[idx]) < kRateLimitMs) {
        return;
    }
    state.lastPlayMs[idx] = nowMs;

    if (state.baseSamples[idx].empty()) {
        state.baseSamples[idx] = synthesize(sound);
    }
    if (state.cachedVolumes[idx] != vol || state.wavCache[idx].isEmpty()) {
        state.wavCache[idx] = buildWav(state.baseSamples[idx], vol);
        state.cachedVolumes[idx] = vol;
    }

    PlaySoundW(nullptr, nullptr, 0);
    state.activeWav = state.wavCache[idx];
    PlaySoundW(reinterpret_cast<LPCWSTR>(state.activeWav.constData()),
               nullptr,
               SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
#else
    Q_UNUSED(sound);
#endif
}

} // namespace FaustAudio
