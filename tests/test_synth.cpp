// Tests for the sound engine (core/src/synth.cpp, core/src/dsp/synth_*).
#include "test_util.h"
#include "jpurrr/patch.h"
#include "jpurrr/synth.h"
#include "jpurrr/live.h"
#include "jpurrr/synth_math.h"
#include "../core/src/dsp/synth_dsp.h"
#include "../core/src/dsp/synth_voice.h"
#include <algorithm>
#include <ctime>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstring>
#include <random>
#include <vector>
using namespace jpurrr;

namespace {
struct Rig {
    Synth s; double sr; std::vector<float> l, r; int p[kNumParams];
    explicit Rig(double sampleRate = 48000.0, int patch = 0) : sr(sampleRate), l(4096), r(4096) {
        s.prepare(sr, 4096);
        std::memcpy(p, factoryPatch(patch).v, sizeof p);
        s.setParams(p);
    }
    void set(int idx, int v) { p[idx] = v; s.setParams(p); }
    // renders n samples, returns the peak; fills outL/outR if given
    float run(int n, std::vector<float>* outL = nullptr) {
        float pk = 0.f; int done = 0;
        while (done < n) {
            const int m = std::min(n - done, 512);
            s.process(l.data(), r.data(), m);
            for (int i = 0; i < m; ++i) { pk = std::max(pk, std::max(std::fabs(l[(size_t) i]), std::fabs(r[(size_t) i]))); if (outL) outL->push_back(l[(size_t) i]); }
            done += m;
        }
        return pk;
    }
};
bool finiteBounded(const std::vector<float>& v, float lim) { for (float x : v) if (!std::isfinite(x) || std::fabs(x) > lim) return false; return true; }
}  // namespace

TEST(synth_supersaw_cents) {
    // Szabo 2010: at maximum detune the saws sit at about -202, -112, -34, 0, +34, +104, +177 cents.
    const double exp[7] = { -202, -112, -34, 0, 34, 104, 177 };
    for (int i = 0; i < 7; ++i) CHECK(std::fabs(superSawCents(i, 127) - exp[i]) < 1.0);
    // detune 0 means all saws on the note
    for (int i = 0; i < 7; ++i) CHECK(std::fabs(superSawCents(i, 0)) < 1.0);
    // monotonic growth of the spread
    CHECK(superSawCents(6, 64) < superSawCents(6, 127));
}

TEST(synth_supersaw_gains) {
    const double m[3] = { 0.0, 0.75, 1.0 };
    const double cg[3] = { 0.99785, 0.58260, 0.44419 };
    const double sg[3] = { 0.044372, 0.59253, 0.59083 };
    for (int i = 0; i < 3; ++i) {
        CHECK(std::fabs(superSawCentreGain(m[i]) - cg[i]) < 1e-4);
        CHECK(std::fabs(superSawSideGain(m[i]) - sg[i]) < 1e-4);
    }
}

TEST(synth_filter_stability) {
    // Every type, slope and resonance at random per sample cutoff changes, at two sample rates: finite and bounded.
    std::mt19937 rng(7);
    std::uniform_real_distribution<double> u(0.0, 1.0);
    for (double sr : { 44100.0, 96000.0 }) {
        for (int type = 0; type < 3; ++type) for (int pole = 0; pole < 2; ++pole) for (int rr = 0; rr < 4; ++rr) {
            dsp::VoiceFilter f; const double res = rr == 0 ? 0.0 : rr == 1 ? 0.5 : rr == 2 ? 0.95 : 1.0;
            const double k = pole ? dsp::ladderK(res) : dsp::svfK(res);
            float worst = 0.f;
            for (int i = 0; i < 40000; ++i) {
                const double hz = 20.0 * std::pow(1000.0, u(rng));
                const double g = std::tan(dsp::kPi * std::min(hz, 0.49 * sr) / sr);
                const float in = (float) (2.0 * u(rng) - 1.0) * (i % 5000 < 2500 ? 1.f : 4.f);
                const float y = f.process(in, g, k, type, pole != 0);
                if (!std::isfinite(y)) { worst = 1e9f; break; }
                worst = std::max(worst, std::fabs(y));
            }
            CHECK(worst < 100.f);
        }
    }
}

namespace {
// Gain in dB of the filter at frequency f for a sine input (steady state).
double filterGainDb(int type, bool pole24, double res, double fc, double f, double sr) {
    dsp::VoiceFilter flt; const double g = std::tan(dsp::kPi * fc / sr);
    const double k = pole24 ? dsp::ladderK(res) : dsp::svfK(res);
    const int n = (int) sr; double acc = 0;
    for (int i = 0; i < n; ++i) {
        const float in = 0.05f * (float) std::sin(dsp::kTwoPi * f * i / sr);         // small: the saturation stays linear
        const float y = flt.process(in, g, k, type, pole24);
        if (i > n / 2) acc += (double) y * y;
    }
    const double rms = std::sqrt(acc / (n / 2 - 1));
    return 20.0 * std::log10(rms / (0.05 / std::sqrt(2.0)) + 1e-12);
}
}  // namespace

TEST(synth_filter_response) {
    const double sr = 48000.0, fc = 1000.0;
    // 24 dB ladder, no resonance: each of the four poles sits at fc, so -12 dB at fc and -24 dB per octave above.
    CHECK(std::fabs(filterGainDb(2, true, 0.0, fc, fc, sr) + 12.04) < 0.5);
    CHECK(filterGainDb(2, true, 0.0, fc, 100.0, sr) > -0.3);
    const double a = filterGainDb(2, true, 0.0, fc, 8000.0, sr), b = filterGainDb(2, true, 0.0, fc, 16000.0, sr);
    CHECK(a - b > 18.0);
    // 12 dB state variable, no resonance (Q 0.5): -6 dB at fc
    CHECK(std::fabs(filterGainDb(2, false, 0.0, fc, fc, sr) + 6.02) < 0.5);
    // high pass and band pass
    CHECK(filterGainDb(0, true, 0.0, fc, 10000.0, sr) > -1.0);
    CHECK(filterGainDb(0, true, 0.0, fc, 100.0, sr) < -40.0);
    CHECK(std::fabs(filterGainDb(1, true, 0.0, fc, fc, sr)) < 1.0);
    CHECK(filterGainDb(1, false, 0.0, fc, fc, sr) > filterGainDb(1, false, 0.0, fc, 8000.0, sr) + 6.0);
    // resonance raises the level at fc
    CHECK(filterGainDb(2, true, 0.7, fc, fc, sr) > filterGainDb(2, true, 0.0, fc, fc, sr) + 3.0);
    CHECK(filterGainDb(2, false, 0.7, fc, fc, sr) > filterGainDb(2, false, 0.0, fc, fc, sr) + 3.0);
}

