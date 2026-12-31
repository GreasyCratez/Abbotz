// Abbotz - an echo and a room that sing to each other. The sound is made in am_engine.h; this file is the front panel:
// parameters, the Macro, programs and the clock.
//
// in -> Grind, Decay -> delay <-> room (pre-delay, octave / fifth grains) -> vowel formants -> cuts -> Mix
//
// The Macro adds a signed amount to the main controls inside the engine; the stored knob values never change.
// MIT, (c) 2026 GreasyCratez.
#include "mpc_plugin.h"
#include "gc_preset_report.h"
#include "am_engine.h"

#include <atomic>
#include <cstdio>
#include <initializer_list>
#include <utility>

namespace {
// Order and ids are permanent once released.
enum P { pLevel, pMix, pBalance, pTime, pFeedback, pVoice, pVowel, pMod, pGrind, pMacro, pOn, pHold,
         pReverse, pCharacter, pGlide, pDecay, pMixMode, pPreHalf, pGrains, pAuto, pFluct, pFreeze, pTails, pSync,
         pPing, pPreDelay, pGrainAmt, pFluctRange, pLowCut, pHighCut, pRamp, pDuck, pWidth,
         dMix, dBalance, dTime, dFeedback, dVoice, dVowel, dMod, dGrind, dCharacter, dDecay, dLowCut, dHighCut,
         fReverse, fGrains, fAuto, fFluct,
         bShuffle, bSour, bDrag, bStuck, bHole, bHowl, bInvert, bBend, kCount };
constexpr int kDepths = 12;
const int kDepthOf[kDepths] = {pMix, pBalance, pTime, pFeedback, pVoice, pVowel, pMod, pGrind, pCharacter, pDecay, pLowCut, pHighCut};
const char* const kVowel[5] = {"A", "E", "I", "O", "U"};
}

class Abbotz : public mpc::Plugin
{
    static mpc::PluginInfo infoForHost()
    {
        mpc::PluginInfo i;
        i.name = "Abbotz"; i.vendor = "GreasyCratez";
        i.uniqueId = MPC_FOURCC('A', 'b', 't', 'z');
        i.version = 1000; i.isInstrument = false;
        i.numInputs = i.numOutputs = 2; i.tailSamples = 44100 * 30;
        return i;
    }

public:
    am::Engine engine;                     // public: the tests look at what it did
    am::Settings last;                     // what the engine was last given (Macro included)

