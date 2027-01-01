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

#include <QCoreApplication>
#include <QDateTime>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QVariant>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <mutex>
#include <numbers>
#include <thread>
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
#endif

namespace {

constexpr int kSampleRate = 48000;
constexpr int kChannels = 2;
constexpr int kBufferFrames = 512;  // ~10.67 ms per buffer
constexpr int kBufferCount = 4;
constexpr int kMaxVoices = 16;
constexpr int kIdleCloseFrames = kSampleRate * 12 / 10;  // close device after 1.2s silence
constexpr qint64 kRateLimitMs = 18;
constexpr double kTwoPi = 2.0 * std::numbers::pi_v<double>;
constexpr double kPi = std::numbers::pi_v<double>;
constexpr int kMaxCustomDurationSamples = kSampleRate * 8;  // safety cap: 8 seconds

using StereoBuffer = std::vector<float>;  // interleaved L, R, L, R...

enum class PackKind {
    MatteGlass,
    SoftWood,
    Crystal,
    WarmSynth,
    Mechanical,
    RetroSoft
};

PackKind parsePack(const QString& id)
{
    if (id == QLatin1String("soft_wood")) {
        return PackKind::SoftWood;
    }
    if (id == QLatin1String("crystal")) {
        return PackKind::Crystal;
    }
    if (id == QLatin1String("warm_synth")) {
        return PackKind::WarmSynth;
    }
    if (id == QLatin1String("mechanical")) {
        return PackKind::Mechanical;
    }
    if (id == QLatin1String("retro_soft")) {
        return PackKind::RetroSoft;
    }
    return PackKind::MatteGlass;
}

inline int soundIdx(FaustAudio::Sound s)
{
    return std::clamp(static_cast<int>(s), 0, FaustAudio::kSoundCount - 1);
}

inline QString eventKey(FaustAudio::Sound s)
{
    const auto& list = FaustAudio::events();
    const int idx = soundIdx(s);
    return idx < list.size() ? list[idx].key : QStringLiteral("Click");
}

inline bool eventDefaultEnabled(FaustAudio::Sound s)
{
    const auto& list = FaustAudio::events();
    const int idx = soundIdx(s);
    return idx < list.size() ? list[idx].defaultEnabled : true;
}

inline int msToFrames(double ms)
{
    return std::max(1, static_cast<int>(std::lround(ms * static_cast<double>(kSampleRate) / 1000.0)));
}

inline double smoothEnv(double t, double dur, double attackSec, double decayRate)
{
    if (t < 0.0 || t >= dur) {
        return 0.0;
    }
    double a = 1.0;
    if (attackSec > 0.0 && t < attackSec) {
        a = 0.5 * (1.0 - std::cos(kPi * (t / attackSec)));
    }
    const double d = std::exp(-decayRate * std::max(0.0, t - attackSec));
    const double tailSec = std::min(0.018, dur * 0.30);
    double tail = 1.0;
    if (tailSec > 0.0 && t > dur - tailSec) {
        const double rem = std::clamp((dur - t) / tailSec, 0.0, 1.0);
        tail = 0.5 * (1.0 - std::cos(kPi * rem));
    }
    return a * d * tail;
}

struct Rng {
    uint32_t state = 0x9E3779B9u;
    explicit Rng(uint32_t seed = 0x9E3779B9u) : state(seed) {}
    double next()
    {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return (static_cast<double>(state) / 2147483647.5) - 1.0;
    }
};

struct Biquad {
    double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
    double z1 = 0.0, z2 = 0.0;

    void setLowpass(double freqHz, double q = 0.707)
    {
        const double f = std::clamp(freqHz, 30.0, kSampleRate * 0.45);
        const double w0 = kTwoPi * f / kSampleRate;
        const double cw = std::cos(w0);
        const double alpha = std::sin(w0) / (2.0 * q);
        const double a0 = 1.0 + alpha;
        b0 = ((1.0 - cw) * 0.5) / a0;
        b1 = (1.0 - cw) / a0;
        b2 = b0;
        a1 = (-2.0 * cw) / a0;
        a2 = (1.0 - alpha) / a0;
    }

    void setBandpass(double freqHz, double q = 1.4)
    {
        const double f = std::clamp(freqHz, 40.0, kSampleRate * 0.45);
        const double w0 = kTwoPi * f / kSampleRate;
        const double cw = std::cos(w0);
        const double alpha = std::sin(w0) / (2.0 * q);
        const double a0 = 1.0 + alpha;
        b0 = alpha / a0;
        b1 = 0.0;
        b2 = -alpha / a0;
        a1 = (-2.0 * cw) / a0;
        a2 = (1.0 - alpha) / a0;
    }