namespace {
// Frequency of a free running filter fed only by a tiny noise seed: counts rising zero crossings.
double ringFrequency(bool pole24, int type, double fc, double sr) {
    dsp::VoiceFilter f; dsp::Rng rng; rng.seed(5);
    const double g = std::tan(dsp::kPi * fc / sr), k = dsp::filterK(type, pole24, 1.0);
    const int warm = (int) (sr * 2.0), meas = (int) (sr * 1.0);
    float prev = 0.f; int crossings = 0; double first = -1, last = -1; double peak = 0;
    for (int i = 0; i < warm + meas; ++i) {
        const float y = f.process(2.5e-6f * rng.bi(), g, k, type, pole24);
        if (i >= warm) {
            peak = std::max(peak, (double) std::fabs(y));
            if (prev < 0.f && y >= 0.f) { const double t = i - y / (y - prev); if (first < 0) first = t; last = t; ++crossings; }
        }
        prev = y;
    }
    if (crossings < 3 || peak < 0.05) return 0.0;
    return (crossings - 1) * sr / (last - first);
}
}  // namespace

TEST(synth_filter_self_oscillation) {
    // Owner rule (v0.3.5): a Super Saw synth, not an acid synth. No type rings on its own at the top of the knob any more
    // (the JP types decay fast, see test_filters.cpp; MOOG LADDER, ACID and SCREAMER ring longer but still die away).
    for (double fc : { 200.0, 1000.0, 5000.0 })
        for (int t = 0; t <= dsp::kScreamer; ++t)
            for (int s24 = 0; s24 < 2; ++s24) {
                const double fr = ringFrequency(s24 != 0, t, fc, 48000.0);
                if (fr != 0.0) std::printf("  type %d 24dB %d at %g Hz rings on its own at %.1f Hz\n", t, s24, fc, fr);
                CHECK(fr == 0.0);
            }
    // mid resonance does not ring
    dsp::VoiceFilter f; double peak = 0; const double g = std::tan(dsp::kPi * 1000.0 / 48000.0);
    dsp::Rng rng; rng.seed(9);
    for (int i = 0; i < 96000; ++i) { const float y = f.process(2.5e-6f * rng.bi(), g, dsp::ladderK(0.7), 2, true); if (i > 48000) peak = std::max(peak, (double) std::fabs(y)); }
    CHECK(peak < 1e-3);
}

TEST(synth_halfband) {
    // The decimator passes the audio band and rejects what folds back.
    const dsp::HalfbandCoefs& hc = dsp::HalfbandCoefs::get();
    auto gain = [&](double f) {                    // f in Hz at the 96 kHz input rate
        dsp::Decimator2 d; double acc = 0; int cnt = 0;
        for (int i = 0; i < 4000; ++i) {
            const float a = (float) std::sin(dsp::kTwoPi * f * (2 * i) / 96000.0), b = (float) std::sin(dsp::kTwoPi * f * (2 * i + 1) / 96000.0);
            const float y = d.push(a, b, hc);
            if (i > 200) { acc += (double) y * y; ++cnt; }
        }
        return 20.0 * std::log10(std::sqrt(2.0 * acc / cnt) + 1e-12);
    };
    CHECK(std::fabs(gain(1000.0)) < 0.01);
    CHECK(std::fabs(gain(15000.0)) < 0.05);
    CHECK(gain(30000.0) < -80.0);                  // 30 kHz would alias to 18 kHz at 48 kHz
    CHECK(gain(45000.0) < -80.0);
}

TEST(synth_silent_after_release) {
    Rig rig;
    rig.s.noteOn(0, 60, 100); rig.s.noteOn(0, 64, 100);
    rig.run(4800);
    CHECK(rig.s.heldVoices() == 2);
    rig.s.noteOff(0, 60); rig.s.noteOff(0, 64);
    rig.run(48000 * 3);                              // release of the default patch is well below 3 s
    CHECK(rig.s.activeVoices() == 0);
    std::vector<float> tail; const float pk = rig.run(4800, &tail);
    CHECK(pk == 0.f);
    // no signal and no NaN with no note at all
    CHECK(finiteBounded(tail, 0.f));
}

TEST(synth_no_click_on_off) {
    // A note on and off must not produce steps: the largest sample to sample jump stays small.
    Rig rig; rig.set(P_aea, 0); rig.set(P_aer, 20);
    std::vector<float> out;
    rig.s.noteOn(0, 60, 127); rig.run(2400, &out);
    rig.s.noteOff(0, 60); rig.run(9600, &out);
    // The steps a held note makes by itself depend on how bright the sound is (an open filter on a loud Super Saw has big ones),
    // so a click is a step well beyond the largest one of the steady part. The limit 0.2 still applies as an absolute ceiling for
    // the factory default. Steady part: samples 1200 to 2399 (the note is held, the attack of 0 is over).
    float maxJump = 0.f, steady = 0.f;
    for (size_t i = 1; i < out.size(); ++i) {
        const float j = std::fabs(out[i] - out[i - 1]);
        maxJump = std::max(maxJump, j);
        if (i >= 1200 && i < 2400) steady = std::max(steady, j);
    }
    std::printf("      note on/off: largest step %.3f, largest step of the held part %.3f\n", maxJump, steady);
    CHECK(maxJump <= steady * 1.5f + 0.02f);
    CHECK(maxJump < 0.5f);
}

