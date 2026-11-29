// DSP building blocks for the JPurrr-8000 sound engine. Header only, pure C++17, no allocation.
// Original code: textbook math (zero delay feedback filters after Zavalishin's published method,
// polyBLEP after Valimaki et al., Kaiser windowed half band) written for this project.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace jpurrr {
namespace dsp {

constexpr double kPi = 3.14159265358979323846;
constexpr double kTwoPi = 6.28318530717958647692;

// ---------- small math ----------
// Soft saturation, close to tanh, unity small signal gain, exactly +-1 beyond +-3.
inline float sat(float x) {
    if (x > 3.f) return 1.f;
    if (x < -3.f) return -1.f;
    const float x2 = x * x;
    return x * (27.f + x2) / (27.f + 9.f * x2);
}
inline double satD(double x) {
    if (x > 3.0) return 1.0;
    if (x < -3.0) return -1.0;
    const double x2 = x * x;
    return x * (27.0 + x2) / (27.0 + 9.0 * x2);
}
// Output stage: linear below the knee, then a smooth approach to +-1.
inline float softLimit(float x) {
    const float knee = 0.8f;
    const float a = std::fabs(x);
    if (a <= knee) return x;
    const float t = (a - knee) * 5.f;                 // 1 / (1 - knee)
    return std::copysign(knee + (1.f - knee) * sat(t), x);
}
// 2^x for |x| < 8, relative error below 1e-4. For per sample use.
inline float fastExp2(float x) {
    x = std::min(8.f, std::max(-8.f, x));
    const float fl = std::floor(x);
    const float f = x - fl;
    const float p = 1.f + f * (0.69314718f + f * (0.24022651f + f * (0.05550411f + f * 0.00961813f)));
    return std::ldexp(p, (int) fl);
}
inline float finiteOr(float x, float alt) { return std::isfinite(x) ? x : alt; }

// ---------- noise ----------
struct Rng {
    uint32_t s = 0x9E3779B9u;
    void seed(uint32_t v) { s = v ? v : 0x9E3779B9u; for (int i = 0; i < 4; ++i) next(); }
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float uni() { return (float) (next() >> 8) * (1.0f / 16777216.0f); }        // [0,1)
    float bi() { return uni() * 2.f - 1.f; }                                   // [-1,1)
};

// ---------- polyBLEP ----------
// A band limited step: the oscillator sample after a step of height J that happened t samples ago
// (0 <= t < 1) gets J/2 * blepAfter(t); the sample before it gets J/2 * blepBefore(t).
inline float blepAfter(float t) { return 2.f * t - t * t - 1.f; }
inline float blepBefore(float t) { return t * t; }

// Corrects steps in the output of an oscillator. Two orders (engine option ANTI-ALIASING):
//  standard: the 2 point polynomial above, output delayed by 1 sample.
//  high: the step is smoothed by a cubic B-spline (4 samples wide), output delayed by 2 samples. The residual for a step of
//  height 1 that happened t samples ago (0 <= t < 1), at the samples n+1, n, n-1, n-2 (n = the current one), is
//     n+1: -(1-t)^4/24     n: 2t/3 - t^3/3 + t^4/8 - 1/2     n-1: 2u/3 - u^3/3 - u^4/8 + 1/2 (u = t-1)     n-2: t^4/24
//  The kernel falls off faster (sinc^4 against sinc^2): less aliasing in the top octave, a slightly softer top end.
struct BlepOut {
    float p1 = 0.f, p2 = 0.f, pend = 0.f, fut = 0.f;
    bool hi = false;
    // Adds a step of height j that happened tfrac samples before the current sample.
    inline void step(float j, float tfrac, float& cur) {
        if (!hi) {
            p1 += j * 0.5f * blepBefore(tfrac);
            cur += j * 0.5f * blepAfter(tfrac);
            return;
        }
        const float t = tfrac, t2 = t * t, t3 = t2 * t, t4 = t2 * t2, u = t - 1.f, u2 = u * u, u3 = u2 * u, u4 = u2 * u2, w = 1.f - t, w2 = w * w;
        fut += j * (-(w2 * w2) * (1.f / 24.f));
        cur += j * (t * (2.f / 3.f) - t3 * (1.f / 3.f) + t4 * 0.125f - 0.5f);
        p1 += j * (u * (2.f / 3.f) - u3 * (1.f / 3.f) - u4 * 0.125f + 0.5f);
        p2 += j * (t4 * (1.f / 24.f));
    }
    inline float push(float cur) {
        if (!hi) { const float o = p1; p1 = cur; return o; }
        cur += pend; pend = fut; fut = 0.f;
        const float o = p2; p2 = p1; p1 = cur; return o;
    }
    void reset() { p1 = p2 = pend = fut = 0.f; }
};

// ---------- half band decimator, 2:1 ----------
// Linear phase Kaiser windowed half band FIR. Latency kHalfbandLatency host samples.
constexpr int kHbL = 24;                        // odd taps per side
constexpr int kHbRing = 64;                     // >= 2 * kHbL
constexpr int kHalfbandLatency = kHbL - 1;
struct HalfbandCoefs {
    float c[kHbL];
    float centre = 0.5f;
    static double bessel0(double x) { double s = 1, t = 1; for (int k = 1; k < 40; ++k) { t *= (x / (2.0 * k)) * (x / (2.0 * k)); s += t; } return s; }
    HalfbandCoefs() {
        const double beta = 10.0;
        const int half = 2 * kHbL;                  // window half length in taps
        double h[kHbL]; double sum = 0.5;
        for (int k = 1; k <= kHbL; ++k) {
            const int m = 2 * k - 1;
            const double sinc = ((k & 1) ? 1.0 : -1.0) / (kPi * m);       // sin(pi m / 2) / (pi m)
            const double r = (double) m / (double) (half + 1);
            const double w = bessel0(beta * std::sqrt(std::max(0.0, 1.0 - r * r))) / bessel0(beta);
            h[k - 1] = sinc * w; sum += 2.0 * h[k - 1];
        }
        for (int k = 0; k < kHbL; ++k) c[k] = (float) (h[k] / sum);
        centre = (float) (0.5 / sum);
    }
    static const HalfbandCoefs& get() { static const HalfbandCoefs hc; return hc; }
};
struct Decimator2 {
    float even[kHbRing] = {}, odd[kHbRing] = {};
    int pos = 0;
    void reset() { std::memset(even, 0, sizeof even); std::memset(odd, 0, sizeof odd); pos = 0; }
    // x0 is the sample at the even phase, x1 the following one.
    inline float push(float x0, float x1, const HalfbandCoefs& hc) {
        pos = (pos + 1) & (kHbRing - 1);
        even[pos] = x0; odd[pos] = x1;
        float acc = hc.centre * even[(pos - (kHbL - 1)) & (kHbRing - 1)];
        for (int k = 1; k <= kHbL; ++k)
            acc += hc.c[k - 1] * (odd[(pos - kHbL + k) & (kHbRing - 1)] + odd[(pos - kHbL + 1 - k) & (kHbRing - 1)]);
        return acc;
    }
};

// ---------- envelope ----------
// Linear attack, exponential decay towards the sustain level, exponential release. Times in seconds
// are the time to reach about 95 percent (decay) and about 98 percent (release), as in the mockup preview.
struct Env {
    enum Stage : uint8_t { Idle, Attack, Decay, Release };
    float level = 0.f;
    Stage stage = Idle;
    float aInc = 1.f, dCoef = 0.99f, sus = 0.f, rCoef = 0.99f;
    void setTimes(double sr, double a, double d, double s, double r) {
        aInc = (float) (1.0 / (std::max(a, 1e-4) * sr));
        dCoef = (float) std::exp(-3.0 / (std::max(d, 1e-3) * sr));
        rCoef = (float) std::exp(-4.0 / (std::max(r, 1e-3) * sr));
        sus = (float) s;
    }
    void gate(bool keepLevel) { if (!keepLevel) level = 0.f; stage = Attack; }
    void release() { if (stage != Idle) stage = Release; }
    void kill() { level = 0.f; stage = Idle; }
    inline float tick() {
        switch (stage) {
            case Attack: level += aInc; if (level >= 1.f) { level = 1.f; stage = Decay; } break;
            case Decay: level = sus + (level - sus) * dCoef; if (sus <= 0.f && level < 1e-5f) { level = 0.f; stage = Idle; } break;
            case Release: level *= rCoef; if (level < 1e-4f) { level = 0.f; stage = Idle; } break;
            default: break;
        }
        return level;
    }
};

// ---------- voice filter ----------
// Types (param ft): 0 HPF, 1 BPF, 2 LPF (the JP-8000 filters), 3 NOTCH, 4 PEAK, then the extras of this plugin:
// 5 MOOG LADDER, 6 ACID, 7 SCREAMER, 8 FORMANT, 9 COMB. Own designs from textbook math; none is a copy of another product.
// 24 dB (types 0..4): four pole zero delay feedback ladder with a soft saturated input.
// 12 dB (types 0..4): two pole state variable filter (Cytomic style TPT), saturated input and bandpass state.
// g = tan(pi fc / fs), k = feedback from the mapping functions below.
enum FilterType : int { kHPF = 0, kBPF, kLPF, kNotch, kPeak, kMoog, kAcid, kScreamer, kFormant, kComb, kFilterTypes };
inline bool filterUsesSlope(int t) { return t <= kPeak; }

struct VoiceFilter {
    double s0 = 0, s1 = 0, s2 = 0, s3 = 0;
    // FORMANT: three band pass filters (states, coefficients and levels set per control block by setFormant)
    double fz[6] = {}, fa1[3] = {}, fa2[3] = {}, fa3[3] = {}, fk[3] = {}, fAmp[3] = {};
    // COMB: delay line (length set per control block by setComb, glided per sample)
    static constexpr int kCombLen = 8192;
    float comb[kCombLen] = {};
    int cw = 0;
    double cLen = 100.0, cLenStep = 0.0, cFb = 0.0, cDamp = 0.0;
    void reset() {
        s0 = s1 = s2 = s3 = 0;
        for (double& z : fz) z = 0;
        for (float& c : comb) c = 0.f;
        cw = 0; cDamp = 0;
    }
    // Vowel formants (F1, F2, F3 in Hz, textbook averages for an adult voice) A E I O U.
    void setFormant(double hz, double r01, double fs, int nSamples) {
        static const double F[5][3] = { { 730, 1090, 2440 }, { 530, 1840, 2480 }, { 270, 2290, 3010 }, { 570, 840, 2410 }, { 300, 870, 2240 } };
        const double pos = std::min(1.0, std::max(0.0, (std::log2(std::max(20.0, hz)) - 7.2) / (12.6 - 7.2))) * 4.0;   // 150 Hz .. 6 kHz -> A .. U
        const int i0 = std::min(3, (int) pos); const double t = pos - i0;
        const double kq = 0.30 - 0.22 * r01;                        // more resonance = narrower formants
        static const double amp[3] = { 1.0, 0.63, 0.40 };
        for (int b = 0; b < 3; ++b) {
            const double f = F[i0][b] + (F[i0 + 1][b] - F[i0][b]) * t;
            const double g = std::tan(3.14159265358979 * std::min(f, 0.45 * fs) / fs);
            const double k = kq * (b == 0 ? 1.4 : 1.0);
            fk[b] = k; fa1[b] = 1.0 / (1.0 + g * (g + k)); fa2[b] = g * fa1[b]; fa3[b] = g * fa2[b];
            fAmp[b] = amp[b] * k * 2.2;                             // band pass level evened out over Q
        }
        (void) nSamples;
    }
    void setComb(double hz, double r01, double fs, int nSamples) {
        const double target = std::min((double) kCombLen - 4.0, std::max(2.0, fs / std::max(20.0, hz)));
        cLenStep = nSamples > 0 ? (target - cLen) / nSamples : 0.0;
        if (std::fabs(target - cLen) > 0.5 * cLen) { cLen = target; cLenStep = 0.0; }   // big jumps (new note) land at once
        cFb = 0.93 * std::pow(r01, 0.6);                             // never 1: no endless ring
    }
    inline float process(float in, double g, double k, int type, bool pole24) {
        if (type >= kMoog) return processExtra(in, g, k, type);
        if (pole24) {
            const double G = g / (1.0 + g), G2 = G * G, G3 = G2 * G, G4 = G2 * G2, om = 1.0 - G;
            const double sigma = G3 * (s0 * om) + G2 * (s1 * om) + G * (s2 * om) + s3 * om;
            const double u = ((double) in - k * sigma) / (1.0 + k * G4);
            const double x = satD(u);
            const double v1 = (x - s0) * G, y1 = v1 + s0; s0 = y1 + v1;
            const double v2 = (y1 - s1) * G, y2 = v2 + s1; s1 = y2 + v2;
            const double v3 = (y2 - s2) * G, y3 = v3 + s2; s2 = y3 + v3;
            const double v4 = (y3 - s3) * G, y4 = v4 + s3; s3 = y4 + v4;
            if (type >= kNotch) {
                // Band pass scaled to exactly unity at the cutoff (the feedback lifts it by 1 / (1 - k/4)), then taken from or
                // added to the dry input: NOTCH is a zero at the cutoff, PEAK a boost of +6 dB (no resonance) to about +12 dB.
                const double bpN = 4.0 * (y2 - 2.0 * y3 + y4) * (1.0 - 0.25 * k);
                return (float) (type == kNotch ? (double) in - bpN : (double) in + bpN * (1.0 + 0.6 * k));
            }
            const double comp = 1.0 + 0.12 * k;
            double out;
            if (type == kLPF) out = y4;
            else if (type == kHPF) out = x - 4.0 * y1 + 6.0 * y2 - 4.0 * y3 + y4;
            else out = 4.0 * (y2 - 2.0 * y3 + y4);
            return (float) (out * comp);
        }
        const double a1 = 1.0 / (1.0 + g * (g + k)), a2 = g * a1, a3 = g * a2;
        const double v0 = satD((double) in);
        const double v3 = v0 - s1;
        const double v1 = a1 * s0 + a2 * v3;
        const double v2 = s1 + a2 * s0 + a3 * v3;
        s0 = satD(2.0 * v1 - s0);
        s1 = 2.0 * v2 - s1;
        double out;
        if (type == kLPF) out = v2;
        else if (type == kHPF) out = v0 - k * v1 - v2;
        else if (type == kBPF) out = v1 * (0.5 + 0.5 * k);
        else if (type == kNotch) out = v0 - k * v1;                                         // k v1 is the unity band pass
        else out = v0 + k * v1 * (1.0 + 0.6 * (2.0 - k));                                   // PEAK: +6 dB, up to about +10 dB with resonance
        return (float) out;
    }
    inline float processExtra(float in, double g, double k, int type) {
        if (type == kMoog) {
            // Transistor ladder flavour: four one pole stages with a soft curve on every stage input, feedback from the
            // linear zero delay estimate. No bass make up, so the low end thins out with resonance like the classic.
            const double G = g / (1.0 + g), G2 = G * G, G3 = G2 * G, G4 = G2 * G2, om = 1.0 - G;
            const double sigma = G3 * (s0 * om) + G2 * (s1 * om) + G * (s2 * om) + s3 * om;
            const double u = satD((1.2 * (double) in - k * sigma) / (1.0 + k * G4));
            const double v1 = (u - s0) * G, y1 = v1 + s0; s0 = y1 + v1;
            const double v2 = (satD(y1) - s1) * G, y2 = v2 + s1; s1 = y2 + v2;
            const double v3 = (satD(y2) - s2) * G, y3 = v3 + s2; s2 = y3 + v3;
            const double v4 = (satD(y3) - s3) * G, y4 = v4 + s3; s3 = y4 + v4;
            return (float) (y4 * (1.0 + 0.3 * k) / 1.2);
        }
        if (type == kAcid) {
            // Three pole (18 dB) zero delay loop, squelchy resonance, saturated input, no bass make up.
            const double G = g / (1.0 + g), G2 = G * G, G3 = G2 * G, om = 1.0 - G;
            const double sigma = G2 * (s0 * om) + G * (s1 * om) + s2 * om;
            const double x = satD(((double) in - k * sigma) / (1.0 + k * G3));
            const double v1 = (x - s0) * G, y1 = v1 + s0; s0 = y1 + v1;
            const double v2 = (y1 - s1) * G, y2 = v2 + s1; s1 = y2 + v2;
            const double v3 = (y2 - s2) * G, y3 = v3 + s2; s2 = y3 + v3;
            return (float) (y3 * (1.0 + 0.08 * k));
        }
        if (type == kScreamer) {
            // Driven two pole low pass with a hard saturated resonance path and some band pass edge on top.
            const double a1 = 1.0 / (1.0 + g * (g + k)), a2 = g * a1, a3 = g * a2;
            const double v0 = satD(2.4 * (double) in);
            const double v3 = v0 - s1;
            const double v1 = a1 * s0 + a2 * v3;
            const double v2 = s1 + a2 * s0 + a3 * v3;
            s0 = satD(2.6 * (2.0 * v1 - s0)) / 2.6;
            s1 = 2.0 * v2 - s1;
            return (float) (satD(1.4 * (v2 + 0.5 * k * v1)) * 0.62);
        }
        if (type == kFormant) {
            const double x = satD((double) in);
            double out = 0;
            for (int b = 0; b < 3; ++b) {
                double& z0 = fz[2 * b]; double& z1 = fz[2 * b + 1];
                const double v3 = x - z1, v1 = fa1[b] * z0 + fa2[b] * v3, v2 = z1 + fa2[b] * z0 + fa3[b] * v3;
                z0 = 2.0 * v1 - z0; z1 = 2.0 * v2 - z1;
                out += fAmp[b] * v1;
            }
            return (float) out;
        }
        // COMB: feedback comb with a damped loop, the delay is one period of the cutoff frequency.
        cLen += cLenStep;
        const double rp = cw - cLen;
        double rpos = rp < 0 ? rp + kCombLen : rp;
        const int i0 = (int) rpos; const double fr = rpos - i0;
        const float d0 = comb[i0 & (kCombLen - 1)], d1 = comb[(i0 + 1) & (kCombLen - 1)];
        const double del = d0 + (d1 - d0) * fr;
        cDamp += 0.55 * (del - cDamp);
        const double y = satD((double) in + cFb * cDamp);
        comb[cw] = (float) y;
        cw = (cw + 1) & (kCombLen - 1);
        (void) g; (void) k;
        return (float) (y * (1.0 - 0.55 * cFb));
    }
    // Reset when the state ever leaves a sane range (never expected; keeps NaN out for good).
    inline void guard() {
        bool bad = !(std::fabs(s0) < 1e4 && std::fabs(s1) < 1e4 && std::fabs(s2) < 1e4 && std::fabs(s3) < 1e4);
        for (double z : fz) bad = bad || !(std::fabs(z) < 1e4);
        if (bad) { s0 = s1 = s2 = s3 = 0; for (double& z : fz) z = 0; }
    }
};

// Filter resonance mapping (resonance knob 0..127 -> feedback). Own law, unverified against hardware.
// Up to about 85 % of the knob the JP feel of earlier versions is kept; the top is softened so the filter rings but never
// screams on its own (owner rule: a Super Saw synth, not an acid synth). ACID, SCREAMER and MOOG keep more.
inline double softCap(double k, double knee, double cap) {   // k below knee unchanged, then a smooth approach to cap
    if (k <= knee) return k;
    const double w = cap - knee;
    return knee + w * (1.0 - std::exp(-(k - knee) / w));
}
inline double ladderK(double r01) { return softCap(4.6 * std::pow(r01, 1.8), 3.0, 3.75); }   // was self oscillation from about 0.93
inline double svfK(double r01) {
    const double k = 2.0 * std::pow(1.0 - r01, 1.3);
    return k + 0.16 * std::exp(-k / 0.07);                                        // floor about 0.16 (was slightly negative: endless ring)
}
inline double filterK(int type, bool pole24, double r01) {
    switch (type) {
        case kMoog:     return softCap(4.6 * std::pow(r01, 1.8), 3.4, 4.15);      // rings longest, but the stage curves keep it from ringing on its own
        case kAcid:     return softCap(8.6 * std::pow(r01, 1.4), 6.6, 7.8);       // 3 poles ring at k = 8
        case kScreamer: return std::max(0.07, 2.0 * std::pow(1.0 - r01, 1.6));
        case kFormant: case kComb: return 0.0;                                    // these use the resonance inside setFormant / setComb
        default:        return pole24 ? ladderK(r01) : svfK(r01);
    }
}
// High notes and high cutoffs: resonance eases off above 3 kHz (less whistle on high notes with key follow).
inline double highTame(double hz) {
    const double t = std::min(1.0, std::max(0.0, (std::log2(std::max(1.0, hz)) - 11.55) / (13.3 - 11.55)));   // 3 kHz .. 10 kHz
    return 1.0 - 0.3 * t * t * (3.0 - 2.0 * t);
}

// ---------- scale helpers ----------
inline float panL(float p) { return std::cos((p * 0.5f + 0.5f) * 1.57079633f); }   // p in -1..1
inline float panR(float p) { return std::sin((p * 0.5f + 0.5f) * 1.57079633f); }

}  // namespace dsp
}  // namespace jpurrr