    inline double process(double x)
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
};

inline void addStereoSample(StereoBuffer& buf, int frame, double l, double r)
{
    const std::size_t idx = static_cast<std::size_t>(frame) * 2u;
    if (idx + 1u < buf.size()) {
        buf[idx] += static_cast<float>(l);
        buf[idx + 1u] += static_cast<float>(r);
    }
}

inline void panGains(double pan, double& gl, double& gr)
{
    const double angle = (std::clamp(pan, -1.0, 1.0) + 1.0) * (kPi * 0.25);
    gl = std::cos(angle);
    gr = std::sin(angle);
}

// Layered modal/harmonic voice with optional pitch sweep, detuned stereo pair, and soft overtone decay.
void addModalTone(StereoBuffer& buf,
                  double startMs,
                  double durMs,
                  double fStart,
                  double fEnd,
                  double gain,
                  double attackMs,
                  double decayRate,
                  double pan = 0.0,
                  double overtoneRatio = 2.0,
                  double overtoneGain = 0.14,
                  double overtoneDecayMul = 2.4,
                  double detuneCents = 0.0,
                  bool triangleCore = false)
{
    const int totalFrames = static_cast<int>(buf.size() / 2u);
    const int sFrame = std::max(0, static_cast<int>(std::lround(startMs * kSampleRate / 1000.0)));
    const int eFrame = std::min(totalFrames, sFrame + msToFrames(durMs));
    const double durSec = durMs / 1000.0;
    const double atkSec = attackMs / 1000.0;
    const double dt = 1.0 / kSampleRate;
    const double detMul = std::pow(2.0, detuneCents / 1200.0);

    double gl = 0.707, gr = 0.707;
    panGains(pan, gl, gr);

    double phL = 0.0, phR = 0.0;
    double phO = 0.0;
    auto wave = [triangleCore](double ph) {
        if (!triangleCore) {
            return std::sin(ph);
        }
        // Softly rounded triangle wave (less harsh than pure piecewise triangle)
        const double tri = (2.0 / kPi) * std::asin(std::sin(ph));
        return 0.65 * std::sin(ph) + 0.35 * tri;
    };

    for (int i = sFrame; i < eFrame; ++i) {
        const double t = static_cast<double>(i - sFrame) * dt;
        const double u = std::clamp(t / durSec, 0.0, 1.0);
        // Smooth exponential-feeling pitch glide
        const double glide = 1.0 - std::pow(1.0 - u, 2.2);
        const double f = fStart + (fEnd - fStart) * glide;

        phL += kTwoPi * (f / detMul) * dt;
        phR += kTwoPi * (f * detMul) * dt;
        phO += kTwoPi * (f * overtoneRatio) * dt;

        const double env = smoothEnv(t, durSec, atkSec, decayRate);
        const double oEnv = overtoneGain * std::exp(-decayRate * overtoneDecayMul * t);
        const double ov = oEnv * std::sin(phO);

        const double sigL = (wave(phL) + ov) * env * gain * gl;
        const double sigR = (wave(phR) + ov) * env * gain * gr;
        addStereoSample(buf, i, sigL, sigR);
    }
}

void addSoftPulse(StereoBuffer& buf,
                  double startMs,
                  double durMs,
                  double freq,
                  double gain,
                  double attackMs,
                  double decayRate,
                  double lpHz,
                  double pan = 0.0)
{
    const int totalFrames = static_cast<int>(buf.size() / 2u);
    const int sFrame = std::max(0, static_cast<int>(std::lround(startMs * kSampleRate / 1000.0)));
    const int eFrame = std::min(totalFrames, sFrame + msToFrames(durMs));
    const double durSec = durMs / 1000.0;
    const double atkSec = attackMs / 1000.0;
    const double dt = 1.0 / kSampleRate;

    Biquad lp;
    lp.setLowpass(lpHz, 0.85);
    double gl = 0.707, gr = 0.707;
    panGains(pan, gl, gr);

    double ph = 0.0;
    for (int i = sFrame; i < eFrame; ++i) {
        const double t = static_cast<double>(i - sFrame) * dt;
        ph += kTwoPi * freq * dt;
        // Softened square (band-limited 1st+3rd+5th harmonics)
        const double raw = std::sin(ph) + 0.28 * std::sin(ph * 3.0) + 0.12 * std::sin(ph * 5.0);
        const double filtered = lp.process(raw);
        const double env = smoothEnv(t, durSec, atkSec, decayRate);
        const double s = filtered * env * gain;
        addStereoSample(buf, i, s * gl, s * gr);
    }
}

void addTransientNoise(StereoBuffer& buf,
                       double startMs,
                       double durMs,
                       double centerHz,
                       double q,
                       double gain,
                       double attackMs,
                       double decayRate,
                       double pan = 0.0,
                       uint32_t seed = 0x5A3C9E21u)
{
    const int totalFrames = static_cast<int>(buf.size() / 2u);
    const int sFrame = std::max(0, static_cast<int>(std::lround(startMs * kSampleRate / 1000.0)));
    const int eFrame = std::min(totalFrames, sFrame + msToFrames(durMs));
    const double durSec = durMs / 1000.0;
    const double atkSec = attackMs / 1000.0;
    const double dt = 1.0 / kSampleRate;

    Rng rng(seed);
    Biquad bpL, bpR;
    bpL.setBandpass(centerHz * 0.96, q);
    bpR.setBandpass(centerHz * 1.04, q);
    double gl = 0.707, gr = 0.707;
    panGains(pan, gl, gr);

    for (int i = sFrame; i < eFrame; ++i) {
        const double t = static_cast<double>(i - sFrame) * dt;
        const double n = rng.next();
        const double env = smoothEnv(t, durSec, atkSec, decayRate);
        addStereoSample(buf, i, bpL.process(n) * env * gain * gl, bpR.process(n) * env * gain * gr);
    }
}

void normalizeStereo(StereoBuffer& buf, float targetPeak)
{
    if (buf.empty()) {
        return;
    }
    double sumL = 0.0, sumR = 0.0;
    const std::size_t frames = buf.size() / 2u;
    for (std::size_t i = 0; i < frames; ++i) {
        sumL += buf[i * 2u];
        sumR += buf[i * 2u + 1u];
    }
    const float mL = static_cast<float>(sumL / static_cast<double>(frames));
    const float mR = static_cast<float>(sumR / static_cast<double>(frames));
    float peak = 0.0f;
    for (std::size_t i = 0; i < frames; ++i) {
        buf[i * 2u] -= mL;
        buf[i * 2u + 1u] -= mR;
        peak = std::max({ peak, std::abs(buf[i * 2u]), std::abs(buf[i * 2u + 1u]) });
    }
    if (peak > 1e-5f) {
        const float sc = targetPeak / peak;
        for (float& s : buf) {
            s *= sc;
        }
    }
    // Micro fade-in/out to prevent clicks on any boundary
    const std::size_t fadeIn = std::min<std::size_t>(frames, static_cast<std::size_t>(msToFrames(1.5)));
    const std::size_t fadeOut = std::min<std::size_t>(frames, static_cast<std::size_t>(msToFrames(4.0)));
    for (std::size_t i = 0; i < fadeIn; ++i) {
        const float w = 0.5f * (1.0f - std::cos(static_cast<float>(kPi) * static_cast<float>(i) / static_cast<float>(fadeIn)));
        buf[i * 2u] *= w;
        buf[i * 2u + 1u] *= w;
    }
    for (std::size_t i = 0; i < fadeOut; ++i) {
        const float w = 0.5f * (1.0f - std::cos(static_cast<float>(kPi) * static_cast<float>(i) / static_cast<float>(fadeOut)));
        const std::size_t pos = frames - 1u - i;
        buf[pos * 2u] *= w;
        buf[pos * 2u + 1u] *= w;
    }
}

StereoBuffer synthesizePackSound(PackKind pack, FaustAudio::Sound sound)
{
    StereoBuffer buf;
    const auto alloc = [&buf](double ms) {
        buf.assign(static_cast<std::size_t>(msToFrames(ms)) * 2u, 0.0f);
    };

    switch (pack) {
        case PackKind::MatteGlass:
            switch (sound) {
                case FaustAudio::Sound::Click:
                    alloc(52.0);
                    addModalTone(buf, 0, 48, 520, 310, 0.75, 1.8, 72, 0.0, 2.4, 0.10, 3.2, 4.0);
                    addTransientNoise(buf, 0, 12, 2600, 1.8, 0.18, 0.6, 200, 0.0, 0x1111u);
                    normalizeStereo(buf, 0.48f);
                    break;
                case FaustAudio::Sound::Toggle:
                    alloc(95.0);
                    addModalTone(buf, 0, 48, 493.88, 493.88, 0.55, 2.0, 56, -0.15, 2.0, 0.10, 2.8, 3.0);
                    addModalTone(buf, 34, 60, 739.99, 739.99, 0.72, 2.2, 46, 0.15, 2.0, 0.12, 2.8, 3.5);
                    normalizeStereo(buf, 0.46f);
                    break;
                case FaustAudio::Sound::TabSwitch:
                    alloc(90.0);
                    addTransientNoise(buf, 0, 65, 1450, 1.1, 0.24, 9.0, 38, 0.0, 0x2222u);
                    addModalTone(buf, 4, 62, 340, 470, 0.36, 4.0, 42, 0.0, 2.0, 0.08, 3.0, 5.0);
                    normalizeStereo(buf, 0.42f);
                    break;
                case FaustAudio::Sound::ThemeSwitch:
                    alloc(340.0);
                    addModalTone(buf, 0, 270, 523.25, 523.25, 0.62, 4.0, 10.5, -0.22, 2.01, 0.12, 2.2, 4.5);
                    addModalTone(buf, 58, 280, 783.99, 783.99, 0.56, 5.0, 10.0, 0.22, 2.02, 0.10, 2.4, 5.0);
                    addModalTone(buf, 110, 220, 1046.50, 1046.50, 0.22, 8.0, 12.0, 0.0, 2.0, 0.05, 3.0, 6.0);
                    normalizeStereo(buf, 0.52f);
                    break;
                case FaustAudio::Sound::Launch:
                    alloc(580.0);
                    addModalTone(buf, 0, 540, 392.00, 392.00, 0.52, 6.0, 5.8, -0.28, 2.0, 0.14, 2.1, 5.0);
                    addModalTone(buf, 64, 500, 493.88, 493.88, 0.48, 6.5, 6.0, 0.08, 2.0, 0.12, 2.3, 5.5);
                    addModalTone(buf, 128, 440, 587.33, 587.33, 0.52, 7.0, 6.4, 0.28, 2.0, 0.12, 2.4, 6.0);
                    addModalTone(buf, 184, 390, 783.99, 783.99, 0.34, 9.0, 7.4, -0.10, 2.01, 0.08, 2.8, 6.5);
                    normalizeStereo(buf, 0.58f);
                    break;
                case FaustAudio::Sound::Success:
                    alloc(280.0);
                    addModalTone(buf, 0, 240, 587.33, 587.33, 0.58, 3.0, 14.0, -0.16, 2.0, 0.10, 2.8, 4.0);
                    addModalTone(buf, 54, 224, 880.00, 880.00, 0.62, 3.5, 13.0, 0.16, 2.0, 0.08, 2.8, 4.5);
                    normalizeStereo(buf, 0.50f);
                    break;
                case FaustAudio::Sound::Warning:
                    alloc(290.0);
                    addModalTone(buf, 0, 125, 311.13, 307.0, 0.68, 5.5, 22.0, -0.12, 2.0, 0.07, 3.0, 2.5);
                    addModalTone(buf, 118, 170, 261.63, 257.0, 0.72, 5.5, 17.0, 0.12, 2.0, 0.07, 3.0, 2.5);
                    normalizeStereo(buf, 0.50f);
                    break;
                case FaustAudio::Sound::Delete:
                    alloc(195.0);
                    addModalTone(buf, 0, 185, 210, 74, 0.85, 3.0, 22.0, 0.0, 1.85, 0.06, 4.0, 1.5);
                    addTransientNoise(buf, 0, 34, 620, 1.2, 0.22, 1.5, 78, 0.0, 0x3333u);
                    normalizeStereo(buf, 0.54f);
                    break;
            }
            break;

        case PackKind::SoftWood:
            switch (sound) {
                case FaustAudio::Sound::Click:
                    alloc(65.0);
                    addModalTone(buf, 0, 62, 410, 290, 0.80, 1.2, 56, 0.0, 3.92, 0.26, 4.8, 0.0);
                    addTransientNoise(buf, 0, 10, 1650, 2.2, 0.24, 0.5, 210, 0.0, 0x4441u);
                    normalizeStereo(buf, 0.54f);
                    break;
                case FaustAudio::Sound::Toggle:
                    alloc(110.0);
                    addModalTone(buf, 0, 56, 440, 420, 0.60, 1.2, 50, -0.18, 3.92, 0.22, 4.6, 0.0);
                    addModalTone(buf, 40, 68, 587.33, 565, 0.72, 1.2, 42, 0.18, 3.92, 0.22, 4.6, 0.0);
                    normalizeStereo(buf, 0.52f);
                    break;
                case FaustAudio::Sound::TabSwitch:
                    alloc(80.0);
                    addModalTone(buf, 0, 70, 330, 360, 0.58, 1.8, 44, -0.05, 3.92, 0.18, 5.0, 0.0);
                    addTransientNoise(buf, 0, 18, 980, 1.6, 0.18, 1.2, 95, 0.05, 0x4442u);
                    normalizeStereo(buf, 0.46f);
                    break;
                case FaustAudio::Sound::ThemeSwitch:
                    alloc(340.0);
                    addModalTone(buf, 0, 260, 392.00, 392.00, 0.68, 1.8, 11.5, -0.22, 3.92, 0.26, 4.5, 1.5);
                    addModalTone(buf, 68, 270, 523.25, 523.25, 0.64, 1.8, 11.0, 0.22, 3.92, 0.26, 4.5, 1.5);
                    addModalTone(buf, 136, 200, 659.25, 659.25, 0.46, 2.0, 12.5, 0.0, 3.92, 0.20, 4.8, 1.5);
                    normalizeStereo(buf, 0.56f);
                    break;
                case FaustAudio::Sound::Launch:
                    alloc(560.0);
                    addModalTone(buf, 0, 500, 261.63, 261.63, 0.62, 2.0, 6.2, -0.26, 3.92, 0.24, 4.6, 2.0);
                    addModalTone(buf, 65, 480, 329.63, 329.63, 0.58, 2.0, 6.6, 0.0, 3.92, 0.24, 4.6, 2.0);
                    addModalTone(buf, 130, 420, 392.00, 392.00, 0.62, 2.0, 6.8, 0.26, 3.92, 0.22, 4.6, 2.0);
                    addModalTone(buf, 195, 360, 523.25, 523.25, 0.44, 2.5, 7.6, -0.08, 3.92, 0.18, 4.8, 2.0);
                    normalizeStereo(buf, 0.60f);
                    break;
                case FaustAudio::Sound::Success:
                    alloc(280.0);
                    addModalTone(buf, 0, 220, 523.25, 523.25, 0.66, 1.5, 14.0, -0.14, 3.92, 0.24, 4.8, 0.0);
                    addModalTone(buf, 60, 218, 659.25, 659.25, 0.68, 1.5, 12.5, 0.14, 3.92, 0.24, 4.8, 0.0);
                    normalizeStereo(buf, 0.54f);
                    break;
                case FaustAudio::Sound::Warning:
                    alloc(280.0);
                    addModalTone(buf, 0, 120, 293.66, 286.0, 0.72, 2.0, 20.0, -0.10, 3.92, 0.18, 5.2, 0.0);
                    addModalTone(buf, 115, 160, 220.00, 214.0, 0.76, 2.0, 16.0, 0.10, 3.92, 0.16, 5.2, 0.0);
                    normalizeStereo(buf, 0.54f);
                    break;
                case FaustAudio::Sound::Delete:
                    alloc(180.0);
                    addModalTone(buf, 0, 175, 175, 68, 0.88, 1.8, 24.0, 0.0, 2.8, 0.16, 5.0, 0.0);
                    addTransientNoise(buf, 0, 22, 480, 1.4, 0.25, 0.8, 120, 0.0, 0x4443u);
                    normalizeStereo(buf, 0.56f);
                    break;
            }
            break;

        case PackKind::Crystal:
            switch (sound) {
                case FaustAudio::Sound::Click:
                    alloc(85.0);
                    addModalTone(buf, 0, 82, 1320, 1260, 0.56, 1.2, 44, 0.0, 2.756, 0.24, 2.4, 6.0);
                    normalizeStereo(buf, 0.38f);
                    break;
                case FaustAudio::Sound::Toggle:
                    alloc(140.0);
                    addModalTone(buf, 0, 80, 987.77, 987.77, 0.48, 1.5, 36, -0.20, 2.756, 0.20, 2.4, 5.0);
                    addModalTone(buf, 42, 95, 1479.98, 1479.98, 0.56, 1.5, 30, 0.20, 2.756, 0.22, 2.4, 6.0);
                    normalizeStereo(buf, 0.40f);
                    break;
                case FaustAudio::Sound::TabSwitch:
                    alloc(130.0);
                    addTransientNoise(buf, 0, 58, 3600, 1.3, 0.16, 6.0, 48, 0.0, 0x5551u);
                    addModalTone(buf, 6, 110, 880, 1046.5, 0.36, 3.0, 28, 0.0, 2.756, 0.14, 2.8, 6.0);
                    normalizeStereo(buf, 0.38f);
                    break;
                case FaustAudio::Sound::ThemeSwitch:
                    alloc(480.0);
                    addModalTone(buf, 0, 420, 783.99, 783.99, 0.50, 2.5, 6.8, -0.28, 2.756, 0.22, 2.2, 6.5);
                    addModalTone(buf, 74, 400, 1174.66, 1174.66, 0.44, 2.5, 6.8, 0.28, 2.756, 0.20, 2.3, 7.0);
                    addModalTone(buf, 148, 320, 1567.98, 1567.98, 0.24, 3.0, 7.8, 0.0, 2.0, 0.10, 2.8, 8.0);
                    normalizeStereo(buf, 0.46f);
                    break;
                case FaustAudio::Sound::Launch:
                    alloc(720.0);
                    addModalTone(buf, 0, 680, 587.33, 587.33, 0.48, 3.5, 4.4, -0.32, 2.756, 0.22, 2.2, 6.0);
                    addModalTone(buf, 72, 620, 880.00, 880.00, 0.44, 3.5, 4.6, 0.10, 2.756, 0.20, 2.3, 6.5);
                    addModalTone(buf, 145, 560, 1174.66, 1174.66, 0.42, 4.0, 5.0, 0.32, 2.756, 0.18, 2.4, 7.0);
                    addModalTone(buf, 220, 490, 1760.00, 1760.00, 0.20, 5.0, 6.0, -0.15, 2.0, 0.08, 3.0, 8.0);
                    normalizeStereo(buf, 0.50f);
                    break;
                case FaustAudio::Sound::Success:
                    alloc(360.0);
                    addModalTone(buf, 0, 300, 1046.50, 1046.50, 0.48, 2.0, 9.8, -0.20, 2.756, 0.18, 2.4, 5.5);
                    addModalTone(buf, 62, 290, 1567.98, 1567.98, 0.46, 2.0, 9.2, 0.20, 2.756, 0.16, 2.5, 6.0);
                    normalizeStereo(buf, 0.44f);
                    break;
                case FaustAudio::Sound::Warning:
                    alloc(320.0);
                    addModalTone(buf, 0, 155, 587.33, 578.0, 0.52, 4.0, 16.0, -0.15, 2.756, 0.18, 3.0, 4.0);
                    addModalTone(buf, 130, 185, 493.88, 485.0, 0.56, 4.0, 13.0, 0.15, 2.756, 0.16, 3.0, 4.0);
                    normalizeStereo(buf, 0.44f);
                    break;
                case FaustAudio::Sound::Delete:
                    alloc(220.0);
                    addModalTone(buf, 0, 200, 420, 110, 0.68, 2.5, 19.0, 0.0, 2.756, 0.14, 4.2, 3.0);
                    addTransientNoise(buf, 0, 42, 1800, 1.5, 0.18, 1.5, 68, 0.0, 0x5552u);
                    normalizeStereo(buf, 0.48f);
                    break;
            }
            break;

        case PackKind::WarmSynth:
            switch (sound) {
                case FaustAudio::Sound::Click:
                    alloc(72.0);
                    addModalTone(buf, 0, 68, 320, 190, 0.78, 3.5, 48, 0.0, 2.0, 0.12, 2.6, 8.0, true);
                    normalizeStereo(buf, 0.46f);
                    break;
                case FaustAudio::Sound::Toggle:
                    alloc(120.0);
                    addModalTone(buf, 0, 62, 392, 415, 0.56, 4.0, 42, -0.18, 2.0, 0.14, 2.2, 8.0, true);
                    addModalTone(buf, 44, 74, 523.25, 540, 0.68, 4.0, 36, 0.18, 2.0, 0.14, 2.2, 8.0, true);
                    normalizeStereo(buf, 0.46f);
                    break;
                case FaustAudio::Sound::TabSwitch:
                    alloc(130.0);
                    addModalTone(buf, 0, 115, 220, 340, 0.50, 14.0, 26, 0.0, 2.0, 0.12, 2.0, 10.0, true);
                    addTransientNoise(buf, 0, 80, 900, 0.9, 0.18, 14.0, 30, 0.0, 0x6661u);
                    normalizeStereo(buf, 0.42f);
                    break;
                case FaustAudio::Sound::ThemeSwitch:
                    alloc(440.0);
                    addModalTone(buf, 0, 410, 261.63, 261.63, 0.48, 26.0, 6.2, -0.24, 2.0, 0.16, 1.8, 10.0, true);
                    addModalTone(buf, 42, 380, 392.00, 392.00, 0.46, 26.0, 6.4, 0.24, 2.0, 0.14, 1.8, 10.0, true);
                    addModalTone(buf, 90, 340, 493.88, 493.88, 0.34, 28.0, 7.0, 0.0, 2.0, 0.10, 2.0, 12.0, true);
                    normalizeStereo(buf, 0.50f);
                    break;
                case FaustAudio::Sound::Launch:
                    alloc(720.0);
                    addModalTone(buf, 0, 690, 196.00, 196.00, 0.50, 36.0, 4.0, -0.30, 2.0, 0.18, 1.6, 11.0, true);
                    addModalTone(buf, 60, 640, 246.94, 246.94, 0.42, 36.0, 4.2, 0.15, 2.0, 0.15, 1.8, 11.0, true);
                    addModalTone(buf, 120, 580, 293.66, 293.66, 0.46, 36.0, 4.4, 0.30, 2.0, 0.14, 1.8, 12.0, true);
                    addModalTone(buf, 180, 520, 392.00, 392.00, 0.36, 40.0, 4.8, -0.10, 2.0, 0.12, 2.0, 12.0, true);
                    normalizeStereo(buf, 0.56f);
                    break;
                case FaustAudio::Sound::Success:
                    alloc(340.0);
                    addModalTone(buf, 0, 280, 392.00, 392.00, 0.56, 12.0, 9.5, -0.16, 2.0, 0.14, 2.2, 9.0, true);
                    addModalTone(buf, 70, 260, 523.25, 523.25, 0.62, 12.0, 9.0, 0.16, 2.0, 0.14, 2.2, 9.0, true);
                    normalizeStereo(buf, 0.50f);
                    break;
                case FaustAudio::Sound::Warning:
                    alloc(320.0);
                    addModalTone(buf, 0, 150, 220, 205, 0.64, 14.0, 14.0, -0.12, 2.0, 0.12, 2.4, 7.0, true);
                    addModalTone(buf, 130, 180, 185, 172, 0.68, 14.0, 12.0, 0.12, 2.0, 0.12, 2.4, 7.0, true);
                    normalizeStereo(buf, 0.50f);
                    break;
                case FaustAudio::Sound::Delete:
                    alloc(240.0);
                    addModalTone(buf, 0, 230, 180, 58, 0.85, 6.0, 16.0, 0.0, 1.5, 0.10, 3.0, 4.0, true);
                    normalizeStereo(buf, 0.56f);
                    break;
            }
            break;

        case PackKind::Mechanical:
            switch (sound) {
                case FaustAudio::Sound::Click:
                    alloc(48.0);
                    // Lubed linear "thock"
                    addModalTone(buf, 0, 36, 185, 86, 0.85, 0.7, 98, 0.0, 2.1, 0.14, 3.0, 0.0);
                    addTransientNoise(buf, 0, 11, 2400, 1.8, 0.52, 0.4, 240, 0.0, 0x7771u);
                    addTransientNoise(buf, 4, 14, 920, 1.4, 0.36, 0.6, 160, 0.0, 0x7772u);
                    normalizeStereo(buf, 0.58f);
                    break;
                case FaustAudio::Sound::Toggle:
                    alloc(85.0);
                    addModalTone(buf, 0, 34, 195, 92, 0.72, 0.7, 98, -0.10, 2.0, 0.12, 3.0, 0.0);
                    addTransientNoise(buf, 0, 10, 2100, 1.9, 0.44, 0.4, 250, -0.10, 0x7773u);
                    addModalTone(buf, 36, 40, 260, 128, 0.80, 0.7, 88, 0.10, 2.0, 0.14, 3.0, 0.0);
                    addTransientNoise(buf, 36, 12, 3100, 2.0, 0.48, 0.4, 230, 0.10, 0x7774u);
                    normalizeStereo(buf, 0.56f);
                    break;
                case FaustAudio::Sound::TabSwitch:
                    alloc(58.0);
                    addModalTone(buf, 0, 32, 165, 88, 0.68, 0.8, 95, 0.0, 2.0, 0.10, 3.0, 0.0);
                    addTransientNoise(buf, 0, 22, 1300, 1.5, 0.34, 1.0, 120, 0.0, 0x7775u);
                    normalizeStereo(buf, 0.48f);
                    break;
                case FaustAudio::Sound::ThemeSwitch:
                    alloc(240.0);
                    addModalTone(buf, 0, 42, 190, 95, 0.66, 0.8, 86, -0.15, 2.0, 0.10, 3.0, 0.0);
                    addTransientNoise(buf, 0, 10, 2500, 2.0, 0.40, 0.4, 220, -0.15, 0x7776u);
                    addModalTone(buf, 42, 190, 523.25, 523.25, 0.56, 2.5, 16.0, 0.15, 2.0, 0.12, 2.8, 3.0);
                    normalizeStereo(buf, 0.52f);
                    break;
                case FaustAudio::Sound::Launch:
                    alloc(460.0);
                    addModalTone(buf, 0, 44, 175, 76, 0.88, 0.6, 80, 0.0, 2.0, 0.16, 3.0, 0.0);
                    addTransientNoise(buf, 0, 14, 2200, 1.7, 0.48, 0.4, 210, 0.0, 0x7777u);
                    addModalTone(buf, 48, 380, 329.63, 329.63, 0.52, 4.0, 7.5, -0.22, 2.0, 0.14, 2.2, 4.5);
                    addModalTone(buf, 104, 340, 493.88, 493.88, 0.48, 4.0, 7.8, 0.22, 2.0, 0.14, 2.2, 4.5);
                    addModalTone(buf, 160, 290, 659.25, 659.25, 0.36, 5.0, 8.8, 0.0, 2.0, 0.10, 2.4, 5.0);
                    normalizeStereo(buf, 0.60f);
                    break;
                case FaustAudio::Sound::Success:
                    alloc(210.0);
                    addModalTone(buf, 0, 36, 210, 110, 0.62, 0.7, 90, -0.10, 2.0, 0.10, 3.0, 0.0);
                    addTransientNoise(buf, 0, 10, 2800, 2.0, 0.36, 0.4, 240, -0.10, 0x7778u);
                    addModalTone(buf, 32, 170, 659.25, 659.25, 0.62, 2.0, 18.0, 0.10, 2.0, 0.12, 2.8, 2.5);
                    normalizeStereo(buf, 0.52f);
                    break;
                case FaustAudio::Sound::Warning:
                    alloc(240.0);
                    addModalTone(buf, 0, 65, 165, 105, 0.80, 1.0, 45, -0.10, 2.0, 0.14, 3.0, 0.0);
                    addTransientNoise(buf, 0, 12, 1400, 1.6, 0.35, 0.5, 190, -0.10, 0x7779u);
                    addModalTone(buf, 95, 110, 140, 88, 0.84, 1.0, 34, 0.10, 2.0, 0.14, 3.0, 0.0);
                    addTransientNoise(buf, 95, 14, 1100, 1.5, 0.35, 0.5, 170, 0.10, 0x777Au);
                    normalizeStereo(buf, 0.56f);
                    break;
                case FaustAudio::Sound::Delete:
                    alloc(160.0);
                    addModalTone(buf, 0, 130, 145, 52, 0.92, 0.8, 32, 0.0, 1.8, 0.12, 4.0, 0.0);
                    addTransientNoise(buf, 0, 28, 740, 1.2, 0.42, 0.6, 95, 0.0, 0x777Bu);
                    normalizeStereo(buf, 0.60f);
                    break;
            }
            break;

        case PackKind::RetroSoft:
            switch (sound) {
                case FaustAudio::Sound::Click:
                    alloc(48.0);
                    addSoftPulse(buf, 0, 44, 620, 0.72, 1.2, 68, 1900, 0.0);
                    normalizeStereo(buf, 0.42f);
                    break;
                case FaustAudio::Sound::Toggle:
                    alloc(105.0);
                    addSoftPulse(buf, 0, 44, 523.25, 0.60, 1.5, 56, 2100, -0.14);
                    addSoftPulse(buf, 42, 58, 783.99, 0.68, 1.5, 48, 2300, 0.14);
                    normalizeStereo(buf, 0.42f);
                    break;
                case FaustAudio::Sound::TabSwitch:
                    alloc(75.0);
                    addSoftPulse(buf, 0, 68, 440, 0.52, 2.0, 48, 1500, 0.0);
                    normalizeStereo(buf, 0.38f);
                    break;
                case FaustAudio::Sound::ThemeSwitch:
                    alloc(310.0);
                    addSoftPulse(buf, 0, 110, 523.25, 0.56, 2.5, 18, 2200, -0.20);
                    addSoftPulse(buf, 70, 110, 659.25, 0.54, 2.5, 18, 2400, 0.0);
                    addSoftPulse(buf, 140, 160, 783.99, 0.56, 2.5, 16, 2600, 0.20);
                    normalizeStereo(buf, 0.46f);
                    break;
                case FaustAudio::Sound::Launch:
                    alloc(500.0);
                    addSoftPulse(buf, 0, 130, 392.00, 0.55, 2.5, 13, 2100, -0.24);
                    addSoftPulse(buf, 80, 140, 523.25, 0.55, 2.5, 12, 2300, -0.05);
                    addSoftPulse(buf, 160, 160, 659.25, 0.56, 2.5, 11, 2500, 0.12);
                    addSoftPulse(buf, 240, 250, 783.99, 0.58, 3.0, 8.5, 2700, 0.24);
                    normalizeStereo(buf, 0.50f);
                    break;
                case FaustAudio::Sound::Success:
                    alloc(240.0);
                    addSoftPulse(buf, 0, 95, 659.25, 0.58, 2.0, 20, 2400, -0.14);
                    addSoftPulse(buf, 75, 155, 987.77, 0.62, 2.0, 15, 2600, 0.14);
                    normalizeStereo(buf, 0.44f);
                    break;
                case FaustAudio::Sound::Warning:
                    alloc(270.0);
                    addSoftPulse(buf, 0, 110, 329.63, 0.64, 3.0, 20, 1400, -0.10);
                    addSoftPulse(buf, 115, 145, 246.94, 0.68, 3.0, 16, 1250, 0.10);
                    normalizeStereo(buf, 0.46f);
                    break;
                case FaustAudio::Sound::Delete:
                    alloc(190.0);
                    addSoftPulse(buf, 0, 85, 220, 0.66, 2.0, 26, 1100, 0.0);
                    addSoftPulse(buf, 60, 120, 130.81, 0.72, 2.0, 22, 850, 0.0);
                    normalizeStereo(buf, 0.50f);
                    break;
            }
            break;
    }

    return buf;
}

inline uint16_t readU16LE(const char* p)
{
    return static_cast<uint16_t>(static_cast<uint8_t>(p[0])) | (static_cast<uint16_t>(static_cast<uint8_t>(p[1])) << 8);
}

inline uint32_t readU32LE(const char* p)
{
    return static_cast<uint32_t>(static_cast<uint8_t>(p[0])) | (static_cast<uint32_t>(static_cast<uint8_t>(p[1])) << 8)
           | (static_cast<uint32_t>(static_cast<uint8_t>(p[2])) << 16) | (static_cast<uint32_t>(static_cast<uint8_t>(p[3])) << 24);
}

StereoBuffer loadWavFile(const QString& path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        return {};
    }
    const QByteArray bytes = f.read(16 * 1024 * 1024);  // cap read at 16 MB
    if (bytes.size() < 44) {
        return {};
    }
    const char* d = bytes.constData();
    if (std::memcmp(d, "RIFF", 4) != 0 || std::memcmp(d + 8, "WAVE", 4) != 0) {
        return {};
    }