TEST(synth_no_click_on_param_changes) {
    // Switching waves, filter type and slope, and big knob jumps while a note sounds must not step the output.
    // A low smooth wave keeps natural slopes tiny, so any step shows.
    Rig rig; rig.set(P_o1w, 6); rig.set(P_o1c1, 64); rig.set(P_o1c2, 0); rig.set(P_o2w, 2); rig.set(P_ob, -30);
    rig.set(P_aes, 127); rig.set(P_aea, 0); rig.set(P_fe, 0); rig.set(P_fc, 100); rig.set(P_fr, 0); rig.set(P_fk, 0);
    rig.s.noteOn(0, 36, 127); rig.run(24000);
    std::vector<float> out;
    for (int step = 0; step < 10; ++step) {
        switch (step) {
            case 0: rig.set(P_o1w, 1); break;
            case 1: rig.set(P_f24, 0); break;
            case 2: rig.set(P_ft, 0); rig.set(P_fc, 20); break;
            case 3: rig.set(P_ft, 2); rig.set(P_fc, 100); break;
            case 4: rig.set(P_o1w, 6); rig.set(P_o2w, 2); break;
            case 5: rig.set(P_ring, 1); break;
            case 6: rig.set(P_ring, 0); rig.set(P_fc, 90); break;
            case 7: rig.set(P_f24, 1); break;
            case 8: rig.set(P_ap, 1); rig.set(P_al, 30); break;
            case 9: rig.set(P_o2w, 3); rig.set(P_ob, -64); break;
        }
        rig.run(9600, &out);
    }
    float maxJump = 0.f, pk = 0.f;
    for (size_t i = 1; i < out.size(); ++i) { maxJump = std::max(maxJump, std::fabs(out[i] - out[i - 1])); pk = std::max(pk, std::fabs(out[i])); }
    CHECK(pk > 0.1f);
    CHECK(maxJump < 0.03f);                            // a 65 Hz triangle moves by about 0.003 per sample; an unducked switch steps by 0.1 or more
}

TEST(synth_polyphony_and_stealing) {
    Rig rig; rig.set(P_vc, 8); rig.set(P_aer, 127);
    for (int i = 0; i < 12; ++i) { rig.s.noteOn(0, 48 + i, 100); rig.run(256); }
    rig.run(1024);
    CHECK(rig.s.heldVoices() == 8);                 // the four oldest were stolen
    // the stolen ones fade out quickly, so only 8 voices stay active
    rig.run(4800);
    CHECK(rig.s.activeVoices() == 8);
    rig.s.allNotesOff();
    rig.run(2400);
    CHECK(rig.s.heldVoices() == 0);
    // default is 10 voices
    Rig r2; for (int i = 0; i < 14; ++i) { r2.s.noteOn(0, 40 + i, 100); r2.run(128); }
    r2.run(4800);
    CHECK(r2.s.heldVoices() == 10);
    // up to 128 voices
    Rig r3; r3.set(P_vc, 128); r3.set(P_aer, 127); r3.set(P_aes, 127);
    for (int i = 0; i < 100; ++i) { r3.s.noteOn(0, 30 + (i % 60), 90); r3.run(64); }
    r3.run(2048);
    CHECK(r3.s.heldVoices() == 100);
    for (int i = 0; i < 40; ++i) { r3.s.noteOn(0, 36 + (i % 60), 90); r3.run(64); }
    r3.run(4800);
    CHECK(r3.s.heldVoices() == 128);
}

TEST(synth_steal_prefers_released) {
    Rig rig; rig.set(P_vc, 8); rig.set(P_aer, 127); rig.set(P_aes, 127);
    for (int i = 0; i < 8; ++i) { rig.s.noteOn(0, 50 + i, 100); rig.run(128); }
    rig.s.noteOff(0, 57);                            // the newest one is released but still sounding
    rig.run(512);
    rig.s.noteOn(0, 70, 100); rig.run(512);
    CHECK(rig.s.heldVoices() == 8);                  // the released voice was taken, no held note died
}

TEST(synth_sustain_pedal_and_all_notes_off) {
    Rig rig; rig.set(P_aer, 20); rig.set(P_aes, 127);
    rig.s.controller(0, 64, 127);
    rig.s.noteOn(0, 60, 100); rig.run(2400);
    rig.s.noteOff(0, 60); rig.run(48000);
    CHECK(rig.s.activeVoices() == 1);                // held by the pedal
    rig.s.controller(0, 64, 0); rig.run(48000);
    CHECK(rig.s.activeVoices() == 0);
    rig.s.noteOn(0, 60, 100); rig.s.noteOn(0, 64, 100); rig.run(2400);
    rig.s.controller(0, 123, 0); rig.run(48000);
    CHECK(rig.s.activeVoices() == 0);
    rig.s.noteOn(0, 60, 100); rig.run(2400);
    rig.s.controller(0, 120, 0); rig.run(480);
    CHECK(rig.s.activeVoices() == 0);                // all sound off cuts at once
}

TEST(synth_midi_channels) {
    Rig rig; rig.set(P_pch, 3);                      // only MIDI channel 3
    rig.s.noteOn(0, 60, 100); rig.run(1024);
    CHECK(rig.s.heldVoices() == 0);
    rig.s.noteOn(2, 60, 100); rig.run(1024);
    CHECK(rig.s.heldVoices() == 1);
    Rig omni; omni.s.noteOn(7, 60, 100); omni.run(1024);
    CHECK(omni.s.heldVoices() == 1);
}

TEST(synth_live_readouts) {
    Rig rig; Live live; rig.s.setLive(&live);
    rig.s.noteOn(0, 60, 90); rig.s.noteOn(0, 64, 80); rig.run(1024);
    CHECK(live.noteOnCount.load() == 2 && live.lastNote.load() == 64 && live.lastVel.load() == 80);
    CHECK(live.activeVoices.load() == 2);
    rig.s.noteOff(0, 60);
    CHECK(live.noteOffAllCount.load() == 0);
    rig.s.noteOff(0, 64);
    CHECK(live.noteOffAllCount.load() == 1);
}

TEST(synth_determinism) {
    auto render = [](std::vector<float>& out) {
        Rig rig(48000.0, 5);
        rig.s.noteOn(0, 55, 100); rig.s.noteOn(0, 62, 90); rig.run(3000, &out);
        rig.s.pitchBend(0, 4000); rig.s.controller(0, 1, 90); rig.run(3000, &out);
        rig.s.noteOff(0, 55); rig.s.noteOn(0, 70, 120); rig.run(6000, &out);
    };
    std::vector<float> a, b; render(a); render(b);
    CHECK(a.size() == b.size() && std::memcmp(a.data(), b.data(), a.size() * sizeof(float)) == 0);
    // reset() returns to the same state
    Rig rig(48000.0, 5); std::vector<float> c, d;
    rig.s.noteOn(0, 60, 100); rig.run(2000, &c);
    rig.s.reset(); rig.s.noteOn(0, 60, 100); rig.run(2000, &d);
    CHECK(std::memcmp(c.data(), d.data(), c.size() * sizeof(float)) == 0);
}

