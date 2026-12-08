// pp_params.h - Pixel Pop parameter layout.
//
// SPDX-License-Identifier: MIT
//
// Module parameters are stored normalised (0..1), the same way Glitch 2 banks store them, so a
// bank imports by copying values. formatValue() turns them into notes, Hz, %, dB for display.
// The skin generator finds indices by NAME through `host_sim dump`; keep names stable.

#ifndef PP_PARAMS_H
#define PP_PARAMS_H

#include "mpc_plugin.h"

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace pp {

constexpr int kLanes = 11;       // lane 0 = Randomizer, lanes 1..10 = effect modules
constexpr int kModules = 10;
constexpr int kMaxSteps = 64;
constexpr int kModParams = 14;   // 7 common + 7 specific slots
constexpr int kGaterSteps = 16;

enum ModuleId { M_RANDOM = 0, M_MODULATOR, M_TAPESTOP, M_RETRIGGER, M_REVERSER, M_STRETCHER, M_LOFI, M_DISTORTION, M_GATER, M_DELAY, M_SHUFFLER };
inline const char* moduleName(int m)
{
    static const char* n[kLanes] = { "Randomizer", "Modulator", "Tape Stop", "Retrigger", "Reverser", "Stretcher", "Lofi", "Distortion", "Gater", "Delay", "Shuffler" };
    return n[m];
}
inline const char* moduleShort(int m)
{
    static const char* n[kLanes] = { "RND", "MOD", "TAPE", "RTRG", "REV", "STRCH", "LOFI", "DIST", "GATE", "DLY", "SHUF" };
    return n[m];
}

// Common slots per module
enum { C_WEIGHT = 0, C_MIX, C_PAN, C_VOL, C_FTYPE, C_FREQ, C_Q };
// What each module's 7 specific slots mean (empty = unused). Order follows the bank format.
inline const char* slotName(int m, int s)
{
    static const char* t[kLanes][7] = {
        { "", "", "", "", "", "", "" },
        { "Freq", "Depth", "Osc Vol", "FM Depth", "FM Attack", "FM Release", "Spread" },
        { "Slow Down", "Speed Up", "Timing", "Play Mode", "", "", "" },
        { "Timing", "Start Speed", "End Speed", "Transition", "Decay", "", "" },
        { "Time", "Timing", "Point A", "Point B", "", "", "" },
        { "Speed", "Grain", "Smoothing", "GM Depth", "GM Attack", "GM Release", "Jitter" },
        { "Rate", "Bits", "Lofi Mode", "FM Depth", "FM Attack", "FM Release", "" },
        { "Dist Mode", "Drive", "Tone", "Wet", "Dry", "", "" },
        { "Smoothing", "Step Time", "Timing", "Steps", "", "", "" },
        { "Time", "Timing", "Slew", "Spread", "Send", "Feedback", "Return" },
        { "Timing", "Min Time", "Max Time", "Range", "Shuffle", "Repeat", "Reverse" } };
    return t[m][s];
}
// default specific values (normalised) - taken from the bank format's init state
inline float slotDefault(int m, int s)
{
    static const float d[kLanes][7] = {
        { 0, 0, 0, 0, 0, 0, 0 },
        { 0.088f, 1.0f, 0.0f, 0.5f, 0.008f, 0.098f, 0.5f },
        { 0.5f, 0.0f, 0.333f, 0.0f, 0, 0, 0 },
        { 0.333f, 0.667f, 0.333f, 0.5f, 0.0f, 0, 0 },
        { 0.5f, 0.333f, 0.0f, 1.0f, 0, 0, 0 },
        { 0.25f, 0.242f, 0.5f, 0.5f, 0.008f, 0.098f, 0.0f },
        { 0.852f, 0.583f, 0.0f, 0.5f, 0.008f, 0.098f, 0 },
        { 0.0f, 0.2f, 0.5f, 0.75f, 0.0f, 0, 0 },
        { 0.05f, 0.5f, 0.333f, 0.429f, 0, 0, 0 },
        { 0.333f, 0.333f, 0.5f, 0.5f, 0.5f, 0.5f, 1.0f },
        { 0.333f, 0.333f, 0.0f, 1.0f, 0.143f, 0.0f, 0.0f } };
    return d[m][s];
}
// slots that are choices: number of options (0 = continuous)
inline int slotChoices(int m, int s)
{
    if (std::string(slotName(m, s)) == "Timing") return 4;
    if (m == M_TAPESTOP && s == 3) return 4;
    if (m == M_LOFI && s == 2) return 2;
    if (m == M_DISTORTION && s == 0) return 4;
    return 0;
}
inline std::vector<std::string> slotChoiceNames(int m, int s)
{
    if (std::string(slotName(m, s)) == "Timing") return { "Free", "Even", "Triplet", "Dotted" };
    if (m == M_TAPESTOP) return { "Stop/Start", "Stop", "Start/Stop", "Start" };
    if (m == M_LOFI) return { "Signed", "Unsigned" };
    return { "Razor", "Shape", "Fold", "Shift" };
}

enum P {
    kVolume = 0, kMix, kPan, kSoftClip, kTrigger, kBeats, kDivs, kLoop, kSeed,
    kBank, kProgram, kRandScene, kRandPattern, kMutate, kClear, kSwing,
    kLoaded, kStep, kActive,
    kOrderBase,                                   // 10 slots: processing order (module 1..10)
    kModBase = kOrderBase + kModules,             // 10 modules x 14
    kGaterBase = kModBase + kModules * kModParams,
    kMuteBase = kGaterBase + kGaterSteps,
    kLaneRandBase = kMuteBase + kLanes,
    kStepBase = kLaneRandBase + kLanes,           // 11 lanes x 64 steps, value 0 off / 1 start / 2 hold
    kNumParams = kStepBase + kLanes * kMaxSteps
};
inline int modParam(int m, int slot) { return kModBase + (m - 1) * kModParams + slot; }   // m = 1..10
inline int stepParam(int lane, int step) { return kStepBase + lane * kMaxSteps + step; }

inline void registerParams(mpc::Plugin& pl)
{
    using namespace mpc;
    auto add = [&](Param p) { pl.addParam(p); };
    auto ro = [&](const char* id, const char* name) { Param p = floatParam(id, name, 0, 1, 0); p.automatable = false; add(p); };
    add(floatParam("volume", "Volume", 0, 1, 0.5f));
    add(floatParam("mix", "Mix", 0, 1, 1.0f));
    add(floatParam("pan", "Pan", 0, 1, 0.5f));
    add(boolParam("softclip", "Soft Clip", false));
    add(choiceParam("trigger", "Trigger", { "Host", "Gate", "Latch", "Free" }, 3));
    add(intParam("beats", "Beats", 1, 8, 4));
    add(intParam("divs", "Divisions", 2, 8, 4));
    add(boolParam("loop", "Loop", true));
    add(intParam("seed", "Seed", 0, 999999, 1234));
    add(floatParam("bank", "Bank", 0, 1, 0));
    add(intParam("program", "Program", 1, 16, 1));
    add(boolParam("randscene", "Rand Scene", false));
    add(boolParam("randpat", "Rand Pattern", false));
    add(boolParam("mutate", "Mutate", false));
    add(boolParam("clear", "Clear", false));
    add(floatParam("swing", "Swing", 0, 1, 0));
    ro("loaded", "Loaded"); ro("step", "Step"); ro("active", "Active");
    for (int i = 0; i < kModules; ++i)
    {
        std::vector<std::string> names; for (int m = 1; m <= kModules; ++m) names.push_back(moduleName(m));
        Param p = choiceParam("", "", names, i); p.id = "order" + std::to_string(i + 1); p.name = "Order " + std::to_string(i + 1); add(p);
    }
    for (int m = 1; m <= kModules; ++m)
    {
        const std::string mn = moduleName(m), id = moduleShort(m);
        auto mk = [&](Param p, const std::string& suffix, const std::string& nm) { p.id = id + suffix; p.name = mn + " " + nm; add(p); };
        mk(floatParam("", "", 0, 1, 0.5f), "w", "Weight");
        mk(floatParam("", "", 0, 1, 1.0f), "mix", "Mix");
        mk(floatParam("", "", 0, 1, 0.5f), "pan", "Pan");
        mk(floatParam("", "", 0, 1, 0.5f), "vol", "Volume");
        mk(choiceParam("", "", { "Off", "LP", "HP", "BP", "BS" }, 0), "ft", "Filter");
        mk(floatParam("", "", 0, 1, 0.5f), "fq", "Cutoff");
        mk(floatParam("", "", 0, 1, 0.2f), "q", "Q");
        for (int s = 0; s < 7; ++s)
        {
            std::string sn = slotName(m, s);
            if (sn.empty()) sn = "Slot " + std::to_string(s + 1);
            const int nc = slotChoices(m, s);
            if (nc > 0) mk(choiceParam("", "", slotChoiceNames(m, s), (int)(slotDefault(m, s) * (float)(nc - 1) + 0.5f)), "s" + std::to_string(s), sn);
            else mk(floatParam("", "", 0, 1, slotDefault(m, s)), "s" + std::to_string(s), sn);
        }
    }
    static const float gdef[kGaterSteps] = { 1, 0.2f, 0.7f, 0.2f, 1, 0.2f, 0.7f, 0.4f, 1, 0.2f, 0.7f, 0.2f, 1, 0.5f, 0.8f, 0.3f };
    for (int i = 0; i < kGaterSteps; ++i) { Param p = floatParam("", "", 0, 1, gdef[i]); p.id = "gstep" + std::to_string(i); p.name = "Gate Step " + std::to_string(i + 1); add(p); }
    for (int l = 0; l < kLanes; ++l) { Param p = boolParam("", "", false); p.id = std::string("mute") + moduleShort(l); p.name = std::string("Mute ") + moduleShort(l); add(p); }
    for (int l = 0; l < kLanes; ++l) { Param p = boolParam("", "", false); p.id = std::string("lrand") + moduleShort(l); p.name = std::string("Dice ") + moduleShort(l); add(p); }
    for (int l = 0; l < kLanes; ++l)
        for (int s = 0; s < kMaxSteps; ++s)
        { Param p = intParam("", "", 0, 2, 0); p.id = std::string("st") + moduleShort(l) + std::to_string(s); p.name = std::string(moduleShort(l)) + " " + std::to_string(s + 1); add(p); }
}

// ------------------------------------------------------------------ value curves (shared by DSP and display)
// Time knobs (as stored in the bank format): higher value = shorter time.
// length = 2^-(a + k*v) whole notes; Even/Triplet/Dotted round the exponent first.
inline double knobLength(float v, int timing, double a, double k = 6.0)
{
    const double e = -(a + k * (double)v);
    if (timing == 0) return std::pow(2.0, e);
    double b = std::pow(2.0, std::round(e));
    if (timing == 2) b *= 2.0 / 3.0; else if (timing == 3) b *= 1.5;
    return b;
}
// per-module exponent offsets
inline double knobA(int m, int slot)
{
    switch (m) { case M_TAPESTOP: return 0; case M_RETRIGGER: return slot == 3 ? 0 : 2; case M_REVERSER: return 2;
                 case M_GATER: return 0; case M_DELAY: return 1; case M_SHUFFLER: return 1; default: return 2; }
}
inline double knobK(int m) { return m == M_GATER ? 10.0 : 6.0; }
inline int timingSlot(int m) { switch (m) { case M_TAPESTOP: return 2; case M_RETRIGGER: return 0; case M_REVERSER: return 1; case M_GATER: return 2; case M_DELAY: return 1; case M_SHUFFLER: return 0; default: return -1; } }
inline bool isTimeSlot(int m, int s)
{
    switch (m) { case M_TAPESTOP: return s <= 1; case M_RETRIGGER: return s >= 1 && s <= 3; case M_REVERSER: return s == 0;
                 case M_GATER: return s == 1; case M_DELAY: return s == 0; case M_SHUFFLER: return s == 1 || s == 2; default: return false; }
}
inline int gaterSteps(float v) { return 2 + 2 * (int)std::lround(v * 7.0f); }
inline std::string noteText(double whole, int timing)
{
    if (timing == 0)
    {
        char t[32]; if (whole >= 1.0) std::snprintf(t, sizeof t, "%.2f bar", whole); else std::snprintf(t, sizeof t, "1/%.1f", 1.0 / whole); return t;
    }
    double base = timing == 2 ? whole * 1.5 : (timing == 3 ? whole / 1.5 : whole);
    std::string suf = timing == 2 ? "T" : (timing == 3 ? "." : "");
    char t[32];
    if (base >= 1.0) std::snprintf(t, sizeof t, "%d bar%s%s", (int)std::lround(base), base > 1.5 ? "s" : "", suf.c_str());
    else std::snprintf(t, sizeof t, "1/%d%s", (int)std::lround(1.0 / base), suf.c_str());
    return t;
}
inline float filterHz(float v) { return 20.0f * std::pow(1000.0f, v); }
inline float filterQ(float v) { return 0.5f * std::pow(40.0f, v); }

} // namespace pp

#endif