    uint16_t audioFmt = 0;
    uint16_t channels = 0;
    uint32_t srcRate = 0;
    uint16_t bits = 0;
    const char* dataPtr = nullptr;
    uint32_t dataSize = 0;

    std::size_t off = 12;
    const std::size_t total = static_cast<std::size_t>(bytes.size());
    while (off + 8 <= total) {
        const char* cid = d + off;
        const uint32_t csize = readU32LE(d + off + 4);
        off += 8;
        if (off + csize > total) {
            break;
        }
        if (std::memcmp(cid, "fmt ", 4) == 0 && csize >= 16) {
            audioFmt = readU16LE(d + off);
            channels = readU16LE(d + off + 2);
            srcRate = readU32LE(d + off + 4);
            bits = readU16LE(d + off + 14);
        } else if (std::memcmp(cid, "data", 4) == 0) {
            dataPtr = d + off;
            dataSize = csize;
            break;
        }
        off += csize + (csize & 1u);
    }

    if (!dataPtr || dataSize == 0 || channels == 0 || channels > 2 || srcRate < 4000 || srcRate > 192000) {
        return {};
    }
    if (!((audioFmt == 1 && (bits == 8 || bits == 16 || bits == 24 || bits == 32)) || (audioFmt == 3 && bits == 32))) {
        return {};
    }