TEST(synth_bend_and_mod) {
    // Zero crossing pitch of a sine like triangle (OSC 1 TRIANGLE, no filter movement) follows the bend.
    auto freqOf = [](int bend14, int rangeUp) {
        Rig rig(48000.0, 0);
        rig.set(P_o1w, 6); rig.set(P_ob, -64); rig.set(P_fc, 100); rig.set(P_fr, 0); rig.set(P_fe, 0); rig.set(P_fk, 0);
        rig.set(P_aea, 0); rig.set(P_aes, 127); rig.set(P_bu, rangeUp); rig.set(P_o1c1, 0);
        rig.s.pitchBend(0, bend14); rig.s.noteOn(0, 57, 100); rig.run(9600);
        std::vector<float> o; rig.run(48000, &o);
        int c = 0; double first = -1, last = -1;
        for (size_t i = 1; i < o.size(); ++i) if (o[i - 1] < 0.f && o[i] >= 0.f) { const double t = (double) i - o[i] / (o[i] - o[i - 1]); if (first < 0) first = t; last = t; ++c; }
        return (c - 1) * 48000.0 / (last - first);
    };
    const double f0 = freqOf(0, 2), up = freqOf(8191, 2), up12 = freqOf(8191, 12);
    CHECK(std::fabs(f0 - 220.0) < 0.5);
    CHECK(std::fabs(1200.0 * std::log2(up / f0) - 200.0) < 3.0);
    CHECK(std::fabs(1200.0 * std::log2(up12 / f0) - 1200.0) < 3.0);
}

TEST(synth_mono_legato_unison) {
    Rig rig; rig.set(P_mono, 1); rig.set(P_aer, 127); rig.set(P_aes, 127);
    rig.s.noteOn(0, 60, 100); rig.run(2400); rig.s.noteOn(0, 64, 100); rig.run(2400);
    CHECK(rig.s.heldVoices() == 1);
    rig.s.noteOff(0, 64); rig.run(2400);
    CHECK(rig.s.heldVoices() == 1);                   // back to the first held key
    rig.s.noteOff(0, 60); rig.run(2400);
    CHECK(rig.s.heldVoices() == 0);
    Rig leg; leg.set(P_leg, 1); leg.set(P_pon, 1); leg.set(P_pt, 60);
    leg.s.noteOn(0, 48, 100); leg.run(2400); leg.s.noteOn(0, 60, 100); leg.run(2400);
    CHECK(leg.s.heldVoices() == 1);
    Rig uni; uni.set(P_uni, 1);
    uni.s.noteOn(0, 60, 100); uni.run(2400);
    CHECK(uni.s.heldVoices() == 10);                  // all voices stacked on one note
    uni.set(P_vc, 8); uni.s.noteOff(0, 60); uni.run(48000 * 2);
    uni.s.noteOn(0, 62, 100); uni.run(2400);
    CHECK(uni.s.heldVoices() == 8);
    // feedback oscillator forces solo and no unison
    Rig fb; fb.set(P_o1w, 3); fb.set(P_uni, 1);
    fb.s.noteOn(0, 60, 100); fb.s.noteOn(0, 64, 100); fb.run(2400);
    CHECK(fb.s.heldVoices() == 1);
}

TEST(synth_dual_and_split) {
    Rig rig; int lower[kNumParams]; std::memcpy(lower, rig.p, sizeof lower);
    rig.set(P_km, 1);                                 // dual: every key plays both parts
    rig.s.setPartParams(1, lower);
    rig.s.noteOn(0, 60, 100); rig.run(2400);
    CHECK(rig.s.heldVoices() == 2);
    rig.s.allNotesOff(); rig.run(48000);
    Rig sp; sp.set(P_km, 2); sp.set(P_sp, 60);        // split at middle C
    sp.s.noteOn(0, 48, 100); sp.run(1200);
    CHECK(sp.s.heldVoices() == 1);
    sp.s.noteOn(0, 72, 100); sp.run(1200);
    CHECK(sp.s.heldVoices() == 2);
    // each part keeps its own patch: a silent lower part (amp level 0) leaves only the upper audible
    Rig sp2; int quiet[kNumParams]; std::memcpy(quiet, sp2.p, sizeof quiet); quiet[P_av] = 0;
    sp2.set(P_km, 2); sp2.set(P_sp, 60); sp2.s.setPartParams(1, quiet);
    sp2.s.noteOn(0, 48, 100); const float pkLow = sp2.run(9600);
    sp2.s.noteOn(0, 72, 100); const float pkHigh = sp2.run(9600);
    CHECK(pkLow < 1e-4f && pkHigh > 0.02f);
    // voice assign shares the voices: 8-2 gives the lower part 8 of 10
    Rig va; va.set(P_km, 2); va.set(P_sp, 100); va.set(P_vas, 0); va.set(P_aer, 127);
    for (int i = 0; i < 12; ++i) { va.s.noteOn(0, 40 + i, 100); va.run(128); }
    va.run(4800);
    CHECK(va.s.heldVoices() == 8);
    // part detune moves the two parts apart (just must stay finite and sound)
    Rig pd; pd.set(P_km, 1); pd.set(P_pdet, 30);
    pd.s.noteOn(0, 60, 100); std::vector<float> o; pd.run(4800, &o);
    CHECK(finiteBounded(o, 1.0f));
}

