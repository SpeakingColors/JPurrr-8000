// Filter TYPE (10 types), gentler resonance, and SAW HP (SOFT / STEEP): engine behaviour, defaults and SysEx export.
#include "test_util.h"
#include "jpurrr/patch.h"
#include "jpurrr/synth.h"
#include "jpurrr/preset_io.h"
#include "../core/src/dsp/synth_dsp.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>
using namespace jpurrr;

namespace {
std::vector<float> render(int ft, int f24, int fc, int fr, int note, int o1w = 0, int hp = 0, int blocks = 60) {
    Synth s; s.prepare(48000.0, 512);
    int p[kNumParams]; std::memcpy(p, factoryPatch(0).v, sizeof p);
    p[P_o1w] = o1w; p[P_o1sw] = 0; p[P_o1hp] = hp; p[P_o1c1] = 99; p[P_o1c2] = 127; p[P_ob] = -64; p[P_ft] = ft; p[P_f24] = f24;
    p[P_fc] = fc; p[P_fr] = fr; p[P_fe] = 0; p[P_fk] = 0; p[P_fl] = 0; p[P_ol] = 0;
    p[P_qon] = 0; p[P_gon] = 0; p[P_xl] = 0; p[P_dl] = 0;
    s.setParams(p);
    std::vector<float> l(512), r(512), o;
    s.noteOn(0, note, 100);
    for (int b = 0; b < blocks; ++b) { s.process(l.data(), r.data(), 512); o.insert(o.end(), l.begin(), l.end()); }
    return o;
}
double rmsOf(const std::vector<float>& v, size_t from = 0) { double a = 0; for (size_t i = from; i < v.size(); ++i) a += (double) v[i] * v[i]; return std::sqrt(a / (double) (v.size() - from)); }
// impulse response of one filter type: how long it rings (energy of the last 100 ms against the first 100 ms)
double ringRatioDb(int type, bool p24, double r01, double hz) {
    dsp::VoiceFilter f; f.reset();
    const double fs = 48000.0, g = std::tan(dsp::kPi * hz / fs);
    double k = dsp::filterK(type, p24, r01);
    const bool damping = type == dsp::kScreamer || (type <= dsp::kPeak && !p24);
    k = damping ? k / dsp::highTame(hz) : k * dsp::highTame(hz);
    double e0 = 0, e1 = 0;
    for (int i = 0; i < 48000; ++i) {
        const float y = f.process(i == 0 ? 0.5f : 0.f, g, k, type, p24);
        if (i < 4800) e0 += (double) y * y;
        if (i >= 43200) e1 += (double) y * y;
    }
    return 10.0 * std::log10((e1 + 1e-30) / (e0 + 1e-30));
}
}  // namespace

TEST(filter_type_param_has_ten_types_and_lpf_default) {
    const int i = paramIndexById("ft");
    CHECK(i >= 0 && kParams[i].max == 9 && kParams[i].def == 2);
    const int h = paramIndexById("o1hp");
    CHECK(h >= 0 && kParams[h].max == 1 && kParams[h].def == 0);
    Patch p; p.reset(); CHECK(p.v[i] == 2 && p.v[h] == 0);
}

TEST(filter_every_type_is_finite_and_sane) {
    for (int t = 0; t < 10; ++t)
        for (int s24 = 0; s24 < 2; ++s24)
            for (int fr : { 0, 64, 127 })
                for (int note : { 36, 84 }) {
                    const auto o = render(t, s24, 80, fr, note, 0, 0, 30);
                    bool finite = true; float pk = 0; for (float x : o) { if (!std::isfinite(x)) finite = false; pk = std::fmax(pk, std::fabs(x)); }
                    if (!finite || pk > 1.0f) std::printf("  type %d 24dB %d res %d note %d: finite %d peak %.3f\n", t, s24, fr, note, (int) finite, pk);
                    CHECK(finite && pk <= 1.0f);
                    if (t != 9) CHECK(rmsOf(o, 4096) > 1e-4);   // makes sound (COMB at low cutoff can be quiet, checked below)
                }
    CHECK(rmsOf(render(9, 1, 80, 64, 48), 4096) > 1e-4);
}

TEST(filter_jp_types_never_ring_on_their_own_at_full_resonance) {
    // Owner rule: a Super Saw synth, not an acid synth. HPF, BPF, LPF, NOTCH, PEAK at the top of the knob decay away.
    for (int t = 0; t <= 4; ++t)
        for (int s24 = 0; s24 < 2; ++s24)
            for (double hz : { 300.0, 2000.0, 8000.0 }) {
                const double r = ringRatioDb(t, s24 != 0, 1.0, hz);
                if (r > -60.0) std::printf("  type %d 24dB %d %g Hz: ring %.1f dB\n", t, s24, hz, r);
                CHECK(r < -60.0);
            }
}