    Abbotz() : mpc::Plugin(infoForHost())
    {
        addParam(mpc::floatParam("level", "Wet Level", -24, 12, 0, "", 1));             // harmless when the host nudges it
        addParam(mpc::floatParam("mix", "Mix", 0, 100, 40, "", 1));
        addParam(mpc::floatParam("balance", "Balance", 0, 100, 55, "", 1));          // room .. delay
        addParam(mpc::floatParam("time", "Time", 0, 100, 65, "", 1));                // 1 ms .. 10 s, or a division
        addParam(mpc::floatParam("feedback", "Feedback", 0, 100, 45, "", 1));
        addParam(mpc::floatParam("voice", "Voice", 0, 100, 65, "", 1));
        addParam(mpc::floatParam("vowel", "Vowel", 0, 100, 0, "", 1));
        addParam(mpc::floatParam("mod", "Mod", 0, 100, 20, "", 1));
        addParam(mpc::floatParam("grind", "Grind", 0, 100, 0, "", 1));
        addParam(mpc::floatParam("macro", "Macro", 0, 100, 0, "", 1));
        addParam(mpc::boolParam("on", "Engage", true));
        addParam(mpc::boolParam("hold", "Macro Hold", false));
        addParam(mpc::boolParam("reverse", "Reverse", false));
        addParam(mpc::floatParam("character", "Character", 0, 100, 50, "", 1));      // low .. both .. high
        addParam(mpc::floatParam("glide", "Glide", 0, 100, 45, "", 1));
        addParam(mpc::floatParam("decay", "Decay", 0, 100, 0, "", 1));
        addParam(mpc::choiceParam("mix_mode", "Mix Mode", {"Normal", "Input"}, 0));
        addParam(mpc::boolParam("pre_half", "Pre Half", false));
        addParam(mpc::boolParam("grains", "Grains", false));
        addParam(mpc::boolParam("auto", "Auto Vowel", false));
        addParam(mpc::boolParam("fluct", "Fluctuate", false));
        addParam(mpc::boolParam("freeze", "Freeze", false));
        addParam(mpc::boolParam("tails", "Tails", true));
        addParam(mpc::boolParam("sync", "Sync", false));
        addParam(mpc::floatParam("ping", "Ping Pong", 0, 100, 30, "", 1));
        addParam(mpc::floatParam("predelay", "Pre-delay", 0, 500, 20, "", 0));
        addParam(mpc::floatParam("grain_amt", "Grain Amt", 0, 100, 60, "", 1));
        addParam(mpc::floatParam("fluct_range", "Fluct Range", 0, 100, 50, "", 1));
        addParam(mpc::floatParam("lowcut", "Low Cut", 0, 100, 0, "", 1));
        addParam(mpc::floatParam("highcut", "High Cut", 0, 100, 0, "", 1));          // 0 = open
        addParam(mpc::floatParam("ramp", "Ramp", 0, 100, 40, "", 1));
        addParam(mpc::floatParam("duck", "Duck", 0, 100, 0, "", 1));
        addParam(mpc::floatParam("width", "Width", 0, 200, 100, "", 0));
        static const char* const kId[kDepths] = {"m_mix", "m_balance", "m_time", "m_feedback", "m_voice", "m_vowel", "m_mod", "m_grind", "m_character", "m_decay", "m_lowcut", "m_highcut"};
        static const char* const kName[kDepths] = {"M Mix", "M Balance", "M Time", "M Feedback", "M Voice", "M Vowel", "M Mod", "M Grind", "M Character", "M Decay", "M Low Cut", "M High Cut"};
        for (int k = 0; k < kDepths; k++) addParam(mpc::intParam(kId[k], kName[k], -100, 100, 0, ""));
        static const char* const kFid[4] = {"f_reverse", "f_grains", "f_auto", "f_fluct"};
        static const char* const kFn[4] = {"Flip Rev", "Flip Grain", "Flip Auto", "Flip Fluct"};
        for (int k = 0; k < 4; k++) addParam(mpc::intParam(kFid[k], kFn[k], 0, 100, 0, ""));
        static const char* const kBid[7] = {"b_shuffle", "b_sour", "b_drag", "b_stuck", "b_hole", "b_howl", "b_invert"};
        static const char* const kBn[7] = {"Shuffle", "Sour", "Drag", "Stuck Rev", "No Room", "Howl", "Invert"};
        for (int k = 0; k < 7; k++) addParam(mpc::intParam(kBid[k], kBn[k], 0, 100, 0, ""));
        addParam(mpc::boolParam("b_bend", "Bend", false));
        programs();
    }

    void prepare(double rate, int) override
    {
        const float r = float(rate > 0 ? rate : 44100);
        engine.prepare(r);                 // a resume starts empty (not an audio-thread call)
    }
    // reset() is deliberately not overridden: the framework calls it after every preset pick; process() handles the pick.