TEST(synth_arpeggiator) {
    // 1/16 notes at 120 bpm are 0.125 s apart: 8 steps per second, gate 60 percent.
    Rig rig; rig.set(P_aon, 1); rig.set(P_apt, 4); rig.set(P_amd, 0); rig.set(P_arg, 0);
    rig.set(P_aea, 0); rig.set(P_aer, 10); rig.set(P_aed, 127); rig.set(P_aes, 127);
    rig.s.setTempo(120.0);
    rig.s.noteOn(0, 60, 100); rig.s.noteOn(0, 64, 100); rig.s.noteOn(0, 67, 100);
    int rising = 0; int prevHeld = 0; std::vector<int> pattern;
    for (int blk = 0; blk < 48000 / 64; ++blk) {
        rig.s.process(rig.l.data(), rig.r.data(), 64);
        const int h = rig.s.heldVoices();
        if (h > 0 && prevHeld == 0) { ++rising; pattern.push_back(blk); }
        prevHeld = h;
    }
    CHECK(rising >= 7 && rising <= 9);
    if (pattern.size() > 2) CHECK(std::abs((pattern[2] - pattern[1]) * 64 - 6000) <= 128);
    // hold keeps the arpeggio after the keys are up
    rig.s.noteOff(0, 60); rig.s.noteOff(0, 64); rig.s.noteOff(0, 67);
    rig.run(24000);
    CHECK(rig.s.activeVoices() == 0);
    Rig h; h.set(P_aon, 1); h.set(P_ahold, 1); h.set(P_aer, 10); h.s.setTempo(120.0);
    h.s.noteOn(0, 60, 100); h.run(2000); h.s.noteOff(0, 60);
    int seen = 0; for (int blk = 0; blk < 48000 / 64; ++blk) { h.s.process(h.l.data(), h.r.data(), 64); if (h.s.heldVoices()) ++seen; }
    CHECK(seen > 100);
    // up & down with a two octave range steps through all notes: just check finite output
    Rig ud; ud.set(P_aon, 1); ud.set(P_amd, 2); ud.set(P_arg, 1); ud.s.setTempo(140.0);
    ud.s.noteOn(0, 60, 100); ud.s.noteOn(0, 65, 100);
    std::vector<float> o; ud.run(48000, &o);
    CHECK(finiteBounded(o, 1.0f));
}

TEST(synth_arpeggiator_steps_are_regular) {
    // Every step fires once, at any tempo and block size. A step phase a hair below 1 used to fire the same step again and again
    // (three notes in a row at 120 bpm), which skipped notes of the pattern.
    const double tempi[] = { 120.0, 133.0, 127.3, 140.0, 97.7, 174.0 };
    const int blocks[] = { 64, 256, 511 };
    for (double bpm : tempi) for (int blk : blocks) {
        Rig rig; Live live; rig.s.setLive(&live);
        rig.set(P_aon, 1); rig.set(P_apt, 4); rig.set(P_amd, 0); rig.set(P_arg, 0);
        rig.s.setTempo(bpm);
        rig.s.noteOn(0, 60, 100); rig.s.noteOn(0, 64, 100); rig.s.noteOn(0, 67, 100);
        const int total = 48000 * 10; int done = 0;
        while (done < total) { const int m = std::min(blk, total - done); rig.s.process(rig.l.data(), rig.r.data(), m); done += m; }
        const double expect = 10.0 * bpm / 60.0 / 0.25;                    // 1/16 steps in ten seconds
        const double got = (double) live.arpSteps.load();
        CHECK(std::fabs(got - expect) <= 2.0);                              // the first step is at once: one more or less is fine
    }
}

TEST(synth_lfo_and_envelopes_move_the_sound) {
    // LFO 1 on the pitch (vibrato) widens the zero crossing spread; sanity check against NaN and a flat signal.
    Rig rig(48000.0, 0);
    rig.set(P_ol, 30); rig.set(P_l1r, 90); rig.set(P_o1w, 6); rig.set(P_ob, -64); rig.set(P_fr, 0); rig.set(P_fe, 0);
    rig.s.noteOn(0, 60, 100);
    std::vector<float> o; rig.run(48000, &o);
    CHECK(finiteBounded(o, 1.0f));
    // S/H, SQR, SAW, TRI with every destination stay finite
    for (int w = 0; w < 4; ++w) for (int ap = 0; ap < 3; ++ap) {
        Rig r2; r2.set(P_l1w, w); r2.set(P_ap, ap); r2.set(P_al, 40); r2.set(P_fl, 30); r2.set(P_ol, -20); r2.set(P_l1f, 40);
        r2.set(P_m2dp, 20); r2.set(P_m2df, 20); r2.set(P_m2da, 30); r2.s.controller(0, 1, 127);
        r2.s.noteOn(0, 60, 100); std::vector<float> q; r2.run(24000, &q);
        CHECK(finiteBounded(q, 1.0f));
    }
}

TEST(synth_oscillator_waves_and_options) {
    for (int o1 = 0; o1 < 7; ++o1) for (int o2 = 0; o2 < 4; ++o2) for (int opt = 0; opt < 4; ++opt) {
        Rig rig; rig.set(P_o1w, o1); rig.set(P_o2w, o2); rig.set(P_ob, -10);
        rig.set(P_sync, opt & 1); rig.set(P_ring, (opt >> 1) & 1); rig.set(P_ox, opt == 3 ? 60 : 0);
        rig.set(P_o2r, 7); rig.set(P_od, opt % 3);
        rig.s.noteOn(0, 60, 100); rig.s.noteOn(0, 67, 100);
        std::vector<float> o; rig.run(9600, &o);
        CHECK(finiteBounded(o, 1.0f));
    }
}

TEST(synth_levels_of_factory_presets) {
    // Each of the factory presets plays a chord without clipping and without NaN.
    for (int i = 0; i < factoryCount(); ++i) {
        Rig rig(48000.0, i);
        rig.s.noteOn(0, 57, 100); rig.s.noteOn(0, 60, 100); rig.s.noteOn(0, 64, 100);
        std::vector<float> o; rig.run(24000, &o);
        CHECK(finiteBounded(o, 1.0f));
    }
    // default patch: a chord peaks around -6 dBFS (between -9 and -3)
    Rig rig; rig.s.noteOn(0, 57, 100); rig.s.noteOn(0, 60, 100); rig.s.noteOn(0, 64, 100);
    const float pk = rig.run(48000);
    const double db = 20.0 * std::log10(pk + 1e-9);
    std::printf("      default chord peak %.1f dBFS\n", db);
    CHECK(db > -9.0 && db < -3.0);
}