TEST(filter_resonance_below_the_knee_is_unchanged) {
    // Earlier patches with low and middle resonance sound the same: the old laws hold below about 80 % of the knob.
    for (double r : { 0.0, 0.25, 0.5, 0.7 }) {
        CHECK(std::fabs(dsp::ladderK(r) - 4.6 * std::pow(r, 1.8)) < 1e-9);
        const double old = 2.0 * std::pow(1.0 - r, 1.3);
        CHECK(std::fabs(dsp::svfK(r) - old) < 0.002);
    }
    CHECK(dsp::ladderK(1.0) < 3.8 && dsp::svfK(1.0) > 0.12);
    CHECK(dsp::highTame(1000.0) == 1.0 && dsp::highTame(12000.0) < 0.71 && dsp::highTame(5000.0) < 1.0);
}

TEST(filter_notch_cuts_and_peak_boosts_at_the_cutoff) {
    for (int s24 = 0; s24 < 2; ++s24) {
        const double hz = 1000.0, fs = 48000.0, g = std::tan(dsp::kPi * hz / fs);
        auto gainAt = [&](int type, double f) {
            dsp::VoiceFilter v; v.reset(); double a = 0, b = 0;
            for (int i = 0; i < 24000; ++i) { const float x = 0.05f * (float) std::sin(2 * dsp::kPi * f * i / fs); const float y = v.process(x, g, s24 ? dsp::ladderK(0) : dsp::svfK(0), type, s24 != 0); if (i > 12000) { a += (double) x * x; b += (double) y * y; } }
            return 10 * std::log10(b / a);
        };
        CHECK(gainAt(dsp::kNotch, 1000.0) < -15.0);
        CHECK(std::fabs(gainAt(dsp::kNotch, 100.0)) < 2.0);
        CHECK(gainAt(dsp::kPeak, 1000.0) > 4.0);
        CHECK(std::fabs(gainAt(dsp::kPeak, 100.0)) < 2.0);
    }
}

TEST(saw_hp_steep_cuts_more_rumble_below_the_note) {
    // Energy far below the fundamental (detuned saw beating) by a long one pole low pass at 30 Hz.
    auto lowBand = [](const std::vector<float>& v) { double z = 0, e = 0; for (size_t i = 0; i < v.size(); ++i) { z += 0.0039 * (v[i] - z); if (i > 8192) e += z * z; } return e; };
    const auto soft = render(2, 1, 127, 0, 48, 0, 0), steep = render(2, 1, 127, 0, 48, 0, 1);
    CHECK(lowBand(steep) < lowBand(soft));
    const double a = rmsOf(soft, 8192), b = rmsOf(steep, 8192);
    CHECK(std::fabs(20 * std::log10(b / a)) < 3.0);   // same loudness, tighter low end
    const auto tri = render(2, 1, 127, 0, 48, 6, 0), tri2 = render(2, 1, 127, 0, 48, 6, 1);
    bool same = tri.size() == tri2.size(); for (size_t i = 0; same && i < tri.size(); ++i) same = tri[i] == tri2[i];
    CHECK(same);                                      // only the SUPER SAW is touched
}

TEST(filter_extra_types_export_as_lpf_with_a_warning) {
    Patch p; p.reset(); p.name = "Flt test"; p.v[paramIndexById("ft")] = 8; p.v[paramIndexById("o1hp")] = 1;
    const auto r = savePatchAsSysexEditBuffer(p, 17, SysexModel::JP8000);
    CHECK(r.ok);
    bool wft = false, whp = false;
    for (const auto& w : r.warnings) { if (w.find("Filter types") != std::string::npos) wft = true; if (w.find("SAW HP") != std::string::npos) whp = true; }
    CHECK(wft && whp);
    const auto back = loadPresetFile(r.bytes.data(), r.bytes.size(), "t.syx");
    CHECK(back.ok && !back.patches.empty() && back.patches[0].v[paramIndexById("ft")] == 2);
    Patch q; q.reset(); q.name = "plain";
    const auto r2 = savePatchAsSysexEditBuffer(q, 17, SysexModel::JP8000);
    bool any = false; for (const auto& w : r2.warnings) if (w.find("Filter types") != std::string::npos || w.find("SAW HP") != std::string::npos) any = true;
    CHECK(r2.ok && !any);
}