    bool formatValue(int i, float v, std::string& out) override
    {
        char s[32];
        const int n = int(std::floor(v + .5f));
        if (i >= dMix && i <= dHighCut) { if (n == 0) std::snprintf(s, sizeof s, "Off"); else std::snprintf(s, sizeof s, "%+d", n); }
        else if (i >= fReverse && i <= fFluct) { if (n == 0) std::snprintf(s, sizeof s, "Never"); else std::snprintf(s, sizeof s, "at %d", n); }
        else switch (i)
        {
        case pLevel: std::snprintf(s, sizeof s, v > .04f ? "+%.1f dB" : v < -.04f ? "%.1f dB" : "0.0 dB", double(v)); break;
        case pMix:
            if (getInt(pMixMode)) std::snprintf(s, sizeof s, "In %d", n);
            else if (n == 50) std::snprintf(s, sizeof s, "Both");
            else std::snprintf(s, sizeof s, "%d %%", n);
            break;
        case pBalance:
            if (n <= 0) std::snprintf(s, sizeof s, "Room"); else if (n >= 100) std::snprintf(s, sizeof s, "Delay");
            else std::snprintf(s, sizeof s, "%d %%", n);
            break;
        case pTime:
            if (getInt(pSync)) std::snprintf(s, sizeof s, "%s", am::divName(am::divOf(v)));
            else
            {
                const float t = am::timeSec(v);
                if (t < .01f) std::snprintf(s, sizeof s, "%.1f ms", double(t) * 1000);
                else if (t < 1) std::snprintf(s, sizeof s, "%.0f ms", double(t) * 1000);
                else std::snprintf(s, sizeof s, "%.2f s", double(t));
            }
            break;
        case pVowel:
        {
            const float x = v * .04f;
            const int a = std::min(3, int(x));
            const float f = x - a;
            if (f < .15f) std::snprintf(s, sizeof s, "%s", kVowel[a]);
            else if (f > .85f) std::snprintf(s, sizeof s, "%s", kVowel[a + 1]);
            else std::snprintf(s, sizeof s, "%s > %s", kVowel[a], kVowel[a + 1]);
            break;
        }
        case pCharacter:
            if (n == 50) std::snprintf(s, sizeof s, "Both");
            else std::snprintf(s, sizeof s, n < 50 ? "Low %d" : "High %d", std::abs(n - 50) * 2);
            break;
        case pGlide: if (v <= 0) std::snprintf(s, sizeof s, "Steps"); else std::snprintf(s, sizeof s, "%.0f ms", double(am::glideSec(v * .01f)) * 1000); break;
        case pPreDelay: if (getInt(pPreHalf)) std::snprintf(s, sizeof s, "Half"); else std::snprintf(s, sizeof s, "%d ms", n); break;
        case pLowCut: std::snprintf(s, sizeof s, "%.0f Hz", double(am::lowCutHz(v * .01f))); break;
        case pHighCut:
        {
            const float h = am::highCutHz(v * .01f);
            if (h < 1000) std::snprintf(s, sizeof s, "%.0f Hz", double(h)); else std::snprintf(s, sizeof s, "%.1f kHz", double(h) * .001);
            break;
        }
        case pRamp:
        {
            const float t = am::rampSec(v * .01f);
            if (t < 1) std::snprintf(s, sizeof s, "%.0f ms", double(t) * 1000); else std::snprintf(s, sizeof s, "%.1f s", double(t));
            break;
        }
        case pOn: case pHold: case pReverse: case pMixMode: case pPreHalf: case pGrains: case pAuto: case pFluct:
        case pFreeze: case pTails: case pSync: case bBend:
            return false;
        default: std::snprintf(s, sizeof s, "%d %%", n);
        }
        out = s;
        return true;
    }

    void process(mpc::ProcessContext& ctx) override
    {
        const int n = ctx.numFrames;
        if (n <= 0 || ctx.numOutputs < 1 || !ctx.outputs) return;
        float t[kCount];
        for (int i = 0; i < kCount; i++) t[i] = get(i);

        const int prog = currentProgram();
        if (prog != program_) { program_ = prog; engine.flush(); }

        const bool bend = t[bBend] > .5f;
        // the Macro: its knob, pushed the rest of the way up by the Hold ramp
        const float step = float(n / (ctx.sampleRate > 0 ? ctx.sampleRate : 44100.0)) / am::rampSec(t[pRamp] * .01f);
        const bool hold = t[pHold] > .5f;
        ramp_ = am::clampf(ramp_ + (hold ? step : -step), 0, 1);
        const float knob = am::clampf(t[pMacro] * .01f, 0, 1);
        float m = knob + (1 - knob) * ramp_;
        if (bend && t[bInvert] > 0) m += t[bInvert] * .01f * (1 - 2 * m);
        macro = m;
        if (m > 0)
            for (int k = 0; k < kDepths; k++)
                if (t[dMix + k] != 0)
                {
                    const int p = kDepthOf[k];
                    t[p] = am::clampf(t[p] + t[dMix + k] * m, 0, 100);
                }
        auto on = [&](int i) { return t[i] > .5f; };
        auto flip = [&](int i, int f) { const bool v = on(i); return t[f] > 0 && m * 100 >= t[f] ? !v : v; };

        am::Settings s;
        s.level = std::pow(10.f, t[pLevel] * .05f);
        s.mix = t[pMix] * .01f; s.balance = t[pBalance] * .01f; s.time = t[pTime]; s.feedback = t[pFeedback] * .01f;
        s.voice = t[pVoice] * .01f; s.character = t[pCharacter] * .01f; s.vowel = t[pVowel] * .04f; s.glide = t[pGlide] * .01f;
        s.mod = t[pMod] * .01f; s.grind = t[pGrind] * .01f; s.decay = t[pDecay] * .01f;
        s.lowCut = t[pLowCut] * .01f; s.highCut = t[pHighCut] * .01f; s.pingPong = t[pPing] * .01f;
        s.preDelayMs = t[pPreDelay]; s.grainAmt = t[pGrainAmt] * .01f; s.fluctRange = t[pFluctRange] * .01f;
        s.duck = t[pDuck] * .01f; s.width = t[pWidth] * .01f;
        const bool tempo = ctx.transport.valid && ctx.transport.tempoValid && ctx.transport.bpm >= 20 && ctx.transport.bpm <= 400;
        s.bpm = tempo ? float(ctx.transport.bpm) : 120.f;
        s.on = on(pOn); s.reverse = flip(pReverse, fReverse); s.grains = flip(pGrains, fGrains);
        s.autoVowel = flip(pAuto, fAuto); s.fluct = flip(pFluct, fFluct);
        s.inputMode = on(pMixMode); s.preHalf = on(pPreHalf); s.freeze = on(pFreeze); s.tails = on(pTails); s.sync = on(pSync);
        if (bend)
        {
            s.bShuffle = t[bShuffle] * .01f; s.bSour = t[bSour] * .01f; s.bDrag = t[bDrag] * .01f;
            s.bStuck = t[bStuck] * .01f; s.bHole = t[bHole] * .01f; s.bHowl = t[bHowl] * .01f;
        }
        last = s;

        // In-place buffers are fine: every frame is read before it is written.
        const float* in[2] = {nullptr, nullptr};
        for (int c = 0; c < 2; c++) if (ctx.inputs && ctx.numInputs > 0) in[c] = ctx.inputs[std::min(c, ctx.numInputs - 1)];
        float zero[64], spare[64];
        for (int at = 0; at < n;)
        {
            const int k = std::min(n - at, 64);
            if (!in[0] || !in[1]) std::fill(zero, zero + k, 0.f);
            engine.process(s, in[0] ? in[0] + at : zero, in[1] ? in[1] + at : zero, ctx.outputs[0] + at,
                           ctx.numOutputs > 1 && ctx.outputs[1] ? ctx.outputs[1] + at : spare, k);
            at += k;
        }
    }

