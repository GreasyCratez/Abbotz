// am_engine.h - Abbotz: a stereo delay and a room that feed each other, sung through vowel formant filters.
// No allocation outside prepare(). SPDX-License-Identifier: MIT
//
//   in -> Grind -> Decay -+-> delay (1 ms .. 10 s; reverse; ping-pong) <-> room (pre-delay, octave / fifth grains)
//                         +-> room
//   delay + room (Balance) -> vowel formants (low / high voices) + choir ensemble -> low cut, high cut -> Width, Duck
//   out = dry * Mix law + wet
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace am {

constexpr int kChunk = 16;
constexpr float kPi = 3.14159265358979f;
inline float clampf(float x, float lo, float hi) { return x < hi ? (x > lo ? x : lo) : hi; }
// untouched up to `from`, then bends towards from + room; never NaN
inline float ceiling(float x, float from, float room) {
    const float a = std::fabs(x);
    if (!(a > from)) return x == x ? x : 0.f;
    const float o = a - from, y = from + room * o / (o + room);
    return x > 0 ? y : -y;
}
inline float hermite(float ym, float y0, float y1, float y2, float f) {
    const float c1 = .5f * (y1 - ym), c2 = ym - 2.5f * y0 + 2 * y1 - .5f * y2, c3 = .5f * (y2 - ym) + 1.5f * (y0 - y1);
    return ((c3 * f + c2) * f + c1) * f + y0;
}
inline float timeSec(float v) { return .001f * std::pow(10000.f, clampf(v * .01f, 0, 1)); }
inline float lowCutHz(float v) { return 20.f * std::pow(150.f, v); }
inline float highCutHz(float v) { return 20000.f * std::pow(.01f, v); }
inline float rampSec(float v) { return .02f * std::pow(1000.f, v); }
inline float glideSec(float v) { return v <= 0 ? .012f : .03f * std::pow(60.f, v); }
constexpr int kDivs = 18;
inline float divBeats(int i) {
    static const float b[kDivs] = {6, 4, 3, 2, 4.f / 3, 1.5f, 1, 2.f / 3, .75f, .5f, 1.f / 3, .375f, .25f, 1.f / 6, .1875f, .125f, 1.f / 12, .0625f};
    return b[std::max(0, std::min(kDivs - 1, i))];
}
inline const char* divName(int i) {
    static const char* const n[kDivs] = {"1/1.", "1/1", "1/2.", "1/2", "1/2T", "1/4.", "1/4", "1/4T", "1/8.", "1/8", "1/8T", "1/16.", "1/16", "1/16T", "1/32.", "1/32", "1/32T", "1/64"};
    return n[std::max(0, std::min(kDivs - 1, i))];
}
// the Time knob: top = longest; synced it walks the divisions
inline int divOf(float v) { return std::min(kDivs - 1, std::max(0, int((100 - v) * .01f * kDivs))); }

// Textbook formants (bass and soprano tables, three bands each): frequency Hz, level dB, width Hz. Vowels A E I O U.
struct Formant { float f, db, bw; };
inline const Formant* formants(int high, int vowel) {
    static const Formant t[2][5][3] = {
        {{{600, 0, 60}, {1040, -7, 70}, {2250, -9, 110}},   {{400, 0, 40}, {1620, -12, 80}, {2400, -9, 100}},
         {{250, 0, 60}, {1750, -30, 90}, {2600, -16, 100}}, {{400, 0, 40}, {750, -11, 80}, {2400, -21, 100}},
         {{350, 0, 40}, {600, -20, 80}, {2400, -32, 100}}},
        {{{800, 0, 80}, {1150, -6, 90}, {2900, -32, 120}},  {{350, 0, 60}, {2000, -20, 100}, {2800, -15, 120}},
         {{270, 0, 60}, {2140, -12, 90}, {2950, -26, 100}}, {{450, 0, 70}, {800, -11, 80}, {2830, -22, 100}},
         {{325, 0, 50}, {700, -16, 60}, {2700, -35, 170}}}};
    return t[high][vowel];
}

struct Settings {
    float mix = .4f;                       // 0 dry .. .5 both full .. 1 wet
    float balance = .5f;                   // 0 room only .. 1 delay only
    float time = 66, feedback = .4f, voice = .5f, character = .5f, vowel = 0, glide = .5f;   // time 0..100, vowel 0..4
    float mod = .2f, grind = 0, decay = 0, lowCut = 0, highCut = 0, pingPong = .3f, preDelayMs = 20, grainAmt = .6f, fluctRange = .5f;
    float duck = 0, width = 1, level = 1, bpm = 120;
    bool on = true, reverse = false, grains = false, autoVowel = false, fluct = false, inputMode = false, preHalf = false,
         freeze = false, tails = true, sync = false;
    float bShuffle = 0, bSour = 0, bDrag = 0, bStuck = 0, bHole = 0, bHowl = 0;
};

struct Look { int triggers = 0, vowelNow = 0, jumps = 0; float delaySec = 0, fluct = 1, vowelPos = 0; };

struct Svf {                                   // TPT state variable filter
    float a1 = 0, a2 = 0, a3 = 0, k = 1, s1 = 0, s2 = 0;
    void set(float hz, float q, float fs) {
        const float g = std::tan(kPi * clampf(hz, 10, .45f * fs) / fs);
        k = 1 / q; a1 = 1 / (1 + g * (g + k)); a2 = g * a1; a3 = g * a2;
    }
    inline void tick(float x, float& band, float& low) {
        const float v3 = x - s2, v1 = a1 * s1 + a2 * v3, v2 = s2 + a2 * s1 + a3 * v3;
        s1 = 2 * v1 - s1; s2 = 2 * v2 - s2; band = v1; low = v2;
    }
    inline float bp(float x) { float b, l; tick(x, b, l); return k * b; }          // peak gain 1
    inline float lp(float x) { float b, l; tick(x, b, l); return l; }
    inline float hp(float x) { float b, l; tick(x, b, l); return x - k * b - l; }
    void clear() { s1 = s2 = 0; }
};

struct OnePole { float z = 0; inline float low(float g, float x) { z += g * (x - z); return z; } };

struct Line {                                  // a ring with fractional reads
    std::vector<float> v; int mask = 0;
    void size(int n) { int m = 1; while (m < n) m <<= 1; v.assign(size_t(m), 0.f); mask = m - 1; }
    void clear() { std::fill(v.begin(), v.end(), 0.f); }
    inline float at(int w, float d) const {
        const int i = int(d); const float f = d - float(i);
        if (f == 0.f) return v[size_t((w - i) & mask)];
        return hermite(v[size_t((w - i + 1) & mask)], v[size_t((w - i) & mask)], v[size_t((w - i - 1) & mask)], v[size_t((w - i - 2) & mask)], f);
    }
};

class Engine {
public:
    Look look;

    void prepare(float rate) {
        sr = clampf(rate, 8000, 192000);
        for (auto& l : dl) l.size(int(sr * 21.f));
        pre.size(int(sr * 5.2f));
        for (auto& c : ens) c.size(int(sr * .05f));
        grain.size(int(sr * 2.5f));
        static const float ms[8] = {29.7f, 37.1f, 41.1f, 43.7f, 53.3f, 61.9f, 71.3f, 83.9f};
        static const float ap[4] = {4.77f, 3.60f, 8.73f, 6.31f};
        for (int i = 0; i < 8; i++) { fdLen[i] = int(sr * ms[i] * .001f) | 1; fd[i].size(fdLen[i] + int(sr * .01f) + 4); }
        for (int i = 0; i < 4; i++) { apLen[i] = int(sr * ap[i] * .001f) | 1; apl[i].size(apLen[i] + 4); }
        // evenness: each vowel's make-up so that a pink input keeps its level
        for (int h = 0; h < 2; h++) for (int v = 0; v < 5; v++) {
            const Formant* f = formants(h, v);
            double p = 0; const int N = 400;
            for (int n = 0; n < N; n++) {
                const double hz = 80 * std::pow(75.0, (n + .5) / N);
                double re = 0, im = 0;
                for (int b = 0; b < 3; b++) for (int c = 0; c < 2; c++) {
                    const double f0 = f[b].f * (c ? 1.018 : .984), q = f0 / (f[b].bw * kWide), x = hz / f0;
                    const double dr = 1 - x * x, di = x / q, den = dr * dr + di * di;
                    const double a = .5 * amp(h, v, b) * ((b & 1) ? -1 : 1);
                    re += a * (x / q) * di / den; im += a * (x / q) * dr / den;
                }
                p += re * re + im * im;
            }
            makeup[h][v] = float(1.0 / std::sqrt(p / N + 1e-9));
        }
        for (int v = 0; v < 5; v++) {                 // low and high together: their bands add up differently per vowel
            double p = 0; const int N = 400;
            for (int n = 0; n < N; n++) {
                const double hz = 80 * std::pow(75.0, (n + .5) / N);
                double re = 0, im = 0;
                for (int h = 0; h < 2; h++) for (int b = 0; b < 3; b++) for (int c = 0; c < 2; c++) {
                    const Formant* f = formants(h, v);
                    const double f0 = f[b].f * (c ? 1.018 : .984), q = f0 / (f[b].bw * kWide), x = hz / f0;
                    const double dr = 1 - x * x, di = x / q, den = dr * dr + di * di;
                    const double a = .5 * amp(h, v, b) * ((b & 1) ? -1 : 1) * makeup[h][v];
                    re += a * (x / q) * di / den; im += a * (x / q) * dr / den;
                }
                p += re * re + im * im;
            }
            both[v] = float(1.0 / std::sqrt(p / N + 1e-9));
        }
        gsLo = onePole(140); gsHi = onePole(2800); bodyG = onePole(220);
        for (int k = 0; k < 4; k++) { static const float q[4] = {.5098f, .6013f, .9000f, 2.5629f}; glpQ[k] = q[k]; }
        reset();
    }

    void reset() {
        quietLines();
        for (int k = 0; k < 4; k++) { glp[k].clear(); glp[k].set(7500, glpQ[k], sr); }
        flushing = 0; wf = 0; gNext = gWait = 0; revK = 0; revLen = revOld = int(sr * .5f);
        for (auto& f : hp) f.clear();
        for (auto& f : lc) f.clear();
        for (auto& f : hc) f.clear();
        for (auto& c : bank) for (auto& h : c) for (auto& b : h) for (auto& f : b) f.clear();
        for (auto& f : body) f.z = 0;
        for (auto& c : ens) c.clear();
        for (auto& f : loopLp) f.z = 0;
        for (auto& f : loopHp) f.z = 0;
        for (auto& f : gShelf) f.z = 0;
        for (auto& f : gShelf2) f.z = 0;
        w = wp = we = wg = 0; fresh = true; lfo = vib = dragPh = 0; rs = 0x2468ace1;
        envF = envS = envD = peak = 0; armT = 0; armed = true; lull = 0; heldVowel = 0; fluct = fluctPre = 1; vpos = 0; hpos = .5f;
        crackle = crackEnv = holdL = holdR = holdPh = 0; sat1[0] = sat1[1] = 0; sat0[0] = sat0[1] = 1; gate = 1; stuckLeft = 0; holeT = 0; holeG = 1; holeW = 1;
        dA = dB = 0; xf = 1; dry = 1; wetG = send = 0; duckG = 1; look = Look();
    }

    // A preset was picked: what is still ringing belongs to the old sound. Fades out over a few ms, then starts clean.
    void flush() { if (!fresh) flushing = 1; }

    void process(const Settings& panel, const float* inL, const float* inR, float* outL, float* outR, int n) {
        for (int at = 0; at < n;) {
            const int m = std::min(n - at, kChunk);
            chunk(panel, inL + at, inR + at, outL + at, outR + at, m);
            at += m;
        }
    }

private:
    static constexpr float kWide = 1.6f;       // formant widths widened so it reads as several singers
    static float amp(int h, int v, int b) { return std::pow(10.f, formants(h, v)[b].db * .05f * .7f); }

    float sr = 44100, makeup[2][5]{}, both[5]{};
    Line dl[2], pre, grain, fd[8], apl[4], ens[2];
    int fdLen[8]{}, apLen[4]{};
    int w = 0, wp = 0, wf = 0, wg = 0, we = 0, flushing = 0;
    bool fresh = true;
    Svf hp[2], lc[2], hc[2], bank[2][2][3][2], glp[4];
    OnePole body[2], loopLp[2], loopHp[2], damp[8], gShelf[2], gShelf2[2];
    float lfo = 0, vib = 0, dragPh = 0;
    uint32_t rs = 1;
    float envF = 0, envS = 0, envD = 0, peak = 0;
    int armT = 0, lull = 0;
    bool armed = true;
    int heldVowel = 0;
    float fluct = 1, fluctPre = 1, vpos = 0, hpos = .5f;
    float crackle = 0, crackEnv = 0, holdL = 0, holdR = 0, holdPh = 0, sat1[2]{}, sat0[2]{1, 1};
    float gate = 1, holeG = 1, holeW = 1, dA = 0, dB = 0, xf = 1;
    int stuckLeft = 0, holeT = 0;
    int revK = 0, revLen = 4410, revOld = 4410;
    float fbOutL = 0, fbOutR = 0, rvL = 0, rvR = 0;
    struct Grain { float pos = 0, inc = 2, ph = 1, dph = 0, pan = .5f; } gr[4];
    int gNext = 0, gWait = 0;
    float gOut[2]{};
    // smoothed
    float dry = 1, wetG = 0, send = 0, gDel = 0, gRev = 0, fbD = 0, voiceG = 0, grindG = 0, decayG = 0, ping = 0, preS = 0, modD = 0, lvl = 1,
          widthS = 1, bsh = 0, bso = 0, bho = 0, rtS = 1, preT = 0, duckS = 0, duckG = 1, fbX = 0, lcHz = 20, hcHz = 20000, onG = 1, inG = 1, frz = 0, revMix = 0, grG = 0;

    float rnd() { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return float(int32_t(rs)) * 4.6566129e-10f; }
    float onePole(float hz) const { return 1 - std::exp(-6.2831853f * std::min(hz, .45f * sr) / sr); }

    void quietLines() {
        for (auto& l : dl) l.clear();
        pre.clear(); grain.clear();
        for (auto& f : fd) f.clear();
        for (auto& f : apl) f.clear();
        for (auto& f : damp) f.z = 0;
        for (auto& f : glp) f.clear();
        for (auto& g : gr) g.ph = 1;
        fbOutL = fbOutR = rvL = rvR = gOut[0] = gOut[1] = 0;
        age = 0;
    }
    int age = 0;                               // samples written since the lines were last emptied
    // The long lines are not wiped (21 s of stereo at once would stall the audio thread): anything older than `age` reads as 0.
    inline float dread(int c, float d) const {
        const float left = float(age) - d - 4;
        if (left <= 0) return 0;
        const float x = dl[c].at(w, d);
        return left < 256 ? x * left / 256 : x;
    }

    void detect(const float* inL, const float* inR, int n, const Settings& s) {
        const float aF = onePole(120), rF = onePole(9), aS = onePole(6);
        for (int i = 0; i < n; i++) {
            const float x = .5f * (std::fabs(inL[i]) + std::fabs(inR[i]));
            envF += (x > envF ? aF : rF) * (x - envF);
            envS += aS * (envF - envS);
            envD += (x > envD ? aF : onePole(2)) * (x - envD);
            peak = std::max(envF, peak * (1 - 1.f / (sr * 1.2f)));
            // armed again only after a short break: the level has fallen well under the last peak
            if (envF < std::max(.012f, peak * .28f)) { if (++lull > int(sr * .04f)) armed = true; } else lull = 0;
            if (armed && envF > .025f && envF > envS * 1.5f) {
                armed = false; lull = 0; look.triggers++; peak = envF;
                onPhrase(s);
            }
        }
    }
    void onPhrase(const Settings& s) {
        int v = heldVowel;
        v = (v + 1 + int(std::fabs(rnd()) * 3.999f)) % 5;
        heldVowel = v;
        if (s.fluct) {
            const float r = rnd();
            fluct = std::pow(2.f, r * 2.f * s.fluctRange);
            fluctPre = std::pow(2.f, rnd() * s.fluctRange);
            look.jumps++;
        }
    }

    void chunk(const Settings& s, const float* inL, const float* inR, float* outL, float* outR, int n) {
        const float inv = 1.f / float(n);
        auto slew = [&](float& v, float to, float ms) { const float g = fresh ? 1.f : 1 - std::exp(-float(n) / (sr * ms * .001f)); v += g * (to - v); if (std::fabs(to - v) < 1e-5f) v = to; };
        detect(inL, inR, n, s);
        if (!s.fluct) { fluct = 1; fluctPre = 1; }

        // ---- the delay time and its two read heads ---------------------------------------------------------------
        float sec = timeSec(s.time);
        if (s.sync) sec = 60.f / clampf(s.bpm, 20, 400) * divBeats(divOf(s.time));
        sec = clampf(sec * fluct, .001f, 10.f);
        if (s.bDrag > 0) { dragPh += float(n) / sr * (.6f + 2.f * s.bDrag); if (dragPh > 1) dragPh -= 1; }
        const float want = std::max(2.f, sec * sr);
        look.delaySec = sec; look.fluct = fluct;
        if (fresh) { dA = dB = want; xf = 1; }
        else if (xf >= 1 && std::fabs(want - dA) > std::max(.5f, dA * .0005f)) { dB = want; xf = 0; }
        const float xfInc = 1.f / (sr * .045f);

        // ---- targets ---------------------------------------------------------------------------------------------
        float* const live[] = {&dry, &wetG, &send, &gDel, &gRev, &fbD, &voiceG, &grindG, &decayG, &lvl, &widthS, &duckG, &onG, &inG, &frz, &modD, &grG, &ping, &fbX};
        constexpr int kRamps = 19;
        float was[kRamps], step[kRamps], to[kRamps];
        for (int k = 0; k < kRamps; k++) was[k] = *live[k];
        const bool frozen = s.freeze;
        slew(onG, s.on ? 1.f : 0.f, 8);
        slew(inG, (s.on ? 1.f : 0.f) * (frozen ? 0.f : 1.f), 8);
        slew(frz, frozen ? 1.f : 0.f, 20);
        const float m = clampf(s.mix, 0, 1);
        float wantDry = std::max(0.f, std::cos(m * kPi * .5f)), wantWet = std::sin(m * kPi * .5f), wantSend = 1;
        if (m >= .999f) wantDry = 0;
        if (s.inputMode) { wantDry = 1; wantWet = 1; wantSend = m; }
        slew(dry, wantDry, 12); slew(wetG, wantWet, 12); slew(send, wantSend, 12);
        const float b = clampf(s.balance, 0, 1);
        // long repeats and long rooms pile up: both outputs are turned down as Feedback rises (the loop itself is not)
        const float fbc = std::min(.95f, clampf(s.feedback, 0, 1));
        slew(gDel, std::min(1.f, std::sin(b * kPi * .5f) * 1.25f) * std::sqrt(1 - .7f * fbc * fbc), 15);
        slew(gRev, std::min(1.f, std::cos(b * kPi * .5f) * 1.25f) / (1 + 1.3f * fbc * fbc), 15);
        const float fb = clampf(s.feedback, 0, 1);
        slew(fbD, fb * 1.18f, 20);                                             // past .85 the echoes grow on their own
        slew(rtS, .35f * std::pow(60.f, fb), 40);
        const float rt = rtS;
        slew(voiceG, clampf(s.voice, 0, 1), 15);
        slew(grindG, clampf(s.grind, 0, 1), 20); slew(decayG, clampf(s.decay, 0, 1), 20);
        slew(ping, clampf(s.pingPong, 0, 1), 30);
        const float preWant = s.preHalf ? sec * .5f : clampf(s.preDelayMs * .001f * fluctPre, 0, 1.f);
        const float preTo = clampf(preWant * sr, 1, sr * 5.f);
        const float preWas = fresh ? preTo : preS;
        slew(preT, preTo, 90);
        slew(preS, preT, 90);
        slew(modD, clampf(s.mod, 0, 1), 30);
        slew(lvl, s.level, 15); slew(widthS, s.width, 20); slew(duckS, s.duck, 20);
        slew(duckG, 1 - .9f * duckS * std::min(1.f, envD * 7), 8);
        slew(fbX, .12f * fb, 20);
        if (s.reverse && revMix <= 0) { revK = 0; revLen = revOld = int(clampf(want, sr * .06f, sr * 5.f)); }
        slew(revMix, s.reverse ? 1.f : 0.f, 40);
        slew(grG, s.grains ? s.grainAmt : 0.f, 30);
        slew(lcHz, lowCutHz(clampf(s.lowCut, 0, 1)), 25); slew(hcHz, highCutHz(clampf(s.highCut, 0, 1)), 25);
        for (int c = 0; c < 2; c++) { lc[c].set(lcHz, .707f, sr); hc[c].set(hcHz, .707f, sr); hp[c].set(25, .7f, sr); }
        const float loopG = onePole(8500), loopH = onePole(30);

        // room: decay per line, damping
        float gl[8];
        for (int i = 0; i < 8; i++) {
            gl[i] = std::pow(10.f, -3.f * float(fdLen[i]) / (rt * sr));
            const float over = clampf((fbD / 1.18f - .86f) / .12f, 0, 1);
            gl[i] += (1.035f - gl[i]) * over;
            gl[i] += frz * (1.f - gl[i]);
        }
        const float dampG = onePole(6000) + frz * (1 - onePole(6000));
        if (s.bHole > 0) {                                                      // the room goes missing for a while
            if ((holeT -= n) <= 0) { holeT = int(sr * (.08f + .3f * std::fabs(rnd()))); holeG = std::fabs(rnd()) < s.bHole ? 1 - s.bHole : 1; }
        } else holeG = 1;
        const float holeWas = holeW; slew(holeW, holeG, 6);

        // ---- vowel -----------------------------------------------------------------------------------------------
        float vt = s.autoVowel ? float(heldVowel) : clampf(s.vowel, 0, 4);
        if (s.glide <= 0) vt = std::floor(vt + .5f);
        slew(vpos, vt, glideSec(s.glide) * 1000 / 2.3f);
        slew(hpos, clampf(s.character, 0, 1), 30);
        look.vowelPos = vpos; look.vowelNow = int(vpos + .5f);
        const float gLow = std::min(1.f, 2 * (1 - hpos)), gHigh = std::min(1.f, 2 * hpos);
        const float blend = std::min(gLow, gHigh);
        vib += float(n) / sr; if (vib > 1000) vib -= 1000;
        slew(bsh, s.bShuffle, 60); slew(bso, s.bSour, 60); slew(bho, s.bHowl, 60);
        float ps = vpos;
        if (bsh > 0) {                                                   // the vowels stand in the wrong order
            static const int to[5] = {2, 4, 1, 0, 3};
            const int a = std::min(3, int(ps)); const float f = ps - a;
            const float sh = to[a] + (to[a + 1] - to[a]) * f;
            ps += (sh - ps) * bsh;
        }
        ps = clampf(ps, 0, 4);
        const int va = std::min(3, int(ps)); const float vf = ps - va;
        const float howl = 1 + 5 * bho;
        if (voiceG > 0 || s.voice > 0) {
            for (int c = 0; c < 2; c++) for (int h = 0; h < 2; h++) {
                const Formant* a = formants(h, va); const Formant* bb = formants(h, va + 1);
                const float mk = makeup[h][va] * std::pow(makeup[h][va + 1] / makeup[h][va], vf) * (h ? gHigh : gLow) / std::sqrt(howl)
                                 * (1 + blend * (both[va] + (both[va + 1] - both[va]) * vf - 1));
                for (int k = 0; k < 3; k++) for (int d = 0; d < 2; d++) {
                    const float lf = 1 + .007f * std::sin(6.2832f * vib * (4.3f + .37f * (k + 3 * d) + .2f * h) + c * 2.1f + d);
                    float hz = (a[k].f + (bb[k].f - a[k].f) * vf) * (d ? 1.018f : .984f) * (c ? 1.006f : .994f) * lf;
                    if (bso > 0) hz *= 1 + bso * ((k + d + h) & 1 ? .23f : -.17f);
                    const float bw = (a[k].bw + (bb[k].bw - a[k].bw) * vf) * kWide / howl;
                    bank[c][h][k][d].set(hz, hz / bw, sr);
                    const float to = .5f * (amp(h, va, k) * (1 - vf) + amp(h, va + 1, k) * vf) * ((k & 1) ? -1.f : 1.f) * mk;
                    bandG[c][h][k][d] = to;
                }
            }
        }

        qs = std::pow(2.f, 15.f - 10.5f * clampf(decayG, 0, 1));

        // ---- reverse, grains, modulation ----------------------------------------------------------------------------
        const float segWant = clampf(want, sr * .06f, sr * 5.f);
        if (s.bStuck > 0 && stuckLeft <= 0 && std::fabs(rnd()) < s.bStuck * float(n) / sr * 1.5f) stuckLeft = int(sr * 1.2f);
        stuckLeft = s.bStuck > 0 ? stuckLeft - n : 0;
        const float grainLen = clampf(sec * .5f, .05f, .4f) * sr;
        const float lfoInc = .63f / sr;

        for (int k = 0; k < kRamps; k++) { to[k] = *live[k]; if (fresh) was[k] = to[k]; step[k] = (to[k] - was[k]) * inv; *live[k] = was[k]; }
        for (int i = 0; i < n; i++) {
            for (int k = 0; k < kRamps; k++) *live[k] += step[k];
            const float modSamp = modD * sr * .004f;
            const float xl = inL[i], xr = inR[i];
            // ---- grind and decay --------------------------------------------------------------------------------
            float in[2] = {xl * inG * send, xr * inG * send};
            for (int c = 0; c < 2; c++) {
                float x = in[c];
                if (grindG > 0) {
                    const float lo = gShelf[c].low(gsLo, x), hi = x - gShelf2[c].low(gsHi, x);
                    const float d = (x + grindG * (1.2f * lo + 1.6f * hi)) * (1 + 11 * grindG);
                    // first-order anti-derivative anti-aliasing of d / sqrt(1 + d^2)
                    const float F = std::sqrt(1 + d * d), dd = d - sat1[c];
                    const float y = std::fabs(dd) > 1e-3f ? (F - sat0[c]) / dd : (d + sat1[c]) * .5f / std::sqrt(1 + .25f * (d + sat1[c]) * (d + sat1[c]));
                    sat1[c] = d; sat0[c] = F;
                    const float wetg = std::min(1.f, grindG * 8);
                    x += wetg * (y * (1 + grindG * .2f) / (1 + 6.5f * grindG) - x);
                }
                in[c] = x;
            }
            if (decayG > 0) {
                holdPh += 1;
                const float every = 1 + decayG * decayG * sr / 7000.f;
                if (holdPh >= every) { holdPh -= every; holdL = std::floor(in[0] * qs + .5f) / qs; holdR = std::floor(in[1] * qs + .5f) / qs; }
                in[0] = holdL; in[1] = holdR;
                crackEnv += (std::min(1.f, envD * 8) - crackEnv) * .002f;
                if (envD < .003f) crackEnv *= .995f;
                if (std::fabs(rnd()) < decayG * 25.f / sr) crackle = rnd() * .25f * decayG;
                crackle *= .93f;
                const float cr = crackle * (crackEnv < .001f ? 0.f : crackEnv) * inG;
                in[0] += cr; in[1] += cr * .8f;
            }

            // ---- delay ---------------------------------------------------------------------------------------------
            lfo += lfoInc; if (lfo >= 1) lfo -= 1;
            const float tri = 4 * std::fabs(lfo - .5f) - 1, sine = tri * (1.5f - .5f * tri * tri);
            float mo = modSamp * sine;
            if (s.bDrag > 0) { const float t2 = 4 * std::fabs(dragPh - .5f) - 1; mo += s.bDrag * sr * .012f * t2 * t2 * t2; }
            float o[2];
            for (int c = 0; c < 2; c++) {
                const float off = mo;                              // both sides alike, or crossing them would comb the loop away
                float y = dread(c, std::max(2.f, dA + off));
                if (xf < 1) y += xf * xf * (3 - 2 * xf) * (dread(c, std::max(2.f, dB + off)) - y);
                o[c] = y;
            }
            if (xf < 1) { xf += xfInc; if (xf >= 1) { xf = 1; dA = dB; } }
            if (revMix > 0) {
                // one head walks backwards through a segment; the one before fades out as the next starts
                if (++revK >= revLen) { revK = 0; revOld = revLen; revLen = int(segWant); }
                const int fadeN = std::min(int(sr * .03f), revLen / 3);
                float f = revK < fadeN ? float(revK) / float(fadeN) : 1.f;
                f = f * f * (3 - 2 * f);
                const float d = stuckLeft > 0 ? 2 + .4f * revLen * std::fabs(2 * std::fmod(revK / (.2f * revLen), 1.f) - 1) : 2 + 2.f * revK;
                for (int c = 0; c < 2; c++) {
                    float rv = dread(c, d);
                    if (f < 1) rv = f * rv + (1 - f) * dread(c, 2 + 2.f * (revOld + revK));
                    o[c] += revMix * (rv - o[c]);
                }
            }
            // feedback: ping-pong crosses the sides, the room sends some back
            const float mono = .5f * (in[0] + in[1]);
            const float g = fbD + frz * (1.f - fbD);
            const float xfb = fbX * (1 - frz);
            for (int c = 0; c < 2; c++) {
                const float src = in[c] + ping * ((c ? 0.f : mono * 1.4f) - in[c]);
                float back = o[c] + ping * (o[c ^ 1] - o[c]);
                back = loopLp[c].low(loopG, back) + frz * (back - loopLp[c].z);
                const float slow = loopHp[c].low(loopH, back);
                back -= slow * (1 - frz);
                const float wr = src + g * back + xfb * (c ? rvR : rvL);
                dl[c].v[size_t(w)] = ceiling(wr, .5f, .55f);
            }
            w = (w + 1) & dl[0].mask;
            if (age < (1 << 30)) age++;

            // ---- room ----------------------------------------------------------------------------------------------
            pre.v[size_t(wp)] = mono + .55f * .5f * (o[0] + o[1]) + grG * .5f * (gOut[0] + gOut[1]);
            float pd = preWas + (preS - preWas) * (float(i + 1) * inv);
            float u = (age > int(pd) + 4 ? pre.at(wp, pd) : 0.f) * (1 - frz);
            wp = (wp + 1) & pre.mask;
            for (int k = 0; k < 4; k++) {
                const float z = apl[k].v[size_t((wf - apLen[k]) & apl[k].mask)], v = u - .6f * z;
                apl[k].v[size_t(wf & apl[k].mask)] = v;
                u = z + .6f * v;
            }
            float r[8], sum = 0;
            for (int k = 0; k < 8; k++) {
                const float len = float(fdLen[k]) + ((k & 3) == 0 ? modD * sr * .0012f * (k ? -sine : sine) + modD * sr * .0013f : 0.f);
                r[k] = fd[k].at(wf & fd[k].mask, len);
                sum += r[k];
            }
            sum *= .25f;                                                    // Householder: 2/8
            for (int k = 0; k < 8; k++) {
                float v = damp[k].low(dampG, r[k] - sum) * gl[k] + u * ((k & 1) ? -.5f : .5f);
                fd[k].v[size_t(wf & fd[k].mask)] = ceiling(v, .4f, .35f);
            }
            wf = (wf + 1) & 0xffffff;
            const float hg = holeWas + (holeW - holeWas) * (float(i + 1) * inv);
            rvL = (r[0] - r[2] + r[4] - r[6]) * .7f * hg;
            rvR = (r[1] - r[3] + r[5] - r[7]) * .7f * hg;

            // ---- grains of the tail, an octave or a fifth up ----------------------------------------------------------
            {
                float x = .5f * (rvL + rvR);
                for (auto& f : glp) x = f.lp(x);
                grain.v[size_t(wg)] = x;
            }
            if (grG > 0) {
                if (--gWait <= 0) {
                    Grain& q = gr[gNext]; gNext = (gNext + 1) & 3;
                    q.inc = std::fabs(rnd()) < .55f ? 2.f : 1.5f;
                    q.ph = 0; q.dph = 1.f / grainLen;
                    q.pos = (q.inc - 1) * grainLen + 8 + std::fabs(rnd()) * sr * .2f;
                    q.pan = .2f + .6f * std::fabs(rnd());
                    gWait = int(grainLen * .34f);
                }
                gOut[0] = gOut[1] = 0;
                for (auto& q : gr) {
                    if (q.ph >= 1) continue;
                    float win = 4 * q.ph * (1 - q.ph); win *= win;
                    const float y = grain.at(wg, q.pos) * win;
                    gOut[0] += y * (1 - q.pan) * 1.3f; gOut[1] += y * q.pan * 1.3f;
                    q.pos -= q.inc - 1;
                    q.ph += q.dph;
                }
            } else { gOut[0] = gOut[1] = 0; gWait = 0; for (auto& q : gr) q.ph = 1; }
            wg = (wg + 1) & grain.mask;

            // ---- wet: balance, formants, choir, cuts ------------------------------------------------------------------
            float wet[2] = {o[0] * gDel + (rvL + grG * gOut[0] * .6f) * gRev, o[1] * gDel + (rvR + grG * gOut[1] * .6f) * gRev};
            if (voiceG > 0) {
                float sung[2];
                for (int c = 0; c < 2; c++) {
                    float y = 0;
                    for (int h = 0; h < 2; h++) {
                        if ((h ? gHigh : gLow) <= 0) continue;
                        for (int k = 0; k < 3; k++) for (int d = 0; d < 2; d++) y += bank[c][h][k][d].bp(wet[c]) * bandG[c][h][k][d];
                    }
                    y = y * .8f + .22f * body[c].low(bodyG, wet[c]);        // a little body, so a low note never vanishes
                    ens[c].v[size_t(we)] = y;
                    const float a = 4 * std::fabs(lfo - .5f) - 1;
                    float p2 = lfo * 7 + .31f * c; p2 -= std::floor(p2);
                    const float b2 = 4 * std::fabs(p2 - .5f) - 1;
                    const float d1 = sr * (.011f + .0022f * a * (c ? -1 : 1)), d2 = sr * (.019f + .00045f * b2);
                    sung[c] = .72f * y + .42f * ens[c].at(we, d1) + .34f * ens[c].at(we, d2);
                }
                we = (we + 1) & ens[0].mask;
                for (int c = 0; c < 2; c++) wet[c] += voiceG * (sung[c] * 1.5f - wet[c]);
            }
            for (int c = 0; c < 2; c++) wet[c] = hc[c].lp(lc[c].hp(hp[c].hp(wet[c])));
            const float side = .5f * (wet[0] - wet[1]) * widthS, mid = .5f * (wet[0] + wet[1]);
            float gain = wetG * lvl * .8f;
            gain *= duckG;
            if (s.on == false && s.tails == false) gain *= onG;
            float yl = ceiling((mid + side) * gain, .5f, .4f), yr = ceiling((mid - side) * gain, .5f, .4f);
            if (flushing) {
                const float f = flushing / (sr * .008f);
                const float k = std::max(0.f, 1 - f);
                yl *= k; yr *= k; flushing++;
                if (f >= 1) { flushing = 0; quietLines(); }
            } else if (age < 512) { yl *= age / 512.f; yr *= age / 512.f; }
            // dry: exactly the input when off
            const float dg = 1 + onG * (dry - 1);
            // the sum may not run over: above the dry sound's own level (or .78) it bends
            outL[i] = ceiling(xl * dg + yl, std::max(.78f, std::fabs(xl * dg)), .11f);
            outR[i] = ceiling(xr * dg + yr, std::max(.78f, std::fabs(xr * dg)), .11f);
        }
        for (int k = 0; k < kRamps; k++) *live[k] = to[k];
        fresh = false;
    }

    float bandG[2][2][3][2]{};
    float gsLo = .02f, gsHi = .3f, bodyG = .03f, qs = 32768, glpQ[4] = {.7f, .7f, .7f, .7f};
};

}  // namespace am