    const std::size_t bytesPerSample = bits / 8u;
    const std::size_t frameSize = bytesPerSample * channels;
    const std::size_t srcFrames = std::min<std::size_t>(dataSize / frameSize, static_cast<std::size_t>(srcRate) * 8u);
    if (srcFrames == 0) {
        return {};
    }

    auto decodeSample = [audioFmt, bits](const char* p) -> float {
        if (audioFmt == 3 && bits == 32) {
            float v = 0.0f;
            std::memcpy(&v, p, sizeof(float));
            return std::clamp(std::isfinite(v) ? v : 0.0f, -1.0f, 1.0f);
        }
        if (bits == 8) {
            return (static_cast<float>(static_cast<uint8_t>(p[0])) - 128.0f) / 128.0f;
        }
        if (bits == 16) {
            const int16_t v = static_cast<int16_t>(readU16LE(p));
            return static_cast<float>(v) / 32768.0f;
        }
        if (bits == 24) {
            int32_t v = static_cast<int32_t>(static_cast<uint8_t>(p[0]))
                        | (static_cast<int32_t>(static_cast<uint8_t>(p[1])) << 8)
                        | (static_cast<int32_t>(static_cast<uint8_t>(p[2])) << 16);
            if (v & 0x800000) {
                v |= ~0xFFFFFF;
            }
            return static_cast<float>(v) / 8388608.0f;
        }
        const int32_t v = static_cast<int32_t>(readU32LE(p));
        return static_cast<float>(static_cast<double>(v) / 2147483648.0);
    };