    float macro = 0;                       // what the Macro is doing, for the tests

private:
    using Set = std::initializer_list<std::pair<int, float>>;
    void prog(const char* name, Set set)
    {
        std::vector<float> v((size_t)kCount, 0.f);
        for (int i = 0; i < kCount; i++) v[(size_t)i] = param(i).toPlain(getNormalised(i));
        for (auto& p : set) v[(size_t)p.first] = p.second;
        addProgram(name, v);
    }
    static float ms(float x) { return 25.f * std::log10(x); }                 // Time knob for x milliseconds
    static float dv(int i) { return 100.f - 100.f * (float(i) + .5f) / am::kDivs; }
    void programs()
    {
        enum { A = 0, E = 25, I = 50, O = 75, U = 100 };
        prog("Init", {});
        // choirs
        prog("Cloister", {{pMix, 45}, {pBalance, 20}, {pTime, ms(600)}, {pFeedback, 62}, {pVoice, 85}, {pVowel, O}, {pCharacter, 20}});
        prog("Vespers Hall", {{pMix, 45}, {pBalance, 10}, {pFeedback, 70}, {pVoice, 90}, {pVowel, A}, {pPreDelay, 60}, {pMod, 45}});
        prog("High Window", {{pLevel, -1.5f}, {pMix, 42}, {pBalance, 35}, {pVoice, 90}, {pVowel, E}, {pCharacter, 100}, {pFeedback, 58}, {pTime, ms(330)}});
        prog("Low Brothers", {{pLevel, -0.7f}, {pMix, 45}, {pBalance, 30}, {pVoice, 100}, {pVowel, U}, {pCharacter, 0}, {pFeedback, 60}, {pTime, ms(700)}});
        prog("Morning Round", {{pAuto, 1}, {pGlide, 65}, {pVoice, 85}, {pBalance, 55}, {pSync, 1}, {pTime, dv(8)}, {pFeedback, 55}});
        prog("Five Mouths", {{pLevel, -0.5f}, {pAuto, 1}, {pGlide, 0}, {pVoice, 100}, {pBalance, 75}, {pSync, 1}, {pTime, dv(9)}, {pFeedback, 48}, {pPing, 90}});
        // echoes
        prog("Plain Echo", {{pVoice, 0}, {pBalance, 90}, {pMix, 35}, {pTime, ms(380)}, {pFeedback, 40}, {pPing, 0}});
        prog("Slap In Stone", {{pTime, ms(95)}, {pFeedback, 25}, {pVoice, 40}, {pBalance, 65}, {pMix, 40}, {pVowel, A}});
        prog("Ping Cell", {{pSync, 1}, {pTime, dv(8)}, {pPing, 100}, {pFeedback, 55}, {pVoice, 35}, {pBalance, 85}, {pVowel, E}});
        prog("Long Corridor", {{pTime, ms(2400)}, {pFeedback, 68}, {pBalance, 70}, {pVoice, 60}, {pVowel, O}, {pHighCut, 30}, {pMix, 40}});
        prog("Backward Psalm", {{pReverse, 1}, {pTime, ms(800)}, {pBalance, 70}, {pVoice, 75}, {pVowel, A}, {pFeedback, 45}, {pMix, 55}});
        prog("Wandering Time", {{pFluct, 1}, {pFluctRange, 45}, {pTime, ms(300)}, {pBalance, 70}, {pFeedback, 55}, {pVoice, 55}, {pAuto, 1}});
        // short times
        prog("Throat Comb", {{pLevel, -3.5f}, {pTime, ms(4)}, {pFeedback, 70}, {pBalance, 100}, {pVoice, 70}, {pVowel, E}, {pMod, 30}});
        prog("Little Chorus", {{pTime, ms(14)}, {pFeedback, 20}, {pBalance, 80}, {pMod, 70}, {pVoice, 30}, {pMix, 50}, {pPing, 0}});
        // room and grains
        prog("Rising Fifths", {{pLevel, -1.2f}, {pGrains, 1}, {pGrainAmt, 70}, {pBalance, 15}, {pFeedback, 68}, {pVoice, 45}, {pVowel, A}, {pCharacter, 80}, {pTime, ms(500)}});
        prog("Octave Vault", {{pLevel, -5.0f}, {pGrains, 1}, {pGrainAmt, 90}, {pBalance, 0}, {pFeedback, 74}, {pVoice, 70}, {pVowel, O}, {pPreHalf, 1}, {pTime, ms(450)}});
        prog("Soft Room", {{pVoice, 15}, {pBalance, 5}, {pFeedback, 40}, {pMix, 32}, {pMod, 25}});
        prog("Far Pulpit", {{pPreHalf, 1}, {pTime, ms(900)}, {pBalance, 25}, {pVoice, 55}, {pVowel, E}, {pFeedback, 55}, {pDuck, 60}});
        // worn
        prog("Cracked Bell", {{pLevel, -5.5f}, {pGrind, 55}, {pBalance, 55}, {pVoice, 55}, {pVowel, I}, {pFeedback, 55}, {pHighCut, 15}});
        prog("Old Cylinder", {{pDecay, 62}, {pLowCut, 35}, {pHighCut, 45}, {pVoice, 65}, {pVowel, O}, {pMod, 45}, {pTime, ms(280)}});
        prog("Gravel Chant", {{pLevel, -3.0f}, {pGrind, 80}, {pDecay, 35}, {pVoice, 90}, {pVowel, A}, {pCharacter, 10}, {pFeedback, 52}, {pBalance, 60}});
        // macro
        prog("Pull The Rope", {{pVoice, 45}, {pFeedback, 40}, {pRamp, 62}, {dFeedback, 55}, {dVoice, 50}, {dVowel, 100}, {dBalance, -35}});
        prog("Sinking Choir", {{pVoice, 75}, {pBalance, 40}, {pRamp, 70}, {dCharacter, -50}, {dHighCut, 55}, {dTime, 14}, {dFeedback, 35}, {pVowel, E}});
        prog("Turn Around", {{pVoice, 50}, {pTime, ms(350)}, {pBalance, 75}, {fReverse, 50}, {fGrains, 80}, {dGrind, 45}, {dFeedback, 25}});
        // bent
        prog("Bent: Wrong Hymn", {{pLevel, -2.0f}, {bBend, 1}, {bShuffle, 100}, {bSour, 45}, {pAuto, 1}, {pVoice, 100}, {pFeedback, 55}});
        prog("Bent: Tired Clock", {{bBend, 1}, {bDrag, 70}, {pTime, ms(250)}, {pFeedback, 65}, {pBalance, 80}, {pVoice, 40}});
        prog("Bent: Stuck Verse", {{bBend, 1}, {bStuck, 90}, {pReverse, 1}, {pTime, ms(500)}, {pBalance, 80}, {pVoice, 60}});
        prog("Bent: Howling Attic", {{bBend, 1}, {bHowl, 80}, {bHole, 60}, {pVoice, 100}, {pBalance, 20}, {pFeedback, 60}, {pVowel, I}});
    }

    float ramp_ = 0;
    int program_ = 0;
};
#ifndef ABBOTZ_NO_ENTRY
GC_PLUGIN_ENTRY(Abbotz)
#endif
