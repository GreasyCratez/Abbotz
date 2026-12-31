// The engine and the plugin, measured. Every line that says "ok"/"FAIL" is a limit; the numbers go into docs/DESIGN.md.
#define ABBOTZ_NO_ENTRY
#include "../src/Abbotz.cpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <array>
#include <functional>
#include <memory>
using namespace am;
static int fails = 0;
static void check(bool ok, const char* what) { std::printf("  %s  %s\n", ok ? "ok  " : "FAIL", what); if (!ok) ++fails; }
static const float kSr = 44100;
static uint32_t rs = 7;
static float noise() { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return float(int32_t(rs)) * 4.6566129e-10f; }
using Src = std::function<float(int)>;
static Src sine(float hz, float a = .3f) { return [=](int i) { return a * float(std::sin(6.283185307179586 * double(hz) * i / double(kSr))); }; }
static Src hiss(float a = .2f) { return [=](int) { return a * noise(); }; }
static Src quiet() { return [](int) { return 0.f; }; }
static float rms(const std::vector<float>& v, size_t from = 0) { double s = 0; for (size_t i = from; i < v.size(); i++) s += double(v[i]) * v[i]; return float(std::sqrt(s / double(v.size() - from + 1e-9))); }
static float peak(const std::vector<float>& v) { float p = 0; for (float x : v) p = std::max(p, std::fabs(x)); return p; }
static float db(float x) { return 20 * std::log10(x + 1e-9f); }
// lone steps: the second difference against the median of its neighbourhood (handbook, "Click tests that can see clicks")
static int steps(const std::vector<float>& v) {
    std::vector<float> d(v.size(), 0.f);
    for (size_t i = 1; i + 1 < v.size(); i++) d[i] = std::fabs(v[i + 1] - 2 * v[i] + v[i - 1]);
    int k = 0;
    for (size_t i = 220; i + 220 < d.size(); i++) {
        if (d[i] <= .0006f) continue;
        std::vector<float> m(d.begin() + i - 220, d.begin() + i + 220);
        std::nth_element(m.begin(), m.begin() + 220, m.end());
        if (d[i] / (m[220] + 1e-6f) > 6) { if (getenv("DBG") && k < 4) std::printf("      at %zu: d2 %.5f ratio %.1f\n", i, d[i], d[i] / (m[220] + 1e-6f)); k++; i += 220; }
    }
    return k;
}
static float freq(const std::vector<float>& v, size_t a, size_t b) {
    double first = -1, last = -1; int n = 0;
    for (size_t i = a + 1; i < b; i++) if (v[i - 1] <= 0 && v[i] > 0) { const double x = i - 1 + v[i - 1] / (v[i - 1] - v[i]); if (first < 0) first = x; else n++; last = x; }
    return n > 0 ? float(n * double(kSr) / (last - first)) : 0;
}
static void fft(std::vector<double>& re, std::vector<double>& im) {
    const size_t n = re.size();
    for (size_t i = 1, j = 0; i < n; i++) { size_t bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) { std::swap(re[i], re[j]); std::swap(im[i], im[j]); } }
    for (size_t len = 2; len <= n; len <<= 1) {
        const double a = -6.283185307179586 / double(len);
        for (size_t i = 0; i < n; i += len) for (size_t k = 0; k < len / 2; k++) {
            const double c = std::cos(a * double(k)), s = std::sin(a * double(k)), ur = re[i + k], ui = im[i + k];
            const double vr = re[i + k + len / 2] * c - im[i + k + len / 2] * s, vi = re[i + k + len / 2] * s + im[i + k + len / 2] * c;
            re[i + k] = ur + vr; im[i + k] = ui + vi; re[i + k + len / 2] = ur - vr; im[i + k + len / 2] = ui - vi;
        }
    }
}
// long-term power spectrum, Hann frames of 8192
static std::vector<double> power(const std::vector<float>& v, size_t from = 4096) {
    const size_t N = 8192; std::vector<double> p(N / 2, 0); int k = 0;
    for (size_t at = from; at + N <= v.size(); at += N / 2, k++) {
        std::vector<double> re(N), im(N, 0);
        for (size_t i = 0; i < N; i++) re[i] = v[at + i] * (.5 - .5 * std::cos(6.283185307179586 * double(i) / N));
        fft(re, im);
        for (size_t i = 0; i < N / 2; i++) p[i] += re[i] * re[i] + im[i] * im[i];
    }
    for (double& x : p) x /= std::max(1, k);
    return p;
}
// a run of the whole plugin
struct Rig {
    Abbotz p; std::vector<float> l, r; int t = 0; bool keepInput = false; std::vector<float> il;
    Rig() { p.prepare(kSr, 128); }
    void set(int i, float v) { p.set(i, v); }
    void wetOnly() { set(pMix, 100); set(pBalance, 100); set(pVoice, 0); set(pFeedback, 0); set(pPing, 0); set(pMod, 0); }
    void run(float sec, const Src& src, bool keepIt = true, int block = 128) {
        std::vector<float> a(block), b(block);
        for (int left = int(sec * kSr); left > 0; left -= block) {
            const int n = std::min(block, left);
            for (int i = 0; i < n; i++) a[i] = b[i] = src(t++);
            if (keepInput) il.insert(il.end(), a.begin(), a.begin() + n);
            const float* ip[] = {a.data(), b.data()}; float* op[] = {a.data(), b.data()};
            mpc::ProcessContext c; c.inputs = ip; c.outputs = op; c.numInputs = c.numOutputs = 2; c.numFrames = n; c.sampleRate = kSr;
            c.transport.valid = c.transport.tempoValid = true; c.transport.bpm = 120;
            p.process(c);
            if (keepIt) { l.insert(l.end(), a.begin(), a.begin() + n); r.insert(r.end(), b.begin(), b.begin() + n); }
        }
    }
    void clear() { l.clear(); r.clear(); il.clear(); }
};
static float rmsAt(const std::vector<float>& v, float from, float to) { double s = 0; size_t a = size_t(from * kSr), b = std::min(v.size(), size_t(to * kSr)); for (size_t i = a; i < b; i++) s += double(v[i]) * v[i]; return float(std::sqrt(s / double(b - a + 1e-9))); }
static int firstOver(const std::vector<float>& v, size_t from, float th) { for (size_t i = from; i < v.size(); i++) if (std::fabs(v[i]) > th) return int(i); return -1; }
static Src burst(float sec, float a = .4f) { return [=](int i) { return i < int(sec * kSr) ? a * noise() : 0.f; }; }
// pink-ish noise
static Src pink(float a = .25f) { auto st = std::make_shared<std::array<float, 3>>(); return [=](int) { auto& z = *st; const float w = noise(); z[0] = .99765f * z[0] + w * .099046f; z[1] = .963f * z[1] + w * .2965164f; z[2] = .57f * z[2] + w * 1.0526913f; return a * .35f * (z[0] + z[1] + z[2] + w * .1848f); }; }
// the power near hz (+-3 %)
static double band(const std::vector<double>& p, double hz) { double s = 0; for (size_t i = size_t(hz * .97 * 8192 / kSr); i <= size_t(hz * 1.03 * 8192 / kSr) + 1; i++) s = std::max(s, p[i]); return s; }