    StereoBuffer src(srcFrames * 2u, 0.0f);
    for (std::size_t i = 0; i < srcFrames; ++i) {
        const char* fp = dataPtr + i * frameSize;
        const float l = decodeSample(fp);
        const float r = (channels == 2) ? decodeSample(fp + bytesPerSample) : l;
        src[i * 2u] = l;
        src[i * 2u + 1u] = r;
    }

    if (srcRate == static_cast<uint32_t>(kSampleRate)) {
        normalizeStereo(src, 0.62f);
        return src;
    }

    const double ratio = static_cast<double>(srcRate) / static_cast<double>(kSampleRate);
    const std::size_t dstFrames =
        std::min<std::size_t>(static_cast<std::size_t>(kMaxCustomDurationSamples),
                              std::max<std::size_t>(1u, static_cast<std::size_t>(std::lround(static_cast<double>(srcFrames) / ratio))));
    StereoBuffer dst(dstFrames * 2u, 0.0f);
    for (std::size_t i = 0; i < dstFrames; ++i) {
        const double pos = static_cast<double>(i) * ratio;
        const std::size_t i0 = std::min(srcFrames - 1u, static_cast<std::size_t>(pos));
        const std::size_t i1 = std::min(srcFrames - 1u, i0 + 1u);
        const float frac = static_cast<float>(pos - static_cast<double>(i0));
        dst[i * 2u] = src[i0 * 2u] + (src[i1 * 2u] - src[i0 * 2u]) * frac;
        dst[i * 2u + 1u] = src[i0 * 2u + 1u] + (src[i1 * 2u + 1u] - src[i0 * 2u + 1u]) * frac;
    }
    normalizeStereo(dst, 0.62f);
    return dst;
}