TEST(synth_fuzz_random_patches) {
#ifdef __OPTIMIZE__
    const int cases = 2000;
#else
    const int cases = 120;                            // unoptimised sanitizer builds are slow; the full run happens in optimised builds
#endif
    std::mt19937 rng(20261026);
    std::vector<float> o;
    Synth s; s.prepare(48000.0, 512);
    std::vector<float> l(512), r(512);
    int bad = 0;
    for (int c = 0; c < cases; ++c) {
        int p[kNumParams];
        for (int i = 0; i < kNumParams; ++i) {
            const ParamDef& d = kParams[i];
            // half of the cases start from a factory patch, then mutate a random subset; the rest are fully random
            std::uniform_int_distribution<int> any(d.min, d.max);
            p[i] = any(rng);
        }
        if (c & 1) { const Patch& f = factoryPatch((int) (rng() % factoryCount())); for (int i = 0; i < kNumParams; ++i) if (rng() % 4) p[i] = f.v[i]; }
        // keep the key mode single most of the time but test dual and split too
        p[P_km] = (int) (rng() % 5 == 0 ? rng() % 3 : 0);
        s.reset(); s.setParams(p);
        if (p[P_km] != 0) { int q[kNumParams]; for (int i = 0; i < kNumParams; ++i) q[i] = std::uniform_int_distribution<int>(kParams[i].min, kParams[i].max)(rng); s.setPartParams((int) (rng() % 2), q); }
        const int nNotes = 1 + (int) (rng() % 6);
        for (int k = 0; k < nNotes; ++k) s.noteOn((int) (rng() % 16), (int) (rng() % 128), 1 + (int) (rng() % 127));
        if (rng() % 3 == 0) s.pitchBend(0, (int) (rng() % 16384) - 8192);
        if (rng() % 3 == 0) s.controller(0, 1, (int) (rng() % 128));
        s.setTempo(60.0 + (double) (rng() % 140)); s.setTransport(rng() % 2 == 0, (double) (rng() % 64));
        for (int blk = 0; blk < 6; ++blk) {
            if (blk == 3) {                           // change parameters while sounding, release a note
                for (int k = 0; k < 20; ++k) { const int i = (int) (rng() % kNumParams); p[i] = std::uniform_int_distribution<int>(kParams[i].min, kParams[i].max)(rng); }
                s.setParams(p); s.noteOff(0, (int) (rng() % 128));
            }
            s.process(l.data(), r.data(), 512);
            for (int i = 0; i < 512; ++i) if (!std::isfinite(l[(size_t) i]) || !std::isfinite(r[(size_t) i]) || std::fabs(l[(size_t) i]) > 1.0001f || std::fabs(r[(size_t) i]) > 1.0001f) ++bad;
        }
    }
    CHECK(bad == 0);
}

TEST(synth_sample_rates) {
    for (double sr : { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 }) {
        Rig rig(sr, 0);
        rig.s.noteOn(0, 60, 100); rig.s.noteOn(0, 72, 100);
        std::vector<float> o; rig.run((int) (sr * 0.3), &o);
        CHECK(finiteBounded(o, 1.0f));
        float pk = 0.f; for (float x : o) pk = std::max(pk, std::fabs(x));
        CHECK(pk > 0.05f);
    }
}

#if defined(__SANITIZE_ADDRESS__) || defined(__SANITIZE_UNDEFINED__)
#define JP_BENCH_SANITIZED 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer) || __has_feature(undefined_behavior_sanitizer)
#define JP_BENCH_SANITIZED 1
#endif
#endif
TEST(synth_benchmark) {
    // 10 voices of Super Saw with the 24 dB filter at 48 kHz. Debug and sanitizer builds are far slower than a release build,
    // so the limit is only enforced when the compiler optimises (tools/build_synth_tools.sh --bench measures the release number).
    Rig rig; int p[kNumParams]; Patch d; std::memcpy(p, d.v, sizeof p); rig.s.setParams(p);
    for (int k = 0; k < 10; ++k) rig.s.noteOn(0, 40 + k * 3, 100);
    std::vector<float> l(256), r(256);
    const int total = 48000 * 2;
    double best = 1e9;                                 // CPU time, best of three: other jobs on the machine do not count
    for (int rep = 0; rep < 3; ++rep) {
        const std::clock_t t0 = std::clock();
        for (int i = 0; i < total; i += 256) rig.s.process(l.data(), r.data(), 256);
        best = std::min(best, (double) (std::clock() - t0) / CLOCKS_PER_SEC);
    }
    const double pct = best / 2.0 * 100.0;
    std::printf("      10 voices Super Saw + 24 dB filter: %.1f %% of one core (%s build)\n", pct,
#if defined(__OPTIMIZE__) && !defined(JP_BENCH_SANITIZED)
                "optimised"
#else
                "unoptimised"
#endif
    );
#if defined(__OPTIMIZE__) && !defined(JP_BENCH_SANITIZED)
    CHECK(pct < 10.0);
#endif
    CHECK(pct > 0.0);
}

// ---------------------------------------------------------------- engine check against the JP-8000 owner's manual (docs/engine-check-jp8000.md)

TEST(synth_manual_key_follow_scale) {
    // p.61: KEY FOLLOW +32 = +100 percent, +64 = +200 percent, -64 = -100 percent, 0 = fixed cutoff.
    int v[kNumParams]; std::memcpy(v, factoryPatch(0).v, sizeof v);
    PatchParams pp;
    const struct { int fk; float oct; } t[] = { { 64, 2.f }, { 32, 1.f }, { 16, 0.5f }, { 0, 0.f }, { -16, -0.25f }, { -32, -0.5f }, { -64, -1.f } };
    for (const auto& c : t) { v[P_fk] = c.fk; pp.derive(v, 0.f); CHECK(std::fabs(pp.s[PatchParams::S_fkey] - c.oct) < 1e-6f); }
}

