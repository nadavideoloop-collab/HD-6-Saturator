#pragma once

#include <juce_dsp/juce_dsp.h>
#include <cmath>
#include <array>
#include <vector>

//==============================================================================
//  HD-6 Saturator – DSP building blocks
//
//  Drive chain (runs oversampled, in this order, left to right on the panel):
//      H DRIVE -> TAPE -> TRANS -> TUBE -> DISTORTION
//  then at the base rate:
//      AUTO GAIN -> DOUBLER -> EQ (LOW / MID / HIGH) -> OUTPUT -> LIMITING
//==============================================================================
namespace hd6
{
    constexpr float pi = juce::MathConstants<float>::pi;
    inline float dbToGain (float db) { return std::pow (10.0f, db * 0.05f); }

    //--------------------------------------------------------------------------
    struct OnePoleLP
    {
        float a = 0, z = 0;
        void set (float hz, double sr) { a = std::exp (-2.0f * pi * juce::jlimit (5.0f, (float) sr * 0.45f, hz) / (float) sr); }
        float process (float x) { z = x + a * (z - x); return z; }
        void reset() { z = 0; }
    };
    struct OnePoleHP
    {
        OnePoleLP lp;
        void set (float hz, double sr) { lp.set (hz, sr); }
        float process (float x) { return x - lp.process (x); }
        void reset() { lp.reset(); }
    };