#ifdef Q_OS_WIN

struct Voice {
    std::shared_ptr<const StereoBuffer> buf;
    double pos = 0.0;
    double rate = 1.0;
    float gain = 1.0f;
    bool active = false;
};

struct CombDelay {
    std::vector<float> line;
    std::size_t idx = 0;
    float lp = 0.0f;

    explicit CombDelay(std::size_t len) : line(len, 0.0f) {}

    void clear()
    {
        std::fill(line.begin(), line.end(), 0.0f);
        idx = 0;
        lp = 0.0f;
    }

    inline float process(float x, float feedback, float damp)
    {
        const float y = line[idx];
        lp = y + damp * (lp - y);
        line[idx] = x + lp * feedback;
        if (++idx >= line.size()) {
            idx = 0;
        }
        return y;
    }
};

struct AllpassDelay {
    std::vector<float> line;
    std::size_t idx = 0;

    explicit AllpassDelay(std::size_t len) : line(len, 0.0f) {}

    void clear()
    {
        std::fill(line.begin(), line.end(), 0.0f);
        idx = 0;
    }

    inline float process(float x, float gain = 0.5f)
    {
        const float bufOut = line[idx];
        const float y = -x + bufOut;
        line[idx] = x + bufOut * gain;
        if (++idx >= line.size()) {
            idx = 0;
        }
        return y;
    }
};

struct CustomCacheEntry {
    QString path;
    qint64 mtimeMs = 0;
    std::shared_ptr<const StereoBuffer> buf;
};

struct Engine {
    std::mutex mtx;
    std::condition_variable cv;
    std::atomic<bool> stopRequested{ false };
    std::atomic<bool> hookInstalled{ false };
    bool threadStarted = false;
    std::thread worker;

    // Mixer parameters (updated from UI thread under mtx)
    std::atomic<float> masterGain{ 0.10f };
    std::atomic<float> warmthAlpha{ 0.45f };
    std::atomic<float> reverbWet{ 0.18f };

    // Voice queue / active list (protected by mtx)
    std::array<Voice, kMaxVoices> voices{};
    std::size_t nextVoiceSlot = 0;

    // Buffer cache (protected by mtx)
    PackKind cachedPack = PackKind::MatteGlass;
    std::array<std::shared_ptr<const StereoBuffer>, FaustAudio::kSoundCount> packCache{};
    std::array<CustomCacheEntry, FaustAudio::kSoundCount> customCache{};
    std::array<qint64, FaustAudio::kSoundCount> lastPlayMs{};
    QElapsedTimer clock;

    // Owned strictly by worker thread
    HWAVEOUT hWave = nullptr;
    HANDLE doneEvent = nullptr;
    std::array<WAVEHDR, kBufferCount> headers{};
    std::array<std::vector<int16_t>, kBufferCount> pcmBufs{};

    CombDelay combL1{ 1423 }, combL2{ 1699 };
    CombDelay combR1{ 1459 }, combR2{ 1741 };
    AllpassDelay apL{ 389 }, apR{ 419 };
    float lpL = 0.0f, lpR = 0.0f;

    Engine()
    {
        lastPlayMs.fill(-1);
        for (auto& b : pcmBufs) {
            b.assign(static_cast<std::size_t>(kBufferFrames * kChannels), 0);
        }
    }

    void resetDsp()
    {
        combL1.clear();
        combL2.clear();
        combR1.clear();
        combR2.clear();
        apL.clear();
        apR.clear();
        lpL = 0.0f;
        lpR = 0.0f;
    }

    bool openDevice()
    {
        if (hWave) {
            return true;
        }
        if (!doneEvent) {
            doneEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        }
        WAVEFORMATEX wf{};
        wf.wFormatTag = WAVE_FORMAT_PCM;
        wf.nChannels = kChannels;
        wf.nSamplesPerSec = kSampleRate;
        wf.wBitsPerSample = 16;
        wf.nBlockAlign = wf.nChannels * (wf.wBitsPerSample / 8);
        wf.nAvgBytesPerSec = wf.nSamplesPerSec * wf.nBlockAlign;

        if (waveOutOpen(&hWave, WAVE_MAPPER, &wf, reinterpret_cast<DWORD_PTR>(doneEvent), 0, CALLBACK_EVENT) != MMSYSERR_NOERROR) {
            hWave = nullptr;
            return false;
        }
        for (int i = 0; i < kBufferCount; ++i) {
            std::memset(&headers[i], 0, sizeof(WAVEHDR));
            headers[i].lpData = reinterpret_cast<LPSTR>(pcmBufs[i].data());
            headers[i].dwBufferLength = static_cast<DWORD>(pcmBufs[i].size() * sizeof(int16_t));
            headers[i].dwFlags = WHDR_DONE;
        }
        resetDsp();
        return true;
    }

    void closeDevice()
    {
        if (!hWave) {
            return;
        }
        waveOutReset(hWave);
        for (int i = 0; i < kBufferCount; ++i) {
            if (headers[i].dwFlags & WHDR_PREPARED) {
                waveOutUnprepareHeader(hWave, &headers[i], sizeof(WAVEHDR));
            }
        }
        waveOutClose(hWave);
        hWave = nullptr;
    }