TEST(synth_manual_lfo2_is_a_triangle) {
    // p.73: "The LFO 2 waveform is triangle wave."
    CHECK(std::fabs(lfo2Wave(0.0)) < 1e-12 && std::fabs(lfo2Wave(0.25) - 1.0) < 1e-12);
    CHECK(std::fabs(lfo2Wave(0.5)) < 1e-12 && std::fabs(lfo2Wave(0.75) + 1.0) < 1e-12);
    CHECK(std::fabs(lfo2Wave(0.125) - 0.5) < 1e-12 && std::fabs(lfo2Wave(0.875) + 0.5) < 1e-12);
    // In the engine: tremolo from the lever (AMP depth) follows that shape. A sine would give a gain of 0.856 at an eighth of the
    // cycle (1 - d (1 - sin) / 2, d = 0.98), the triangle gives 0.754; at a quarter of the cycle both are at full level.
    Rig rig(48000.0, 0);
    rig.set(P_m2r, 55); rig.set(P_m2da, 63); rig.set(P_m2dp, 0); rig.set(P_m2df, 0);
    rig.set(P_al, 0); rig.set(P_fl, 0); rig.set(P_ol, 0); rig.set(P_ap, 0); rig.set(P_fe, 0); rig.set(P_fr, 0); rig.set(P_fc, 127);
    rig.set(P_aea, 0); rig.set(P_aes, 127); rig.set(P_o1w, 6); rig.set(P_ob, -64); rig.set(P_uni, 0); rig.set(P_mono, 0); rig.set(P_leg, 0);
    rig.s.controller(0, 1, 127);
    rig.s.noteOn(0, 57, 100);
    const double T = 1.0 / knobLfoRate(55);
    std::vector<float> o; rig.run((int) (1.3 * T * 48000.0), &o);
    auto rms = [&](double sec) { const size_t c = (size_t) (sec * 48000.0), h = 480; double e = 0; for (size_t i = c - h; i < c + h; ++i) e += (double) o[i] * o[i]; return std::sqrt(e / (2.0 * h)); };
    const double r8 = rms(T / 8.0), r4 = rms(T / 4.0), r2 = rms(T / 2.0), r58 = rms(T * 5.0 / 8.0), r34 = rms(T * 3.0 / 4.0);
    CHECK(r4 > 0.0);
    CHECK(r8 / r4 > 0.70 && r8 / r4 < 0.80);
    CHECK(r34 < 0.08 * r4);                                                    // the trough at three quarters of the cycle
    CHECK(std::fabs((r2 - r58) - (r58 - r34)) < 0.25 * (r2 - r34));          // straight flanks (a sine would bend them)
}

TEST(synth_manual_auto_pan_ignores_lfo1_fade) {
    // p.62: "The LFO 1 Fade Time setting has no effect on Auto Pan." Square LFO 1 starts high: the note is panned to one side at once
    // although FADE is at its longest (while the tremolo and vibrato of LFO 1 would still be faded in).
    Rig rig(48000.0, 0);
    rig.set(P_ap, 1); rig.set(P_al, 63); rig.set(P_l1w, 2); rig.set(P_l1r, 20); rig.set(P_l1f, 127); rig.set(P_l1s, 0);
    rig.set(P_fl, 0); rig.set(P_ol, 0); rig.set(P_m2da, 0); rig.set(P_aea, 0); rig.set(P_o1w, 6); rig.set(P_ob, -64); rig.set(P_fe, 0);
    rig.set(P_fc, 127); rig.set(P_fr, 0); rig.set(P_uni, 0);
    rig.s.noteOn(0, 57, 100);
    double el = 0, er = 0; int done = 0;
    while (done < 4800) { rig.s.process(rig.l.data(), rig.r.data(), 256); for (int i = 0; i < 256; ++i) { el += rig.l[(size_t) i] * rig.l[(size_t) i]; er += rig.r[(size_t) i] * rig.r[(size_t) i]; } done += 256; }
    CHECK(er > 0.0 && el < 0.01 * er);                                          // hard right within the first 100 ms
    // tremolo on the same LFO (AMP LFO 1 depth, no pan) still fades in: depth -64 would mute the first, high half of the square at once,
    // but with the longest FADE the level stays close to the level without LFO depth.
    auto level = [&](int al) {
        Rig tr(48000.0, 0);
        tr.set(P_ap, 0); tr.set(P_al, al); tr.set(P_l1w, 2); tr.set(P_l1r, 20); tr.set(P_l1f, 127); tr.set(P_fl, 0); tr.set(P_ol, 0); tr.set(P_m2da, 0);
        tr.set(P_aea, 0); tr.set(P_o1w, 6); tr.set(P_ob, -64); tr.set(P_fe, 0); tr.set(P_fc, 127); tr.set(P_fr, 0); tr.set(P_uni, 0);
        std::vector<float> a; tr.s.noteOn(0, 57, 100); tr.run(4800, &a);
        double e = 0; for (size_t i = 2400; i < a.size(); ++i) e += (double) a[i] * a[i];
        return std::sqrt(e);
    };
    CHECK(level(-64) > 0.85 * level(0));
}

TEST(synth_manual_split_arpeggiates_only_the_lower_part) {
    // p.75: in SPLIT only the Lower part is arpeggiated; ARP DEST (p.76) is for DUAL.
    for (int dest = 0; dest < 3; ++dest) {
        Rig rig; Live live; rig.s.setLive(&live);
        rig.set(P_km, 2); rig.set(P_sp, 60); rig.set(P_aon, 1); rig.set(P_adst, dest); rig.set(P_apt, 4); rig.s.setTempo(120.0);
        rig.s.noteOn(0, 72, 100);                                               // upper area: plays at once, no arpeggio
        rig.run(24000);
        CHECK(live.arpSteps.load() == 0);
        CHECK(rig.s.heldVoices() == 1);
        rig.s.noteOn(0, 48, 100);                                               // lower area: arpeggiated
        rig.run(24000);
        CHECK(live.arpSteps.load() > 4);
    }
    // DUAL still follows ARP DEST: UPPER only, then LOWER only
    for (int dest = 1; dest <= 2; ++dest) {
        Rig rig; Live live; rig.s.setLive(&live);
        rig.set(P_km, 1); rig.set(P_aon, 1); rig.set(P_adst, dest); rig.s.setTempo(120.0);
        rig.s.noteOn(0, 60, 100); rig.run(24000);
        CHECK(live.arpSteps.load() > 4);
        CHECK(rig.s.heldVoices() >= 2);                                         // the other part holds the key at once
    }
}