    // RBJ biquad, transposed direct form II, no allocation
    struct Biquad
    {
        float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        float process (float x)
        {
            const float y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
        void reset() { z1 = z2 = 0; }
        void setNorm (double B0, double B1, double B2, double A0, double A1, double A2)
        {
            b0 = (float) (B0 / A0); b1 = (float) (B1 / A0); b2 = (float) (B2 / A0);
            a1 = (float) (A1 / A0); a2 = (float) (A2 / A0);
        }
        void lowpass (double sr, double f, double q)
        {
            const double w = 2 * juce::MathConstants<double>::pi * juce::jlimit (10.0, sr * 0.45, f) / sr, c = std::cos (w), al = std::sin (w) / (2 * q);
            setNorm ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al);
        }
        void peak (double sr, double f, double q, double db)
        {
            const double A = std::pow (10.0, db / 40.0), w = 2 * juce::MathConstants<double>::pi * juce::jlimit (10.0, sr * 0.45, f) / sr;
            const double c = std::cos (w), al = std::sin (w) / (2 * q);
            setNorm (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
        }
        void shelf (double sr, double f, double db, bool high)
        {
            const double A = std::pow (10.0, db / 40.0), w = 2 * juce::MathConstants<double>::pi * juce::jlimit (10.0, sr * 0.45, f) / sr;
            const double c = std::cos (w), s = std::sin (w), al = s / 2 * std::sqrt (2.0), sq = 2 * std::sqrt (A) * al;
            if (high)
                setNorm (A * ((A + 1) + (A - 1) * c + sq), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sq),
                         (A + 1) - (A - 1) * c + sq, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sq);
            else
                setNorm (A * ((A + 1) - (A - 1) * c + sq), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - sq),
                         (A + 1) + (A - 1) * c + sq, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - sq);
        }
    };

    // Fractional delay line (Hermite)
    struct DelayLine
    {
        std::vector<float> buf; int mask = 0, w = 0;
        void prepare (int maxSamples) { int n = juce::nextPowerOfTwo (maxSamples + 8); buf.assign ((size_t) n, 0.0f); mask = n - 1; w = 0; }
        void reset() { std::fill (buf.begin(), buf.end(), 0.0f); w = 0; }
        void push (float x) { buf[(size_t) w] = x; w = (w + 1) & mask; }
        float read (float d) const
        {
            d = juce::jlimit (1.0f, (float) (mask - 4), d);
            const float rp = (float) w - 1.0f - d, fl = std::floor (rp), t = rp - fl;
            const int i1 = ((int) fl) & mask, i0 = (i1 - 1) & mask, i2 = (i1 + 1) & mask, i3 = (i1 + 2) & mask;
            const float y0 = buf[(size_t) i0], y1 = buf[(size_t) i1], y2 = buf[(size_t) i2], y3 = buf[(size_t) i3];
            const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
            return ((c3 * t + c2) * t + c1) * t + y1;
        }
    };

    inline float wetFor (float amount) { return juce::jlimit (0.0f, 1.0f, amount * 4.0f); }

    //==========================================================================
    // H DRIVE – the signature stage (same curve as the RX-47 output stage)
    //   LOW  (bias 0.18, 0..24 dB) : original H Drive
    //   HI   (bias 0.32, 0..30 dB) : "hot" bias, more even harmonics
    //==========================================================================
    struct HDrive
    {
        OnePoleHP dc; Biquad warmth;
        void prepare (double sr) { dc.set (10.0f, sr); warmth.lowpass (sr, 12000.0, 0.6); reset(); }
        void reset() { dc.reset(); warmth.reset(); }
        float process (float x, float amount, bool hot)
        {
            if (amount <= 0.0005f) return x;
            const float g = dbToGain (amount * (hot ? 30.0f : 24.0f));
            const float bias = hot ? 0.32f : 0.18f;
            float y = std::tanh (x * g + bias) - std::tanh (bias);
            y = warmth.process (dc.process (y));
            y *= 1.0f / (0.6f + 0.4f * std::sqrt (g));
            return x + wetFor (amount) * (y - x);
        }
    };

    //==========================================================================
    // TAPE – pre-emphasis -> soft magnetic saturation -> de-emphasis,
    //        head bump and high-frequency loss.  LOW = 7.5 ips, HI = 15 ips
    //==========================================================================
    struct Tape
    {
        Biquad pre, de, bump, hfLoss; double sr = 88200;
        float lastAmt = -1; bool lastFast = false;
        void prepare (double s) { sr = s; pre.shelf (sr, 3000, 6, true); de.shelf (sr, 3000, -6, true); lastAmt = -1; reset(); }
        void reset() { pre.reset(); de.reset(); bump.reset(); hfLoss.reset(); }
        void update (float amount, bool fast)
        {
            if (std::abs (amount - lastAmt) < 0.002f && fast == lastFast) return;
            lastAmt = amount; lastFast = fast;
            bump.peak (sr, fast ? 55.0 : 32.0, 1.1, 3.5 * amount);
            hfLoss.lowpass (sr, fast ? 16000.0 - 3000.0 * amount : 10500.0 - 2500.0 * amount, 0.62);
        }
        float process (float x, float amount)
        {
            if (amount <= 0.0005f) return x;
            const float g = dbToGain (amount * 20.0f);
            const float u = pre.process (x) * g;
            float y = u / std::sqrt (1.0f + u * u);              // gentle, symmetric "magnetic" knee
            y = de.process (y);
            y = hfLoss.process (bump.process (y));
            y *= 1.0f / (0.55f + 0.45f * std::pow (g, 0.6f));
            return x + wetFor (amount) * (y - x);
        }
    };

    //==========================================================================
    // TRANS – transformer: the low end saturates first (core flux), slight
    //         2nd harmonic.  LOW = light iron (open top), HI = heavy iron
    //==========================================================================
    struct Trans
    {
        OnePoleLP split; OnePoleHP dc; Biquad top; double sr = 88200;
        float lastAmt = -1; bool lastHeavy = false;
        void prepare (double s) { sr = s; dc.set (8.0f, sr); lastAmt = -1; reset(); }
        void reset() { split.reset(); dc.reset(); top.reset(); }
        void update (float amount, bool heavy)
        {
            if (std::abs (amount - lastAmt) < 0.002f && heavy == lastHeavy) return;
            lastAmt = amount; lastHeavy = heavy;
            split.set (heavy ? 260.0f : 170.0f, sr);
            if (heavy) top.lowpass (sr, 19000.0 - 5000.0 * amount, 0.65);
            else       top.shelf (sr, 11000.0, 1.8 * amount, true);
        }
        float process (float x, float amount, bool heavy)
        {
            if (amount <= 0.0005f) return x;
            const float lf = split.process (x), hf = x - lf;
            const float gL = dbToGain (amount * (heavy ? 22.0f : 14.0f));
            const float lfs = std::tanh (lf * gL) / gL * std::pow (gL, 0.15f);
            float y = hf + lfs;
            const float g2 = dbToGain (amount * 6.0f);
            y = std::tanh (y * g2) / g2;
            y = dc.process (y + 0.09f * amount * y * y);
            y = top.process (y);
            return x + wetFor (amount) * (y - x);
        }
    };

    //==========================================================================
    // TUBE – LOW = triode (asymmetric, bias shifts with level -> "bloom"),
    //        HI  = pentode (harder, more odd harmonics, a touch of presence)
    //==========================================================================
    struct Tube
    {
        float env = 0, envOut = 0, atk = 0, rel = 0;
        OnePoleHP dc; Biquad lp, presence; double sr = 88200; float lastAmt = -1;
        void prepare (double s)
        {
            sr = s; atk = std::exp (-1.0f / (0.004f * (float) sr)); rel = std::exp (-1.0f / (0.15f * (float) sr));
            dc.set (10.0f, sr); lp.lowpass (sr, 15000.0, 0.6); lastAmt = -1; reset();
        }
        void reset() { env = envOut = 0; dc.reset(); lp.reset(); presence.reset(); }
        void update (float amount)
        {
            if (std::abs (amount - lastAmt) < 0.002f) return;
            lastAmt = amount; presence.peak (sr, 2600.0, 0.9, 2.5 * amount);
        }
        static float triode (float v) { return v > 0.0f ? std::tanh (v) : 1.6f * std::tanh (v / 1.6f); }
        float process (float x, float amount, bool pentode)
        {
            if (amount <= 0.0005f) return x;
            const float g = dbToGain (amount * 26.0f);
            const float u = x * g;
            const float a = std::abs (u);
            env = a > env ? a + atk * (env - a) : a + rel * (env - a);
            float y;
            if (! pentode)
            {
                const float bias = 0.22f + 0.35f * amount * juce::jmin (1.0f, env);   // grid bias drifts with level
                y = triode (u + bias) - triode (bias);
            }
            else
            {
                const float v = u + 0.05f;
                y = v / std::cbrt (1.0f + std::abs (v * v * v)) - 0.05f / std::cbrt (1.0f + 0.000125f);
                y = presence.process (y);
            }
            const float ay = std::abs (y);
            envOut = ay > envOut ? ay + atk * (envOut - ay) : ay + rel * (envOut - ay);
            y *= 1.0f / (1.0f + 0.35f * amount * envOut);                          // power-supply sag
            y = lp.process (dc.process (y));
            y *= 1.0f / (0.6f + 0.4f * std::sqrt (g));
            return x + wetFor (amount) * (y - x);
        }
    };

    //==========================================================================
    // DISTORTION – LOW = overdrive (mid-focused soft clipping),
    //              HI  = fuzz (hard, asymmetric, gated feel)
    //==========================================================================
    struct Distortion
    {
        OnePoleHP preOD, preFuzz, dc; Biquad mid, post; double sr = 88200; bool lastFuzz = false; bool init = false;
        void prepare (double s)
        {
            sr = s; preOD.set (220.0f, sr); preFuzz.set (90.0f, sr); dc.set (12.0f, sr);
            mid.peak (sr, 850.0, 0.8, 6.0); init = false; reset();
        }
        void reset() { preOD.reset(); preFuzz.reset(); dc.reset(); mid.reset(); post.reset(); }
        float process (float x, float amount, bool fuzz)
        {
            if (amount <= 0.0005f) return x;
            if (! init || fuzz != lastFuzz) { post.lowpass (sr, fuzz ? 6500.0 : 4800.0, 0.7); lastFuzz = fuzz; init = true; }
            float y;
            if (! fuzz)
            {
                const float g = dbToGain (6.0f + amount * 34.0f);
                const float p = mid.process (preOD.process (x));
                y = (2.0f / pi) * std::atan (p * g) * 0.42f;
            }
            else
            {
                const float g = dbToGain (14.0f + amount * 40.0f);
                const float v = preFuzz.process (x) * g + 0.25f;
                const float v6 = v * v * v * v * v * v;
                y = (v / std::pow (1.0f + v6, 1.0f / 6.0f) - 0.25f) * 0.33f;
                y = dc.process (y);
            }
            y = post.process (y);
            return x + wetFor (amount) * (y - x);
        }
    };

    //==========================================================================
    // DOUBLER – short modulated delays (10..60 ms), panned for width
    //==========================================================================
    struct Doubler
    {
        std::array<DelayLine, 2> lines; std::array<OnePoleLP, 2> tone;
        double sr = 44100; float phA = 0, phB = 0, timeSm = 20, amtSm = 0;
        void prepare (double s) { sr = s; for (auto& l : lines) l.prepare ((int) (sr * 0.09)); for (auto& t : tone) t.set (9000.0f, sr); reset(); }
        void reset() { for (auto& l : lines) l.reset(); for (auto& t : tone) t.reset(); amtSm = 0; }
        // timeMs <= 0 means OFF
        void process (float* L, float* R, int n, float timeMs, bool wide)
        {
            const float target = timeMs > 0.0f ? (wide ? 0.72f : 0.5f) : 0.0f;
            if (timeMs > 0.0f && amtSm < 0.0001f) timeSm = timeMs;
            const float tc = 1.0f - std::exp (-1.0f / (0.06f * (float) sr));
            const float inc = 1.0f / (float) sr;
            for (int i = 0; i < n; ++i)
            {
                amtSm += (target - amtSm) * tc;
                if (timeMs > 0.0f) timeSm += (timeMs - timeSm) * tc;
                phA += 0.31f * inc; if (phA > 1) phA -= 1;
                phB += 0.43f * inc; if (phB > 1) phB -= 1;
                const float depth = 0.35f + 0.9f * timeSm / 60.0f;          // ms
                const float dA = (timeSm + depth * std::sin (2 * pi * phA)) * 0.001f * (float) sr;
                const float dB = (timeSm * 1.13f + depth * std::sin (2 * pi * phB + 1.3f)) * 0.001f * (float) sr;
                const float xl = L[i], xr = R ? R[i] : xl;
                lines[0].push (xl); lines[1].push (xr);
                if (amtSm < 0.0001f) continue;
                const float d0 = tone[0].process (lines[0].read (dA));
                const float d1 = tone[1].process (lines[1].read (dB));
                const float norm = 1.0f / (1.0f + 0.6f * amtSm);
                if (R)
                {
                    const float cross = wide ? 0.28f : 0.0f;
                    L[i] = (xl + amtSm * (d0 - cross * d1)) * norm;
                    R[i] = (xr + amtSm * (d1 - cross * d0)) * norm;
                }
                else
                    L[i] = (xl + amtSm * 0.5f * (d0 + d1)) * norm;
            }
        }
    };
}