    bool mixBlock(std::vector<int16_t>& out, bool& anyVoiceActive)
    {
        std::array<float, kBufferFrames> mixL{};
        std::array<float, kBufferFrames> mixR{};
        anyVoiceActive = false;

        {
            std::lock_guard<std::mutex> lock(mtx);
            for (Voice& v : voices) {
                if (!v.active || !v.buf || v.buf->empty()) {
                    continue;
                }
                const StereoBuffer& s = *v.buf;
                const std::size_t frames = s.size() / 2u;
                const float g = v.gain;
                const double r = v.rate;
                double pos = v.pos;
                bool stillOn = false;

                for (int i = 0; i < kBufferFrames; ++i) {
                    const std::size_t i0 = static_cast<std::size_t>(pos);
                    if (i0 + 1u >= frames) {
                        v.active = false;
                        break;
                    }
                    const float frac = static_cast<float>(pos - static_cast<double>(i0));
                    const float l0 = s[i0 * 2u];
                    const float r0 = s[i0 * 2u + 1u];
                    const float l1 = s[(i0 + 1u) * 2u];
                    const float r1 = s[(i0 + 1u) * 2u + 1u];
                    mixL[i] += (l0 + (l1 - l0) * frac) * g;
                    mixR[i] += (r0 + (r1 - r0) * frac) * g;
                    pos += r;
                    stillOn = true;
                }
                if (stillOn && v.active) {
                    v.pos = pos;
                    anyVoiceActive = true;
                }
            }
        }

        const float mg = masterGain.load(std::memory_order_relaxed);
        const float lpAlpha = warmthAlpha.load(std::memory_order_relaxed);
        const float wet = reverbWet.load(std::memory_order_relaxed);
        const float feedback = 0.56f + wet * 0.22f;
        const float damp = 0.34f;

        bool nonSilent = anyVoiceActive;
        for (int i = 0; i < kBufferFrames; ++i) {
            float l = mixL[i];
            float r = mixR[i];

            if (wet > 0.005f) {
                const float mono = (l + r) * 0.5f;
                const float rvL = apL.process((combL1.process(mono, feedback, damp) + combL2.process(mono, feedback, damp)) * 0.42f);
                const float rvR = apR.process((combR1.process(mono, feedback, damp) + combR2.process(mono, feedback, damp)) * 0.42f);
                l = l * (1.0f - wet * 0.25f) + rvL * wet * 0.72f;
                r = r * (1.0f - wet * 0.25f) + rvR * wet * 0.72f;
            }

            // Warmth 1-pole low-pass on stereo master bus
            lpL += lpAlpha * (l - lpL);
            lpR += lpAlpha * (r - lpR);

            // Soft tanh limiter + perceptual master volume
            const float outL = std::tanh(lpL * mg * 1.45f) * 0.94f;
            const float outR = std::tanh(lpR * mg * 1.45f) * 0.94f;
            if (std::abs(outL) > 0.00025f || std::abs(outR) > 0.00025f) {
                nonSilent = true;
            }
            out[static_cast<std::size_t>(i * 2)] = static_cast<int16_t>(std::lround(outL * 32767.0f));
            out[static_cast<std::size_t>(i * 2 + 1)] = static_cast<int16_t>(std::lround(outR * 32767.0f));
        }
        return nonSilent;
    }

    void workerLoop()
    {
        int silentFrames = 0;

        while (!stopRequested.load(std::memory_order_acquire)) {
            bool hasPending = false;
            {
                std::unique_lock<std::mutex> lock(mtx);
                if (!hWave) {
                    cv.wait(lock, [this] {
                        if (stopRequested.load(std::memory_order_acquire)) {
                            return true;
                        }
                        for (const Voice& v : voices) {
                            if (v.active) {
                                return true;
                            }
                        }
                        return false;
                    });
                    if (stopRequested.load(std::memory_order_acquire)) {
                        break;
                    }
                    hasPending = true;
                }
            }

            if (!hWave && hasPending) {
                if (!openDevice()) {
                    std::lock_guard<std::mutex> lock(mtx);
                    for (Voice& v : voices) {
                        v.active = false;
                    }
                    continue;
                }
                silentFrames = 0;
            }

            if (!hWave) {
                continue;
            }

            bool submittedAny = false;
            bool anyActive = false;
            for (int i = 0; i < kBufferCount; ++i) {
                WAVEHDR& hdr = headers[i];
                if (hdr.dwFlags & WHDR_DONE) {
                    if (hdr.dwFlags & WHDR_PREPARED) {
                        waveOutUnprepareHeader(hWave, &hdr, sizeof(WAVEHDR));
                    }
                    const bool nonSilent = mixBlock(pcmBufs[i], anyActive);
                    if (nonSilent || anyActive) {
                        silentFrames = 0;
                    } else {
                        silentFrames += kBufferFrames;
                    }
                    std::memset(&hdr, 0, sizeof(WAVEHDR));
                    hdr.lpData = reinterpret_cast<LPSTR>(pcmBufs[i].data());
                    hdr.dwBufferLength = static_cast<DWORD>(pcmBufs[i].size() * sizeof(int16_t));
                    if (waveOutPrepareHeader(hWave, &hdr, sizeof(WAVEHDR)) == MMSYSERR_NOERROR) {
                        waveOutWrite(hWave, &hdr, sizeof(WAVEHDR));
                        submittedAny = true;
                    }
                }
            }

            if (silentFrames >= kIdleCloseFrames) {
                closeDevice();
                silentFrames = 0;
                continue;
            }

            if (!submittedAny && doneEvent) {
                WaitForSingleObject(doneEvent, 12);
            } else if (doneEvent) {
                WaitForSingleObject(doneEvent, 8);
            }
        }

        closeDevice();
        if (doneEvent) {
            CloseHandle(doneEvent);
            doneEvent = nullptr;
        }
    }

    void ensureStarted()
    {
        if (!hookInstalled.exchange(true)) {
            if (auto* app = QCoreApplication::instance()) {
                QObject::connect(app, &QCoreApplication::aboutToQuit, app, [] { FaustAudio::shutdown(); });
            }
        }
        if (!threadStarted) {
            stopRequested.store(false, std::memory_order_release);
            threadStarted = true;
            worker = std::thread([this] { workerLoop(); });
        }
    }

    void enqueue(const std::shared_ptr<const StereoBuffer>& buf, float voiceGain, double pitchRate)
    {
        if (!buf || buf->empty()) {
            return;
        }
        {
            std::lock_guard<std::mutex> lock(mtx);
            ensureStarted();
            // Pick first free slot or round-robin steal oldest slot
            std::size_t slot = kMaxVoices;
            for (std::size_t i = 0; i < kMaxVoices; ++i) {
                if (!voices[i].active) {
                    slot = i;
                    break;
                }
            }
            if (slot >= kMaxVoices) {
                slot = nextVoiceSlot;
                nextVoiceSlot = (nextVoiceSlot + 1u) % kMaxVoices;
            }
            Voice& v = voices[slot];
            v.buf = buf;
            v.pos = 0.0;
            v.rate = std::clamp(pitchRate, 0.25, 4.0);
            v.gain = std::clamp(voiceGain, 0.0f, 2.0f);
            v.active = true;
        }
        cv.notify_one();
    }

    void stopAll()
    {
        std::thread toJoin;
        {
            std::lock_guard<std::mutex> lock(mtx);
            stopRequested.store(true, std::memory_order_release);
            for (Voice& v : voices) {
                v.active = false;
            }
            if (threadStarted) {
                threadStarted = false;
                toJoin = std::move(worker);
            }
        }
        cv.notify_all();
        if (toJoin.joinable()) {
            toJoin.join();
        }
    }

    ~Engine()
    {
        // Signal stop without blocking under loader lock during process teardown.
        stopRequested.store(true, std::memory_order_release);
        cv.notify_all();
        if (worker.joinable()) {
            worker.detach();
        }
    }
};

Engine& engine()
{
    static Engine e;
    return e;
}

#endif  // Q_OS_WIN

QVariant getSetting(const QString& key)
{
    if (auto* app = APPLICATION_DYN) {
        if (auto* s = app->settings()) {
            return s->get(key);
        }
    }
    return {};
}

void setSetting(const QString& key, const QVariant& value)
{
    if (auto* app = APPLICATION_DYN) {
        if (auto* s = app->settings()) {
            s->set(key, value);
        }
    }
}