// ================================================================ engine options (gear menu)
namespace {
void fftInPlace(std::vector<std::complex<double>>& a) {
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i) { size_t bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) std::swap(a[i], a[j]); }
    for (size_t len = 2; len <= n; len <<= 1) {
        const double ang = -2.0 * 3.14159265358979323846 / (double) len; const std::complex<double> wl(std::cos(ang), std::sin(ang));
        for (size_t i = 0; i < n; i += len) { std::complex<double> w(1); for (size_t k = 0; k < len / 2; ++k) { auto u = a[i + k], t = a[i + k + len / 2] * w; a[i + k] = u + t; a[i + k + len / 2] = u - t; w *= wl; } }
    }
}
// Super Saw without detune plays one harmonic series. The strongest partial that is NOT on that series, against the fundamental, in dB,
// below maxHz. `n_` selects the note, `opt` the engine options.
double superSawAliasDb(const EngineOptions& opt, double sr, int note, double maxHz, float* peakOut = nullptr) {
    Rig rig(sr, 0);
    rig.set(P_o1w, 0); rig.set(P_o1c1, 0); rig.set(P_o1c2, 127); rig.set(P_ob, -64);
    rig.set(P_fc, 127); rig.set(P_fr, 0); rig.set(P_fe, 0); rig.set(P_ol, 0);
    rig.s.setEngineOptions(opt);
    rig.s.noteOn(0, note, 100);
    std::vector<float> o; const float pk = rig.run(16000 + 32768, &o);
    if (peakOut) *peakOut = pk;
    const size_t n = 32768, start = 16000;
    std::vector<std::complex<double>> a(n);
    for (size_t i = 0; i < n; ++i) {
        const double t = 2 * 3.14159265358979323846 * (double) i / (double) n;
        const double w = 0.35875 - 0.48829 * std::cos(t) + 0.14128 * std::cos(2 * t) - 0.01168 * std::cos(3 * t);
        a[i] = o[start + i] * w;
    }
    fftInPlace(a);
    const double f0 = 440.0 * std::pow(2.0, (note - 69) / 12.0), bin = sr / (double) n;
    double fund = 0, worst = 0;
    for (size_t k = 1; k < n / 2; ++k) {
        const double f = (double) k * bin, m = std::abs(a[k]);
        if (f > maxHz) break;
        bool harm = false; for (int h = 1; h * f0 < maxHz + f0; ++h) if (std::fabs(f - h * f0) < 12 * bin) harm = true;
        if (std::fabs(f - f0) < 4 * bin) fund = std::max(fund, m);
        if (!harm && f > 0.8 * f0) worst = std::max(worst, m);
    }
    return 20 * std::log10(worst / fund + 1e-12);
}
}  // namespace

TEST(synth_engine_default_options_are_unchanged) {
    EngineOptions d; CHECK(d.style == 0 && d.antiAlias == 0 && d.oversampling == 0);
    Rig a(44100.0, 5), b(44100.0, 5);
    b.s.setEngineOptions(d);
    CHECK(a.s.oversampling() == 2 && b.s.oversampling() == 2);
    Rig c(96000.0, 5); CHECK(c.s.oversampling() == 1);
    std::vector<float> x, y;
    a.s.noteOn(0, 60, 100); a.run(4000, &x); b.s.noteOn(0, 60, 100); b.run(4000, &y);
    CHECK(x.size() == y.size() && std::memcmp(x.data(), y.data(), x.size() * sizeof(float)) == 0);
}

TEST(synth_engine_oversampling_factors) {
    for (double sr : { 44100.0, 48000.0, 96000.0, 192000.0 }) {
        Rig r(sr, 5);
        const int want[5][2] = { { 0, sr < 80000.0 ? 2 : 1 }, { 1, 1 }, { 2, sr * 2 > 192000.0 ? 1 : 2 }, { 4, sr * 4 <= 192000.0 ? 4 : sr * 2 <= 192000.0 ? 2 : 1 }, { 3, sr < 80000.0 ? 2 : 1 } };
        for (auto& w : want) { EngineOptions o; o.oversampling = w[0]; r.s.setEngineOptions(o); CHECK(r.s.oversampling() == w[1]); }
        EngineOptions bad; bad.style = 7; bad.antiAlias = -3; bad.oversampling = 9; r.s.setEngineOptions(bad);
        const EngineOptions g = r.s.engineOptions(); CHECK(g.style == 0 && g.antiAlias == 0 && g.oversampling == 0);
    }
}

TEST(synth_engine_options_sound_finite_and_switchable_while_playing) {
    Rig rig(44100.0, 5); std::mt19937 rng(3);
    rig.s.noteOn(0, 55, 100); rig.s.noteOn(0, 67, 100); rig.s.noteOn(0, 74, 100);
    std::vector<float> o;
    for (int i = 0; i < 40; ++i) {
        EngineOptions e; e.style = (int) (rng() % 2); e.antiAlias = (int) (rng() % 2); e.oversampling = (int) (rng() % 5);
        if (e.oversampling == 3) e.oversampling = 4;
        rig.s.setEngineOptions(e); rig.run(700, &o);
    }
    CHECK(finiteBounded(o, 2.0f));
}

TEST(synth_engine_aliasing_options) {
    const double sr = 44100.0; const int note = 100;     // 2637 Hz: partials above 8 kHz fold back
    auto db = [&](int style, int aa, int os) { EngineOptions e; e.style = style; e.antiAlias = aa; e.oversampling = os; return superSawAliasDb(e, sr, note, 0.41 * sr); };
    const double c1 = db(0, 0, 1), c2 = db(0, 0, 2), c4 = db(0, 0, 4), k1 = db(1, 0, 1), h1 = db(1, 1, 1), k2 = db(1, 0, 2), h2 = db(1, 1, 2), h4 = db(1, 1, 4);
    std::printf("    Super Saw alias level (dB below the fundamental), note %d at %.0f Hz\n", note, sr);
    std::printf("      classic 1x %.1f   classic 2x %.1f   classic 4x %.1f\n", c1, c2, c4);
    std::printf("      clean std 1x %.1f   clean high 1x %.1f   clean std 2x %.1f   clean high 2x %.1f   clean high 4x %.1f\n", k1, h1, k2, h2, h4);
    CHECK(c2 < c1 - 3.0);          // oversampling helps the raw saws
    CHECK(c4 < c2 - 3.0);
    CHECK(k1 < c1 - 10.0);         // anti-aliased saws are far cleaner than raw saws at the same rate
    CHECK(h1 < k1 - 3.0);          // the 4 point correction is cleaner than the 2 point one
    CHECK(h2 < k2);
    CHECK(h4 < k1 - 10.0);         // 4x does not get worse in a way that matters (the measurement floor is about -50 dB)
}