int main()
{
    std::printf("-- time\n");
    for (float msw : {1.f, 10.f, 100.f, 437.f, 1000.f, 10000.f}) {
        Rig g; g.wetOnly(); g.set(pTime, 25 * std::log10(msw));
        g.run(.02f, quiet(), false);
        g.run(msw / 1000 + .3f, [&](int i) { return i == int(.02f * kSr) / 128 * 128 ? 0.f : 0.f; }, false);
        g.clear(); const int at = g.t;
        g.run(msw / 1000 + .2f, [=](int i) { return i == at ? .5f : 0.f; });
        // skip the dry click: Mix 100 has no dry
        const int k = firstOver(g.l, 0, .03f);
        std::printf("      asked %.1f ms, got %.1f ms\n", msw, k * 1000.f / kSr);
        check(k >= 0 && std::fabs(k * 1000.f / kSr - msw) < std::max(1.f, msw * .01f), "echo arrives on time");
    }
    {
        Rig g; g.wetOnly(); g.set(pSync, 1); g.set(pTime, 100.f - 100.f * 6.5f / kDivs); g.run(.2f, quiet(), false); g.clear(); const int at = g.t;
        g.run(1, [=](int i) { return i == at ? .5f : 0.f; });
        check(std::fabs(firstOver(g.l, 0, .03f) * 1000.f / kSr - 500) < 3, "Sync 1/4 at 120 BPM = 500 ms");
    }
    std::printf("-- reverse\n");
    {
        // a rising ramp of pitch comes back falling
        Rig g; g.wetOnly(); g.set(pReverse, 1); g.set(pTime, 25 * std::log10(1000.f));
        auto ph = std::make_shared<double>(0);
        g.run(3, [=](int i) { const double hz = 200 + 300 * std::min(3.0, i / double(kSr)); *ph += 6.283185307179586 * hz / kSr; return .3f * float(std::sin(*ph)); });
        const float a = freq(g.l, size_t(2.15f * kSr), size_t(2.25f * kSr)), b = freq(g.l, size_t(2.3f * kSr), size_t(2.4f * kSr));
        std::printf("      reversed sweep %.0f -> %.0f Hz\n", a, b);
        check(peak(g.l) > .05f && b < a, "Reverse plays backwards");
    }
    std::printf("-- ping pong\n");
    for (float pp : {0.f, 100.f}) {
        Rig g; g.wetOnly(); g.set(pPing, pp); g.set(pFeedback, 50); g.set(pTime, 25 * std::log10(200.f)); g.run(.2f, quiet(), false); g.clear(); const int at = g.t;
        g.run(.6f, [=](int i) { return i >= at && i < at + 400 ? .4f * noise() : 0.f; });
        const float l1 = rmsAt(g.l, .19f, .22f), r1 = rmsAt(g.r, .19f, .22f), l2 = rmsAt(g.l, .39f, .42f), r2 = rmsAt(g.r, .39f, .42f);
        std::printf("      ping %.0f: 1st %.4f/%.4f 2nd %.4f/%.4f\n", pp, l1, r1, l2, r2);
        if (pp > 50) check(l1 > 5 * r1 && r2 > 5 * l2, "full ping-pong alternates sides"); else check(std::fabs(db(l1) - db(r1)) < 1, "centred");
    }
    std::printf("-- formants\n");
    for (int h = 0; h < 2; h++) for (int v = 0; v < 5; v++) {
        Rig g; g.wetOnly(); g.set(pVoice, 100); g.set(pCharacter, h ? 100.f : 0.f); g.set(pVowel, v * 25.f); g.set(pTime, 0); g.set(pGlide, 0);
        g.run(.3f, hiss(.1f), false); g.run(3, hiss(.1f));
        const auto p = power(g.l);
        const Formant* f = formants(h, v);
        const double f1 = band(p, f[0].f), f2 = band(p, f[1].f), between = band(p, std::sqrt(f[2].f * 1.0 * f[1].f) > f[1].f * 1.25 ? f[1].f * 1.3 : f[1].f * 1.4);
        const double above = band(p, 7000);
        // where the strongest point in 200..1000 Hz sits
        // smoothed over a sixth of an octave: the ensemble's comb ripple is not a formant
        auto sm = [&](size_t i) { double s = 0; const size_t a = size_t(i * .944), b = size_t(i * 1.059) + 1; for (size_t k = a; k <= b; k++) s += p[k]; return s / double(b - a + 1); };
        size_t best = 0; double top = -1; for (size_t i = size_t(200 * 8192 / kSr); i < size_t(1000 * 8192 / kSr); i++) { const double v2 = sm(i); if (v2 > top) { top = v2; best = i; } }
        const double pk = best * double(kSr) / 8192;
        std::printf("      %s %s: F1 table %.0f, measured %.0f Hz; F2 %.0f at %+.1f dB to F1; 7 kHz %+.1f dB\n", h ? "high" : "low ", kVowel[v], f[0].f, pk, f[1].f, 10 * std::log10(f2 / f1), 10 * std::log10(above / f1));
        (void)between;
        check(std::fabs(pk / f[0].f - 1) < .09, "first formant within 9 % of the table");
        check(above < f1 * .05, "far bands are down");
    }
    std::printf("-- level across vowels and characters\n");
    {
        for (float ch : {0.f, 50.f, 100.f}) {
            float lo = 99, hi = -99;
            std::printf("      char %3.0f:", ch);
            for (int v = 0; v < 5; v++) {
                rs = 7; Rig g; g.wetOnly(); g.set(pVoice, 100); g.set(pCharacter, ch); g.set(pVowel, v * 25.f); g.set(pTime, 0);
                auto src = pink(); g.run(.3f, src, false); g.run(3, src);
                const float d = db(rms(g.l)); lo = std::min(lo, d); hi = std::max(hi, d); std::printf(" %.1f", d);
            }
            std::printf("  spread %.1f dB\n", hi - lo);
            check(hi - lo < 2.2f, "vowels within about 2 dB");
        }
        rs = 7; Rig g; g.wetOnly(); g.set(pTime, 0); auto src = pink(); g.run(3, src);
        rs = 7; Rig q; q.wetOnly(); q.set(pTime, 0); q.set(pVoice, 100); auto s2 = pink(); q.run(3, s2);
        std::printf("      Voice 100 against Voice 0: %+.1f dB\n", db(rms(q.l)) - db(rms(g.l)));
        check(std::fabs(db(rms(q.l)) - db(rms(g.l))) < 3.5f, "Voice does not change the level much");
    }
    std::printf("-- attacks, Auto Vowel, Fluctuate\n");
    {
        auto notes = [](int i) { const float t = float(i % int(kSr * .5f)) / kSr; return t < .3f ? .35f * std::min(1.f, t * 300) * float(std::sin(6.283 * 220 * t)) * std::exp(-t * 4) : 0.f; };
        Rig g; g.run(4, notes);
        std::printf("      8 notes: %d triggers\n", g.p.engine.look.triggers);
        check(g.p.engine.look.triggers == 8, "one trigger per note");
        Rig c; auto chord = [](int i) { float x = 0; for (float f : {220.f, 261.63f, 329.63f}) x += .12f * float(std::sin(6.283185307 * f * i / kSr)); return x * std::min(1.f, i / 2000.f); };
        c.run(1, chord); const int first = c.p.engine.look.triggers; c.run(6, chord);
        std::printf("      held chord: %d then %d more\n", first, c.p.engine.look.triggers - first);
        check(c.p.engine.look.triggers == first && first <= 1, "no triggers on a held chord");
        Rig a; a.set(pAuto, 1); int changes = 0, lastV = 0;
        for (int k = 0; k < 8; k++) { a.run(.5f, [&](int i) { return notes(i); }, false); if (a.p.engine.look.vowelNow != lastV) changes++; lastV = a.p.engine.look.vowelNow; }
        std::printf("      Auto Vowel: %d changes in 8 notes\n", changes);
        check(changes >= 7, "a new vowel at each attack");
        Rig f; f.set(pFluct, 1); f.set(pFluctRange, 60); float lo = 99, hi = 0;
        for (int k = 0; k < 12; k++) { f.run(.5f, notes, false); lo = std::min(lo, f.p.engine.look.delaySec); hi = std::max(hi, f.p.engine.look.delaySec); }
        std::printf("      Fluctuate: %.3f .. %.3f s over 12 phrases\n", lo, hi);
        check(hi / lo > 1.5f && f.p.engine.look.jumps == 12, "each phrase jumps the time");
        const float held = f.p.engine.look.delaySec; f.run(2, quiet(), false);
        check(f.p.engine.look.delaySec == held, "and holds it");
    }
    std::printf("-- clicks (one quiet sine, every control stepped)\n");
    {
        const int list[] = {pMix, pBalance, pTime, pFeedback, pVoice, pVowel, pMod, pGrind, pMacro, pOn, pHold, pReverse, pCharacter, pGlide, pDecay, pMixMode, pPreHalf, pGrains, pAuto, pFluct,
                            pFreeze, pTails, pSync, pPing, pPreDelay, pGrainAmt, pLowCut, pHighCut, pDuck, pWidth, pLevel};
        const char* const nm[] = {"Mix", "Balance", "Time", "Feedback", "Voice", "Vowel", "Mod", "Grind", "Macro", "Engage", "Hold", "Reverse", "Character", "Glide", "Decay", "Mix Mode", "Pre Half", "Grains", "Auto", "Fluct",
                                  "Freeze", "Tails", "Sync", "Ping", "Predelay", "Grain Amt", "Low Cut", "High Cut", "Duck", "Width", "Wet Level"};
        int bad = 0, k = 0;
        for (int i : list) {
            Rig g; g.set(dFeedback, 30); g.set(dVowel, 60); g.set(pMix, 50);
            const Src s = sine(180, .12f);
            const float was = g.p.param(i).toPlain(g.p.getNormalised(i));
            const float to = g.p.param(i).toPlain(g.p.getNormalised(i) > .5f ? .15f : .85f);
            g.run(1.0f, s, false);
            g.run(1.5f, s);
            int still = steps(g.l); g.clear();
            g.set(i, to); g.run(1.0f, s, false); g.run(1.5f, s); still = std::max(still, steps(g.l)); g.clear();     // standing still at either end
            g.set(i, was); g.run(1.0f, s, false);
            for (int n = 0; n < 6; n++) { g.set(i, n & 1 ? was : to); g.run(.25f, s); }
            const int c = steps(g.l);
            if (c > still + still / 8) { /* Decay: its own stairs are the effect */ std::printf("      %s: %d lone steps (standing still %d)\n", nm[k], c, still); bad++; }
            k++;
        }
        check(bad == 0, "no clicks from any control");
    }
    {
        const char* const nm[] = {"Shuffle", "Sour", "Drag", "Stuck Rev", "No Room", "Howl", "Invert", "Bend"};
        int bad = 0;
        for (int k = 0; k < 8; k++) {
            Rig g; g.set(dFeedback, 30); g.set(pMix, 50); g.set(pReverse, k == 3); g.set(pMacro, 40); g.set(bBend, k < 7);
            const Src s = sine(180, .12f);
            g.run(1.0f, s, false); g.run(1.5f, s); int still = steps(g.l); g.clear();
            const int i = bShuffle + k;
            if (k == 7) for (int j = bShuffle; j < bBend; j++) g.set(j, 70);
            g.set(i, k < 7 ? 70.f : 1.f); g.run(1.0f, s, false); g.run(1.5f, s); still = std::max(still, steps(g.l)); g.clear();
            for (int n = 0; n < 6; n++) { g.set(i, n & 1 ? (k < 7 ? 70.f : 1.f) : 0.f); g.run(.25f, s); }
            const int c = steps(g.l);
            if (c > still + still / 8) { std::printf("      %s: %d lone steps (standing still %d)\n", nm[k], c, still); bad++; }
        }
        check(bad == 0, "no clicks from any bend");
    }
    std::printf("-- Macro\n");
    {
        auto render = [](bool depths, float macro) { rs = 7; Rig g; g.set(pAuto, 0); g.set(pGrains, 1); if (depths) for (int i = dMix; i <= fFluct; i++) g.set(i, i >= fReverse ? 40.f : 70.f); g.set(pMacro, macro); g.run(2, burst(.6f)); return g.l; };
        const auto a = render(false, 0), b = render(true, 0), c = render(true, 100);
        check(a == b, "Macro at zero = bit-identical to the patch");
        check(!(a == c), "Macro up changes the sound");
        Rig g; g.set(dFeedback, 50); g.set(fReverse, 50); g.set(pRamp, 100.f / 3 * std::log10(50.f));      // 1 s
        g.set(pHold, 1); g.run(.5f, quiet()); const float half = g.p.macro; g.run(.7f, quiet()); const float full = g.p.macro;
        check(std::fabs(half - .5f) < .03f && full == 1 && g.p.last.reverse && std::fabs(g.p.last.feedback - .95f) < .001f, "Hold rises over the Ramp time, depth and flip act");
        g.set(pHold, 0); g.run(1.1f, quiet());
        check(g.p.macro == 0 && !g.p.last.reverse && std::fabs(g.p.last.feedback - .45f) < .001f && g.p.param(pFeedback).toPlain(g.p.getNormalised(pFeedback)) == 45, "release falls; stored values unchanged");
    }
    std::printf("-- bypass, Bend off, cuts, Input mode, Tails\n");
    {
        Rig g; g.keepInput = true; g.set(pOn, 0); g.run(1, hiss(.5f));
        g.clear(); g.run(1, hiss(.5f));
        check(g.l == g.il, "off = bit-exact");
        auto render = [](bool bent) { rs = 7; Rig g; if (bent) for (int i = bShuffle; i < bBend; i++) g.set(i, 90); g.run(2, burst(.6f)); return g.l; };
        check(render(false) == render(true), "Bend off = bit-identical");
        Rig c; c.wetOnly(); c.set(pLowCut, 100); c.set(pHighCut, 100); c.set(pTime, 0); c.run(2, pink());
        Rig d; d.wetOnly(); d.set(pTime, 0); d.run(2, pink());
        std::printf("      both cuts closed: %.1f dB\n", db(rms(c.l, 8000)) - db(rms(d.l, 8000)));
        check(db(rms(c.l, 8000)) - db(rms(d.l, 8000)) < -26, "both closed = almost silent");
        Rig in; in.set(pMixMode, 1); in.set(pMix, 0); in.keepInput = true; in.run(1, hiss(.2f));
        check(in.l == in.il, "Input mode at 0: the dry alone, full");
        Rig t; t.wetOnly(); t.set(pFeedback, 60); t.run(1, burst(.5f)); t.set(pOn, 0); t.clear(); t.run(1, quiet());
        const float kept = rms(t.l);
        Rig u; u.wetOnly(); u.set(pFeedback, 60); u.set(pTails, 0); u.run(1, burst(.5f)); u.set(pOn, 0); u.clear(); u.run(1, quiet());
        check(kept > .01f && rmsAt(u.l, .2f, 1) < 1e-4f, "Tails rings on; without it silent");
    }
    std::printf("-- pre-delay, grains, decay, grind, freeze\n");
    {
        Rig g; g.wetOnly(); g.set(pBalance, 0); g.set(pPreHalf, 1); g.set(pTime, 25 * std::log10(1000.f)); g.run(.3f, quiet(), false); g.clear(); const int at = g.t;
        g.run(1.5f, [=](int i) { return i == at ? .9f : 0.f; });
        const int k = firstOver(g.l, 0, .002f);
        std::printf("      room starts %.0f ms after (half of 1 s + shortest line 30 ms)\n", k * 1000.f / kSr);
        check(k * 1000.f / kSr > 500 && k * 1000.f / kSr < 560, "Pre Half = half the delay time");
        auto pitch = [](bool on) { rs = 7; Rig g; g.wetOnly(); g.set(pBalance, 0); g.set(pFeedback, 50); g.set(pGrains, on); g.set(pGrainAmt, 100); g.run(4, sine(440, .3f)); return power(g.l, size_t(kSr)); };
        const auto on = pitch(true), off = pitch(false);
        std::printf("      880 Hz %+.0f dB, 660 Hz %+.0f dB over no grains\n", 10 * std::log10(band(on, 880) / band(off, 880)), 10 * std::log10(band(on, 660) / band(off, 660)));
        check(band(on, 880) > 30 * band(off, 880) && band(on, 660) > 30 * band(off, 660), "grains jump an octave and a fifth");
        for (float hz : {12000.f, 14000.f, 17000.f}) {
            auto run = [&](float f) { rs = 7; Rig g; g.wetOnly(); g.set(pBalance, 0); g.set(pFeedback, 30); g.set(pGrains, 1); g.set(pGrainAmt, 100); g.run(3, sine(f, .3f)); return power(g.l, size_t(kSr)); };
            const auto a = run(hz), ref = run(1000);
            double worst = 0; for (size_t i = 20; i < a.size(); i++) if (std::fabs(i * double(kSr) / 8192 - hz) > 300) worst = std::max(worst, a[i]);
            const double top = *std::max_element(ref.begin(), ref.end());
            std::printf("      grain folding from %.0f Hz: %.0f dB\n", hz, 10 * std::log10(worst / top));
            check(10 * std::log10(worst / top) < -50, "pitched-up reads are band-limited (50 dB)");
        }
        Rig d; d.set(pDecay, 100); d.wetOnly(); d.run(1, burst(1)); d.run(2, quiet(), false); d.clear(); d.run(2, quiet());
        check(peak(d.l) < 2e-4f, "no crackle without input");
        Rig gr; gr.wetOnly(); gr.set(pTime, 0); gr.set(pGrind, 100); gr.run(2, sine(110, .3f)); Rig cl; cl.wetOnly(); cl.set(pTime, 0); cl.run(2, sine(110, .3f));
        std::printf("      Grind 100 level %+.1f dB\n", db(rms(gr.l, 8000)) - db(rms(cl.l, 8000)));
        check(std::fabs(db(rms(gr.l, 8000)) - db(rms(cl.l, 8000))) < 5, "Grind keeps the level near");
        Rig fz; fz.wetOnly(); fz.set(pBalance, 50); fz.set(pFeedback, 50); fz.run(1.5f, pink()); fz.set(pFreeze, 1); fz.run(2, quiet(), false); fz.clear(); fz.run(1, quiet()); const float a = rms(fz.l); fz.run(28, quiet(), false); fz.clear(); fz.run(1, quiet());
        std::printf("      freeze: %.1f dB then %.1f dB after 30 s\n", db(a), db(rms(fz.l)));
        check(rms(fz.l) > .003f && peak(fz.l) < .95f, "Freeze holds and stays bounded");
    }
    std::printf("-- runaway: everything up, 60 s\n");
    {
        Rig g; for (int i : {pFeedback, pVoice, pGrind, pDecay, pMod, pGrainAmt}) g.set(i, 100);
        g.set(pGrains, 1); g.set(pMix, 100); g.set(pLevel, 0); g.set(pWidth, 200); g.set(pTime, 25 * std::log10(120.f));
        g.run(2, burst(2, .9f), false);
        float top = 0; bool nan = false; float lastRms = 0;
        for (int s = 0; s < 60; s++) { if (s < 6 || s % 10 == 0) std::printf("      s %d: %.1f dB\n", s, db(lastRms)); g.clear(); g.run(1, quiet()); top = std::max(top, std::max(peak(g.l), peak(g.r))); for (float x : g.l) nan |= x != x; lastRms = rms(g.l); }
        std::printf("      peak %.2f, level after 60 s %.1f dB\n", top, db(lastRms));
        check(!nan && top < 1.0f, "bounded, never NaN");
        check(lastRms > .01f, "self-oscillates at full Feedback");
        Rig q; q.wetOnly(); q.set(pFeedback, 60); q.set(pBalance, 50); q.run(1, burst(.5f)); q.run(20, quiet(), false); q.clear(); q.run(1, quiet());
        check(rms(q.l) < 1e-3f, "at moderate Feedback it dies away");
    }
    std::printf("-- loud then quiet, preset picks\n");
    {
        Rig g; const Src s = sine(200, .15f); int bad = 0;
        g.run(1, s, false);
        for (int k = 0; k < g.p.numPrograms(); k++) { g.clear(); g.run(.3f, s); g.p.setProgram(k); g.run(.6f, s); float top = 0; for (size_t i = 1; i < g.l.size(); i++) top = std::max(top, std::fabs(g.l[i] - g.l[i - 1])); if (top > .12f) { std::printf("      %d %s: step %.2f\n", k, g.p.programName(k), top); bad++; } }
        check(bad == 0, "preset picks do not click");
    }
    {
        auto wetDb = [](bool loudFirst) {
            rs = 7; Rig g; g.wetOnly(); g.set(pVoice, 65); g.set(pBalance, 55); g.set(pFeedback, 45); g.set(pTime, 50);
            if (loudFirst) g.run(3, pink(.8f), false);
            g.run(6, pink(.03f), false); g.keepInput = true; g.run(3, pink(.03f));
            return db(rms(g.l)) - db(rms(g.il));
        };
        const float a = wetDb(false), b = wetDb(true);
        std::printf("      wet against input, quiet %+.1f dB, quiet after loud %+.1f dB\n", a, b);
        check(std::fabs(a - b) < 1, "loud playing does not change the level of what follows");
        Rig d; d.wetOnly(); d.set(pDuck, 100); d.run(2, pink(.3f)); Rig e; e.wetOnly(); e.run(2, pink(.3f));
        std::printf("      Duck 100: %+.1f dB\n", db(rms(d.l, 20000)) - db(rms(e.l, 20000)));
        check(db(rms(d.l, 20000)) - db(rms(e.l, 20000)) < -10, "Duck");
        auto side = [](float w) { Rig g; g.wetOnly(); g.set(pVoice, 80); g.set(pWidth, w); g.run(2, pink()); float s2 = 0; for (size_t i = 0; i < g.l.size(); i++) s2 = std::max(s2, std::fabs(g.l[i] - g.r[i])); return s2; };
        check(side(0) < 1e-4f && side(100) > .005f, "Width 0 = mono");
        Rig gl; gl.set(pGlide, 100); gl.run(.2f, quiet()); gl.set(pVowel, 100); gl.run(.2f, quiet()); const float early = gl.p.engine.look.vowelPos; gl.run(6, quiet());
        Rig st; st.set(pGlide, 0); st.set(pVowel, 30); st.run(.3f, quiet());
        std::printf("      Glide 100: vowel %.2f after 0.2 s, %.2f later; steps: 30 -> %.2f\n", early, gl.p.engine.look.vowelPos, st.p.engine.look.vowelPos);
        check(early > .1f && early < 3 && gl.p.engine.look.vowelPos > 3.9f && std::fabs(st.p.engine.look.vowelPos - 1) < .01f, "Glide smooths; 0 steps between vowels");
    }
    {
        Rig g; g.set(pGrains, 1); g.set(pFeedback, 80); g.set(pReverse, 1); g.set(pGrind, 40); g.set(pDecay, 40);
        double best = 1e9;
        for (int k = 0; k < 5; k++) { g.clear(); const auto a = std::chrono::steady_clock::now(); g.run(4, hiss()); best = std::min(best, std::chrono::duration<double>(std::chrono::steady_clock::now() - a).count()); }
        std::printf("-- CPU: %.2f %% of one core (best of 5)\n", best / 4 * 100);
        check(best / 4 < .04, "CPU under 4 % of a PC core");
        size_t bytes = size_t(1 << 20) * 8 + size_t(1 << 18) * 4 + size_t(1 << 17) * 4;
        std::printf("-- memory: about %.0f MB of buffers at 44.1 kHz (int sizes, same on 32-bit)\n", bytes / 1048576.0);
    }
    std::printf("%s: %d failures\n", fails ? "FAIL" : "PASS", fails);
    return fails ? 1 : 0;
}