void triggerSound(FaustAudio::Sound sound, bool ignoreEventMute)
{
    if (!ignoreEventMute && !FaustAudio::isEnabled()) {
        return;
    }
    if (!ignoreEventMute && !FaustAudio::isEventEnabled(sound)) {
        return;
    }

    const int vol = FaustAudio::volume();
    const int evPct = FaustAudio::eventVolume(sound);
    if ((vol <= 0 && !ignoreEventMute) || evPct <= 0) {
        return;
    }

#ifdef Q_OS_WIN
    const int idx = soundIdx(sound);
    const PackKind pack = parsePack(FaustAudio::packId());
    const int pitch = FaustAudio::pitchSemitones();
    const int warmth = FaustAudio::warmth();
    const int reverb = FaustAudio::reverb();
    const QString customPath = FaustAudio::customSoundPath(sound);

    Engine& e = engine();

    // Perceptual volume curve: 35% feels like a calm whisper, 100% is full studio level
    const int effectiveVol = ignoreEventMute ? std::max(vol, 35) : vol;
    const float perceptual = std::pow(static_cast<float>(std::clamp(effectiveVol, 0, 100)) / 100.0f, 2.2f);
    e.masterGain.store(std::max(0.0f, perceptual * 1.15f), std::memory_order_relaxed);

    // Warmth 0..100 -> cutoff 950 Hz .. 18000 Hz (exponential)
    const double cutoffHz = 950.0 * std::pow(18000.0 / 950.0, static_cast<double>(std::clamp(warmth, 0, 100)) / 100.0);
    const float alpha = static_cast<float>(std::clamp(1.0 - std::exp(-kTwoPi * cutoffHz / kSampleRate), 0.05, 0.99));
    e.warmthAlpha.store(alpha, std::memory_order_relaxed);
    e.reverbWet.store(static_cast<float>(std::clamp(reverb, 0, 100)) / 100.0f, std::memory_order_relaxed);

    std::shared_ptr<const StereoBuffer> buf;
    {
        std::lock_guard<std::mutex> lock(e.mtx);
        if (!e.clock.isValid()) {
            e.clock.start();
        }
        const qint64 nowMs = e.clock.elapsed();
        if (!ignoreEventMute && e.lastPlayMs[idx] >= 0 && (nowMs - e.lastPlayMs[idx]) < kRateLimitMs) {
            return;
        }
        e.lastPlayMs[idx] = nowMs;

        if (!customPath.isEmpty()) {
            const QFileInfo fi(customPath);
            if (fi.exists()) {
                const qint64 mtime = fi.lastModified().toMSecsSinceEpoch();
                CustomCacheEntry& ce = e.customCache[idx];
                if (ce.path != customPath || ce.mtimeMs != mtime || !ce.buf) {
                    StereoBuffer loaded = loadWavFile(customPath);
                    if (!loaded.empty()) {
                        ce.path = customPath;
                        ce.mtimeMs = mtime;
                        ce.buf = std::make_shared<StereoBuffer>(std::move(loaded));
                    }
                }
                buf = ce.buf;
            }
        }

        if (!buf) {
            if (e.cachedPack != pack) {
                e.cachedPack = pack;
                e.packCache.fill(nullptr);
            }
            if (!e.packCache[idx]) {
                e.packCache[idx] = std::make_shared<StereoBuffer>(synthesizePackSound(pack, sound));
            }
            buf = e.packCache[idx];
        }
    }

    const double pitchRate = std::pow(2.0, static_cast<double>(std::clamp(pitch, -12, 12)) / 12.0);
    const float evGain = static_cast<float>(std::clamp(evPct, 0, 150)) / 100.0f;
    e.enqueue(buf, evGain, pitchRate);
#else
    Q_UNUSED(sound);
    Q_UNUSED(ignoreEventMute);
#endif
}

}  // namespace

namespace FaustAudio {

const QList<PackInfo>& packs()
{
    static const QList<PackInfo> list = {
        { QStringLiteral("matte_glass"), QStringLiteral("Matte Glass"), QStringLiteral("Warm frosted taps with soft stereo shimmer") },
        { QStringLiteral("soft_wood"), QStringLiteral("Soft Wood"), QStringLiteral("Tactile marimba and rosewood modal knocks") },
        { QStringLiteral("crystal"), QStringLiteral("Crystal"), QStringLiteral("Delicate airy bell harmonics and sparkle") },
        { QStringLiteral("warm_synth"), QStringLiteral("Warm Synth"), QStringLiteral("Lush analog-style rounded stereo swells") },
        { QStringLiteral("mechanical"), QStringLiteral("Mechanical"), QStringLiteral("Lubed custom keyboard thock and switch click") },
        { QStringLiteral("retro_soft"), QStringLiteral("Retro Soft"), QStringLiteral("Cozy softened chip tones with zero screech") },
    };
    return list;
}

const QList<EventInfo>& events()
{
    static const QList<EventInfo> list = {
        { Sound::Click, QStringLiteral("Click"), QStringLiteral("Button Click"), false },
        { Sound::Toggle, QStringLiteral("Toggle"), QStringLiteral("Toggle Switch"), true },
        { Sound::TabSwitch, QStringLiteral("TabSwitch"), QStringLiteral("Tab Switch"), false },
        { Sound::ThemeSwitch, QStringLiteral("ThemeSwitch"), QStringLiteral("Theme Switch"), true },
        { Sound::Launch, QStringLiteral("Launch"), QStringLiteral("Launch Game"), true },
        { Sound::Success, QStringLiteral("Success"), QStringLiteral("Success / Confirm"), true },
        { Sound::Warning, QStringLiteral("Warning"), QStringLiteral("Warning / Alert"), true },
        { Sound::Delete, QStringLiteral("Delete"), QStringLiteral("Delete / Trash"), true },
    };
    return list;
}

bool isEnabled()
{
    const QVariant v = getSetting(QStringLiteral("UiSoundsEnabled"));
    return v.isValid() ? v.toBool() : true;
}

void setEnabled(bool enabled)
{
    setSetting(QStringLiteral("UiSoundsEnabled"), enabled);
}

int volume()
{
    const QVariant v = getSetting(QStringLiteral("UiSoundVolume"));
    return v.isValid() ? std::clamp(v.toInt(), 0, 100) : 35;
}

void setVolume(int vol)
{
    setSetting(QStringLiteral("UiSoundVolume"), std::clamp(vol, 0, 100));
}

QString packId()
{
    const QVariant v = getSetting(QStringLiteral("UiSoundPack"));
    const QString s = v.isValid() ? v.toString().trimmed() : QString();
    return s.isEmpty() ? QStringLiteral("matte_glass") : s;
}

void setPackId(const QString& id)
{
    setSetting(QStringLiteral("UiSoundPack"), id.trimmed().isEmpty() ? QStringLiteral("matte_glass") : id.trimmed());
}

int pitchSemitones()
{
    const QVariant v = getSetting(QStringLiteral("UiSoundPitch"));
    return v.isValid() ? std::clamp(v.toInt(), -12, 12) : 0;
}

void setPitchSemitones(int semitones)
{
    setSetting(QStringLiteral("UiSoundPitch"), std::clamp(semitones, -12, 12));
}

int warmth()
{
    const QVariant v = getSetting(QStringLiteral("UiSoundWarmth"));
    return v.isValid() ? std::clamp(v.toInt(), 0, 100) : 60;
}

void setWarmth(int value)
{
    setSetting(QStringLiteral("UiSoundWarmth"), std::clamp(value, 0, 100));
}

int reverb()
{
    const QVariant v = getSetting(QStringLiteral("UiSoundReverb"));
    return v.isValid() ? std::clamp(v.toInt(), 0, 100) : 30;
}

void setReverb(int value)
{
    setSetting(QStringLiteral("UiSoundReverb"), std::clamp(value, 0, 100));
}

bool isEventEnabled(Sound sound)
{
    const QVariant v = getSetting(QStringLiteral("UiSoundEvent_%1").arg(eventKey(sound)));
    return v.isValid() ? v.toBool() : eventDefaultEnabled(sound);
}

void setEventEnabled(Sound sound, bool enabled)
{
    setSetting(QStringLiteral("UiSoundEvent_%1").arg(eventKey(sound)), enabled);
}

int eventVolume(Sound sound)
{
    const QVariant v = getSetting(QStringLiteral("UiSoundGain_%1").arg(eventKey(sound)));
    return v.isValid() ? std::clamp(v.toInt(), 0, 150) : 100;
}

void setEventVolume(Sound sound, int percent)
{
    setSetting(QStringLiteral("UiSoundGain_%1").arg(eventKey(sound)), std::clamp(percent, 0, 150));
}

QString customSoundPath(Sound sound)
{
    const QVariant v = getSetting(QStringLiteral("UiSoundCustom_%1").arg(eventKey(sound)));
    return v.isValid() ? v.toString().trimmed() : QString();
}

void setCustomSoundPath(Sound sound, const QString& path)
{
    setSetting(QStringLiteral("UiSoundCustom_%1").arg(eventKey(sound)), path.trimmed());
}

void resetDefaults()
{
    setEnabled(true);
    setVolume(35);
    setPackId(QStringLiteral("matte_glass"));
    setPitchSemitones(0);
    setWarmth(60);
    setReverb(30);
    for (const auto& ev : events()) {
        setEventEnabled(ev.sound, ev.defaultEnabled);
        setEventVolume(ev.sound, 100);
        setCustomSoundPath(ev.sound, QString());
    }
}

void play(Sound sound)
{
    triggerSound(sound, false);
}

void playPreview(Sound sound)
{
    triggerSound(sound, true);
}

void shutdown()
{
#ifdef Q_OS_WIN
    engine().stopAll();
#endif
}

}  // namespace FaustAudio
