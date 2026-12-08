// pp_engine.h - Pixel Pop: an 11-lane step sequencer driving ten glitch modules.
//
// SPDX-License-Identifier: MIT
//
// Original implementation. Each lane holds up to 64 steps (0 off, 1 block start, 2 hold).
// While a module's lane is lit, the module is switched in; capture-based modules (Tape Stop,
// Retrigger, Reverser, Stretcher, Shuffler) grab audio from the moment their block starts.
// The Randomizer lane switches in a module picked by the modules' weights.
//
// Work happens in 32-sample chunks; the sequencer is evaluated once per chunk (0.7 ms).

#ifndef PP_ENGINE_H
#define PP_ENGINE_H

#include "pp_params.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace pp {

constexpr int kChunk = 32;
constexpr float kPi = 3.14159265358979f;

inline float clampf(float x, float a, float b) { return x < a ? a : (x > b ? b : x); }
inline float softclip(float x) { if (x > 3) return 1; if (x < -3) return -1; const float x2 = x * x; return x * (27 + x2) / (27 + 9 * x2); }

struct Rng
{
    uint32_t s = 1;
    void seed(uint32_t v) { s = v * 2654435761u + 0x9E3779B9u; if (!s) s = 1; next(); next(); }
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float uni() { return (float)(next() >> 8) * (1.0f / 16777216.0f); }
};

// History ring with absolute (64-bit) indices
struct Ring
{
    std::vector<float> b[2]; int64_t w = 0; int mask = 0;
    void alloc(int minLen) { int n = 1; while (n < minLen) n <<= 1; b[0].assign((size_t)n, 0); b[1].assign((size_t)n, 0); mask = n - 1; w = 0; }
    void clear() { std::fill(b[0].begin(), b[0].end(), 0.0f); std::fill(b[1].begin(), b[1].end(), 0.0f); }
    int size() const { return mask + 1; }
    void push(const float* l, const float* r, int n) { for (int i = 0; i < n; ++i) { b[0][(size_t)(w & mask)] = l[i]; b[1][(size_t)(w & mask)] = r[i]; ++w; } }
    inline float at(int c, double pos) const
    {
        const double lo = (double)(w - (int64_t)size() + 4);
        if (pos < lo) return 0.0f;
        if (pos > (double)(w - 1)) pos = (double)(w - 1);
        const int64_t i = (int64_t)std::floor(pos); const float f = (float)(pos - (double)i);
        const float a = b[c][(size_t)(i & mask)], d = b[c][(size_t)((i + 1) & mask)];
        return a + (d - a) * f;
    }
};

struct SVF
{
    float ic1 = 0, ic2 = 0, a1 = 1, a2 = 0, a3 = 0, k = 1;
    void set(float hz, float q, float sr)
    {
        hz = clampf(hz, 10.0f, sr * 0.45f);
        const float g = std::tan(kPi * hz / sr); k = 1.0f / std::max(0.05f, q);
        a1 = 1.0f / (1.0f + g * (g + k)); a2 = g * a1; a3 = g * a2;
    }
    inline float tick(float x, int type)
    {
        const float v3 = x - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2 * v1 - ic1; ic2 = 2 * v2 - ic2;
        if (!(std::fabs(ic1) < 1e6f)) ic1 = ic2 = 0;
        switch (type) { case 1: return v2; case 2: return x - k * v1 - v2; case 3: return k * v1; default: return x - k * v1; }
    }
    void reset() { ic1 = ic2 = 0; }
};

struct EnvFollow
{
    float e = 0;
    inline float tick(float x, float atk, float rel) { const float a = std::fabs(x); e += (a > e ? atk : rel) * (a - e); return e; }
};
inline float envCoef(float v, float sr) { const float t = 0.0001f * std::pow(10000.0f, v); return 1.0f - std::exp(-1.0f / (t * sr)); }

struct Ctx
{
    float sr = 44100;
    double whole = 88200;   // samples per whole note
    const float* p = nullptr; // this module's 14 normalised params
    Rng* rng = nullptr;
    float s(int i) const { return p[7 + i]; }
    int choice(int i, int n) const { return std::max(0, std::min(n - 1, (int)std::lround(p[7 + i] * (float)(n - 1)))); }
    int mod = 0;
    double len(int slot) const { const int ts = timingSlot(mod); return std::max(16.0, knobLength(s(slot), ts >= 0 ? choice(ts, 4) : 1, knobA(mod, slot), knobK(mod)) * whole); }
};

// ======================================================================== modules
struct Module
{
    float g = 0;             // switch-in crossfade
    bool on = false;
    int64_t cap = 0;         // capture start (absolute index)
    int64_t t = 0;           // samples since block start
    SVF flt[2];
    virtual ~Module() {}
    virtual void prepare(float) {}
    virtual void reset() {}
    virtual void start(const Ctx&) {}
    // in/out: L,R hold the input on entry, the wet signal on exit. hist = this module's input history.
    virtual void run(float* L, float* R, int n, const Ctx& c, const Ring& hist) = 0;
    virtual bool capture() const { return false; }
};

static inline float fadeWin(double pos, double len, double f)
{
    if (pos < f) return (float)(pos / f);
    if (pos > len - f) return (float)std::max(0.0, (len - pos) / f);
    return 1.0f;
}

struct Modulator : Module
{
    double ph = 0; EnvFollow env[2];
    void start(const Ctx&) override { ph = 0; }
    void run(float* L, float* R, int n, const Ctx& c, const Ring&) override
    {
        const float f0 = 0.1f * std::pow(100000.0f, c.s(0)), depth = c.s(1), osc = c.s(2), fm = (c.s(3) - 0.5f) * 2.0f;
        const float at = envCoef(c.s(4), c.sr), rl = envCoef(c.s(5), c.sr), spread = (c.s(6) - 0.5f);
        for (int i = 0; i < n; ++i)
        {
            const float e = std::max(env[0].tick(L[i], at, rl), env[1].tick(R[i], at, rl));
            const double f = (double)f0 * std::pow(2.0, (double)(fm * 8.0f * std::min(1.0f, e * 2.0f)));
            ph += f / c.sr; ph -= std::floor(ph);
            const float ol = std::sin(2.0f * kPi * (float)ph), orr = std::sin(2.0f * kPi * (float)(ph + spread));
            L[i] = L[i] * ((1 - depth) + depth * ol) + ol * osc * 0.5f;
            R[i] = R[i] * ((1 - depth) + depth * orr) + orr * osc * 0.5f;
        }
    }
};

struct TapeStop : Module
{
    double rd = 0; float rate = 1; int stage = 0;  // 0 slowing, 1 speeding, 2 stopped, 3 running
    bool capture() const override { return true; }
    void start(const Ctx& c) override
    {
        rd = (double)cap; const int mode = c.choice(3, 4);
        if (mode <= 1) { rate = 1; stage = 0; } else { rate = 0; stage = 1; }
    }
    void run(float* L, float* R, int n, const Ctx& c, const Ring& h) override
    {
        const int mode = c.choice(3, 4);
        const float down = 1.0f / (float)c.len(0), up = 1.0f / (float)c.len(1);
        for (int i = 0; i < n; ++i)
        {
            if (stage == 0) { rate -= down; if (rate <= 0) { rate = 0; stage = (mode == 0 || mode == 2) ? 1 : 2; } }
            else if (stage == 1) { rate += up; if (rate >= 1) { rate = 1; stage = (mode == 0 || mode == 2) ? 0 : 3; } }
            rd += rate;
            const double lim = (double)(cap + t + i);
            if (rd > lim) rd = lim;
            const float a = std::min(1.0f, rate * 3.0f);
            L[i] = h.at(0, rd) * a; R[i] = h.at(1, rd) * a;
        }
    }
};

struct Retrigger : Module
{
    double pos = 0, seg = 0; int rep = 0;
    bool capture() const override { return true; }
    double segLen(const Ctx& c, double tt) const
    {
        const double a = std::max(32.0, c.len(1)), b = std::max(32.0, c.len(2));
        const double k = std::min(1.0, tt / c.len(3));
        return std::exp(std::log(a) + (std::log(b) - std::log(a)) * k);
    }
    void start(const Ctx& c) override { pos = 0; rep = 0; seg = segLen(c, 0); }
    void run(float* L, float* R, int n, const Ctx& c, const Ring& h) override
    {
        const float decay = 1.0f - 0.7f * c.s(4);
        for (int i = 0; i < n; ++i)
        {
            if (pos >= seg) { pos = 0; ++rep; seg = segLen(c, (double)(t + i)); }
            const float gwin = fadeWin(pos, seg, std::min(64.0, seg * 0.1)) * std::pow(decay, (float)rep);
            const double rp = std::min((double)(cap + pos), (double)(cap + t + i));
            L[i] = h.at(0, rp) * gwin; R[i] = h.at(1, rp) * gwin;
            pos += 1.0;
        }
    }
};

struct Reverser : Module
{
    double pos = 0; int dir = 1;
    bool capture() const override { return true; }
    void start(const Ctx&) override { pos = 0; dir = 1; }
    void run(float* L, float* R, int n, const Ctx& c, const Ring& h) override
    {
        const double T = c.len(0);
        double a = std::min(c.s(2), c.s(3)) * T, b = std::max(c.s(2), c.s(3)) * T;
        if (b - a < 64) b = a + 64;
        for (int i = 0; i < n; ++i)
        {
            const double lim = (double)(t + i);
            L[i] = h.at(0, (double)cap + std::min(pos, lim)); R[i] = h.at(1, (double)cap + std::min(pos, lim));
            pos += dir;
            if (dir > 0 && pos >= b) dir = -1; else if (dir < 0 && pos <= a) dir = 1;
        }
    }
};

struct Stretcher : Module
{
    struct Grain { double src = 0, age = 0, len = 1; bool live = false; };
    Grain gr[3]; double head = 0, untilNext = 0; EnvFollow env;
    bool capture() const override { return true; }
    void start(const Ctx&) override { for (auto& x : gr) x.live = false; head = 0; untilNext = 0; }
    void run(float* L, float* R, int n, const Ctx& c, const Ring& h) override
    {
        const double speed = 0.05 + 0.95 * c.s(0);
        const double baseG = 0.004 * std::pow(2.0, c.s(1) * 7.0) * c.sr;
        const float smooth = c.s(2), gm = (c.s(3) - 0.5f) * 2.0f, at = envCoef(c.s(4), c.sr), rl = envCoef(c.s(5), c.sr), jit = c.s(6);
        for (int i = 0; i < n; ++i)
        {
            const float e = env.tick((L[i] + R[i]) * 0.5f, at, rl);
            if (untilNext <= 0)
            {
                double len = baseG * std::pow(2.0, gm * 3.0 * std::min(1.0f, e * 2.0f));
                len *= 1.0 + (c.rng->uni() * 2.0 - 1.0) * jit * 0.8;
                len = std::max(32.0, len);
                for (auto& x : gr) if (!x.live) { x.live = true; x.age = 0; x.len = len; x.src = head; break; }
                untilNext = len * 0.5;
            }
            untilNext -= 1;
            float l = 0, r = 0;
            for (auto& x : gr)
            {
                if (!x.live) continue;
                const double ph = x.age / x.len;
                float w;
                if (smooth < 0.02f) w = 1.0f;
                else { const double f = 0.5 * smooth; w = (float)(ph < f ? ph / f : (ph > 1 - f ? (1 - ph) / f : 1.0)); w = w * w * (3 - 2 * w); }
                const double rp = std::min((double)cap + x.src + x.age, (double)(cap + t + i));
                l += h.at(0, rp) * w; r += h.at(1, rp) * w;
                x.age += 1; if (x.age >= x.len) x.live = false;
            }
            L[i] = l * 0.8f; R[i] = r * 0.8f;
            head += speed;
        }
    }
};

struct Lofi : Module
{
    double acc = 1; float hl = 0, hr = 0; EnvFollow env;
    void run(float* L, float* R, int n, const Ctx& c, const Ring&) override
    {
        const float rate = 100.0f * std::pow(c.sr * 0.5f / 100.0f, c.s(0));
        const int bits = 1 + (int)std::lround(c.s(1) * 12.0f);
        const bool uns = c.choice(2, 2) == 1;
        const float fm = (c.s(3) - 0.5f) * 2.0f, at = envCoef(c.s(4), c.sr), rl = envCoef(c.s(5), c.sr);
        const float lev = std::pow(2.0f, (float)bits);
        for (int i = 0; i < n; ++i)
        {
            const float e = env.tick((L[i] + R[i]) * 0.5f, at, rl);
            const float rr = clampf(rate * std::pow(2.0f, fm * 6.0f * std::min(1.0f, e * 2.0f)), 20.0f, c.sr);
            acc += rr / c.sr;
            if (acc >= 1.0) { acc -= std::floor(acc); hl = L[i]; hr = R[i]; }
            auto q = [&](float x) {
                x = clampf(x, -1.0f, 1.0f);
                if (uns) return (std::floor((x * 0.5f + 0.5f) * lev) + 0.5f) / lev * 2.0f - 1.0f;
                const float hlv = lev * 0.5f; return std::round(x * hlv) / hlv; };
            L[i] = q(hl); R[i] = q(hr);
        }
    }
};

struct Distortion : Module
{
    float lp[2] = { 0, 0 }, dc[2] = { 0, 0 };
    void run(float* L, float* R, int n, const Ctx& c, const Ring&) override
    {
        const int mode = c.choice(0, 4);
        const float drive = std::pow(10.0f, c.s(1) * 48.0f / 20.0f), tone = (c.s(2) - 0.5f) * 2.0f, wet = c.s(3), dry = c.s(4);
        const float a = 1.0f - std::exp(-2.0f * kPi * 1800.0f / c.sr);
        const float make = 1.0f / std::sqrt(std::max(1.0f, drive * 0.25f)) * 0.9f;
        float* ch[2] = { L, R };
        for (int k = 0; k < 2; ++k)
            for (int i = 0; i < n; ++i)
            {
                const float x = ch[k][i], xd = x * drive;
                float y;
                switch (mode)
                {
                    case 0: y = clampf(xd, -1.0f, 1.0f); break;
                    case 1: y = softclip(xd); break;
                    case 2: { const float u = xd * 0.25f + 0.25f; y = 4.0f * std::fabs(u - std::floor(u) - 0.5f) - 1.0f; break; }
                    default: { y = std::fabs(softclip(xd)) * 2.0f - 1.0f; dc[k] += 0.001f * (y - dc[k]); y -= dc[k]; break; }
                }
                lp[k] += a * (y - lp[k]);
                const float hi = y - lp[k];
                y = lp[k] * (1.0f - std::max(0.0f, tone) * 0.5f) + hi * (1.0f + tone);
                ch[k][i] = dry * x + wet * y * (mode == 0 || mode == 1 ? 1.0f : make + 0.3f);
            }
    }
};

struct Gater : Module
{
    float lvl = 1; const float* steps = nullptr;
    void start(const Ctx&) override { lvl = steps ? steps[0] : 1.0f; }
    void run(float* L, float* R, int n, const Ctx& c, const Ring&) override
    {
        const double sl = c.len(1);
        const int nsteps = gaterSteps(c.s(3));
        const float sm = std::max(0.0005f, c.s(0) * (float)(sl / c.sr));
        const float k = 1.0f - std::exp(-1.0f / (sm * c.sr));
        for (int i = 0; i < n; ++i)
        {
            const int st = (int)((double)(t + i) / sl) % nsteps;
            const float target = steps ? steps[st] : 1.0f;
            lvl += k * (target - lvl);
            L[i] *= lvl; R[i] *= lvl;
        }
    }
};

struct Delay : Module
{
    std::vector<float> b[2]; int mask = 0; int64_t w = 0; double d = 1000; float energy = 0;
    void prepare(float sr) override { int s = 1; while (s < (int)(sr * 8.5f)) s <<= 1; b[0].assign((size_t)s, 0); b[1].assign((size_t)s, 0); mask = s - 1; }
    void reset() override { std::fill(b[0].begin(), b[0].end(), 0.0f); std::fill(b[1].begin(), b[1].end(), 0.0f); energy = 0; }
    inline float rd(int ch, double dd) const
    {
        const double pos = (double)w - dd; const int64_t i = (int64_t)std::floor(pos); const float f = (float)(pos - (double)i);
        const float a = b[ch][(size_t)(i & mask)], c2 = b[ch][(size_t)((i + 1) & mask)]; return a + (c2 - a) * f;
    }
    // Delay output = the delayed signal only (added to the dry path by the engine)
    void runDelay(float* L, float* R, int n, const Ctx& c, float sendGate)
    {
        const double target = std::min((double)mask - 8.0, c.len(0));
        const double k = 1e-5 * std::pow(10000.0, (double)c.s(2));
        const float sp = (c.s(3) - 0.5f) * 2.0f, send = c.s(4) * sendGate, fb = c.s(5) * 0.98f, ret = c.s(6);
        float en = 0;
        for (int i = 0; i < n; ++i)
        {
            d += (target - d) * k;
            const double dl = std::min((double)mask - 8.0, d * (1.0 + 0.5 * std::max(0.0f, -sp))), dr = std::min((double)mask - 8.0, d * (1.0 + 0.5 * std::max(0.0f, sp)));
            const float yl = rd(0, dl), yr = rd(1, dr);
            b[0][(size_t)(w & mask)] = softclip(L[i] * send + yl * fb);
            b[1][(size_t)(w & mask)] = softclip(R[i] * send + yr * fb);
            ++w;
            L[i] = yl * ret; R[i] = yr * ret;
            en = std::max(en, std::fabs(yl) + std::fabs(yr));
        }
        energy = en;
    }
    void run(float*, float*, int, const Ctx&, const Ring&) override {}
};

struct Shuffler : Module
{
    double src = 0, pos = 0, len = 1, lastSrc = 0; bool rev = false;
    bool capture() const override { return true; }
    void pick(const Ctx& c, int64_t now, int histLen)
    {
        const int tm = c.choice(0, 4);
        double a = std::max(64.0, c.len(1)), b = std::max(64.0, c.len(2));
        if (b < a) std::swap(a, b);
        len = a + (b - a) * c.rng->uni();
        if (tm != 0) { const double q = a; len = std::max(a, std::round(len / q) * q); }
        rev = false;
        const double nowD = (double)now;
        if (c.rng->uni() < c.s(5) && lastSrc > 0) src = lastSrc;                 // repeat
        else if (c.rng->uni() < c.s(4))                                          // shuffle
        {
            const double maxBack = std::min((double)histLen - len - 64.0, (double)c.s(3) * 2.0 * c.whole + len);
            src = nowD - len - c.rng->uni() * std::max(0.0, maxBack);
        }
        else src = nowD;                                                         // in order
        if (c.rng->uni() < c.s(6)) rev = true;
        lastSrc = src; pos = 0;
    }
    void start(const Ctx&) override { pos = 0; len = 0; lastSrc = 0; }
    void run(float* L, float* R, int n, const Ctx& c, const Ring& h) override
    {
        for (int i = 0; i < n; ++i)
        {
            const int64_t now = cap + t + i;
            if (pos >= len) pick(c, now, h.size());
            double rp = rev ? src + len - 1 - pos : src + pos;
            if (rp > (double)now) rp = (double)now;
            const float gw = fadeWin(pos, len, std::min(96.0, len * 0.1));
            L[i] = h.at(0, rp) * gw; R[i] = h.at(1, rp) * gw;
            pos += 1;
        }
    }
};

// ======================================================================== engine
class Engine
{
public:
    std::atomic<int> stepOut{ -1 };
    std::atomic<int> activeOut{ 0 };

    Engine()
    {
        mods_[M_MODULATOR] = &modulator_; mods_[M_TAPESTOP] = &tape_; mods_[M_RETRIGGER] = &retrig_; mods_[M_REVERSER] = &rev_;
        mods_[M_STRETCHER] = &stretch_; mods_[M_LOFI] = &lofi_; mods_[M_DISTORTION] = &dist_; mods_[M_GATER] = &gater_;
        mods_[M_DELAY] = &delay_; mods_[M_SHUFFLER] = &shuf_;
    }
    void prepare(double sr)
    {
        sr_ = (float)sr;
        for (int m = 1; m <= kModules; ++m)
        {
            mods_[m]->prepare(sr_);
            if (mods_[m]->capture()) hist_[m].alloc((int)(sr * (m == M_SHUFFLER || m == M_REVERSER ? 11.5 : 6.0)));
        }
        reset();
    }
    void reset()
    {
        for (int m = 1; m <= kModules; ++m) { mods_[m]->reset(); mods_[m]->on = false; mods_[m]->g = 0; mods_[m]->flt[0].reset(); mods_[m]->flt[1].reset(); if (hist_[m].size() > 1) hist_[m].clear(); }
        running_ = false; lastIdx_ = -1; freeBeats_ = 0; held_ = 0;
        for (int l = 0; l < kLanes; ++l) laneOn_[l] = false;
        randPick_ = 0;
    }
    void noteOn() { ++held_; noteTrig_ = true; }
    void noteOff() { held_ = std::max(0, held_ - 1); }

    void process(float* L, float* R, int n, const float* pv, double bpm, double ppq, bool playing)
    {
        bpm = bpm > 1 ? bpm : 120;
        const double bpf = bpm / (60.0 * sr_);
        Ctx c; c.sr = sr_; c.whole = 240.0 / bpm * sr_; c.rng = &rng_;
        gater_.steps = &pv[kGaterBase];
        int order[kModules];
        for (int i = 0; i < kModules; ++i) order[i] = 1 + std::max(0, std::min(kModules - 1, (int)std::lround(pv[kOrderBase + i])));
        float dryL[kChunk], dryR[kChunk], xl[kChunk], xr[kChunk], wl[kChunk], wr[kChunk];
        for (int off = 0; off < n; off += kChunk)
        {
            const int m = std::min(kChunk, n - off);
            float* l = L + off; float* r = R + off;
            const double beatNow = playing ? ppq + (double)off * bpf : freeBeats_;
            sequence(pv, beatNow, playing);
            std::memcpy(dryL, l, sizeof(float) * (size_t)m); std::memcpy(dryR, r, sizeof(float) * (size_t)m);
            bool seen[kLanes] = {};
            for (int oi = 0; oi < kModules; ++oi)
            {
                const int mi = order[oi];
                if (seen[mi]) continue; seen[mi] = true;
                Module& mod = *mods_[mi];
                c.p = &pv[modParam(mi, 0)]; c.mod = mi;
                if (mod.capture()) hist_[mi].push(l, r, m);
                const bool want = laneOn_[mi] || (randPick_ == mi && laneOn_[M_RANDOM]);
                if (want && startEvt_[mi]) { mod.cap = hist_[mi].size() > 1 ? hist_[mi].w - m : 0; mod.t = 0; mod.start(c); }
                const float gTarget = want ? 1.0f : 0.0f;
                const float gStep = (float)m / (sr_ * (want ? 0.002f : 0.004f));
                const float g0 = mod.g;
                mod.g = gTarget > mod.g ? std::min(gTarget, mod.g + gStep) : std::max(gTarget, mod.g - gStep);
                const float mix = c.p[C_MIX], pan = c.p[C_PAN], vol = c.p[C_VOL] * 2.0f;
                const int ft = std::max(0, std::min(4, (int)std::lround(c.p[C_FTYPE] * 4.0f)));
                if (mi == M_DELAY)
                {
                    if (mod.g <= 0.0001f && g0 <= 0.0001f && delay_.energy < 1e-5f) continue;
                    std::memcpy(wl, l, sizeof(float) * (size_t)m); std::memcpy(wr, r, sizeof(float) * (size_t)m);
                    delay_.runDelay(wl, wr, m, c, mod.g);
                    post(mod, wl, wr, m, ft, c, pan, vol);
                    for (int i = 0; i < m; ++i) { l[i] += wl[i] * mix; r[i] += wr[i] * mix; }
                    continue;
                }
                if (mod.g <= 0.0001f && g0 <= 0.0001f) { mod.t += m; continue; }
                std::memcpy(xl, l, sizeof(float) * (size_t)m); std::memcpy(xr, r, sizeof(float) * (size_t)m);
                std::memcpy(wl, l, sizeof(float) * (size_t)m); std::memcpy(wr, r, sizeof(float) * (size_t)m);
                mod.run(wl, wr, m, c, hist_[mi]);
                mod.t += m;
                post(mod, wl, wr, m, ft, c, pan, vol);
                for (int i = 0; i < m; ++i)
                {
                    const float gg = g0 + (mod.g - g0) * (float)(i + 1) / (float)m;
                    const float a = gg * mix;
                    l[i] = xl[i] * (1.0f - a) + wl[i] * a;
                    r[i] = xr[i] * (1.0f - a) + wr[i] * a;
                }
            }
            // master
            const float mmix = pv[kMix], mpan = (pv[kPan] - 0.5f) * 2.0f, mvol = pv[kVolume] * 2.0f;
            const float pl = mpan > 0 ? 1.0f - mpan : 1.0f, pr = mpan < 0 ? 1.0f + mpan : 1.0f;
            const bool sc = pv[kSoftClip] >= 0.5f;
            for (int i = 0; i < m; ++i)
            {
                float ol = (dryL[i] * (1 - mmix) + l[i] * mmix) * mvol * pl, orr = (dryR[i] * (1 - mmix) + r[i] * mmix) * mvol * pr;
                if (sc) { ol = softclip(ol); orr = softclip(orr); }
                if (!(std::fabs(ol) < 50.0f)) ol = 0; if (!(std::fabs(orr) < 50.0f)) orr = 0;
                l[i] = ol; r[i] = orr;
            }
            freeBeats_ += (double)m * bpf;
        }
    }

private:
    void post(Module& mod, float* wl, float* wr, int m, int ft, const Ctx& c, float pan, float vol)
    {
        if (ft > 0)
        {
            const int typ = ft == 1 ? 1 : (ft == 2 ? 2 : (ft == 3 ? 3 : 4));
            mod.flt[0].set(filterHz(c.p[C_FREQ]), filterQ(c.p[C_Q]), c.sr); mod.flt[1].set(filterHz(c.p[C_FREQ]), filterQ(c.p[C_Q]), c.sr);
            for (int i = 0; i < m; ++i) { wl[i] = mod.flt[0].tick(wl[i], typ); wr[i] = mod.flt[1].tick(wr[i], typ); }
        }
        const float p = (pan - 0.5f) * 2.0f;
        const float gl = (p > 0 ? 1.0f - p : 1.0f) * vol, gr = (p < 0 ? 1.0f + p : 1.0f) * vol;
        for (int i = 0; i < m; ++i) { wl[i] *= gl; wr[i] *= gr; }
    }

    static int logicalStep(double pos, float swing)
    {
        const double pair = std::floor(pos * 0.5), within = pos - pair * 2.0;
        return (int)pair * 2 + (within >= 1.0 + swing * 0.5 ? 1 : 0);
    }

    void sequence(const float* pv, double beatNow, bool playing)
    {
        for (int l = 0; l < kLanes; ++l) startEvt_[l] = false;
        const int trig = (int)std::lround(pv[kTrigger]);
        bool run = false; double pos = 0;
        if (trig == 0) { run = playing; pos = beatNow; }
        else if (trig == 3) { run = true; pos = beatNow; }
        else
        {
            if (noteTrig_) { origin_ = beatNow; latched_ = true; lastIdx_ = -1; reseed(pv); }
            noteTrig_ = false;
            run = trig == 1 ? held_ > 0 : latched_;
            if (trig == 2 && !playing && wasPlaying_) latched_ = false, run = false;
            pos = beatNow - origin_;
        }
        wasPlaying_ = playing;
        if (run && !running_) { reseed(pv); lastIdx_ = -1; }
        running_ = run;
        const int divs = std::max(2, std::min(8, (int)std::lround(pv[kDivs]))), beats = std::max(1, std::min(8, (int)std::lround(pv[kBeats])));
        const int N = std::min(kMaxSteps, divs * beats);
        int idx = -1;
        if (run && pos >= 0)
        {
            const int ls = logicalStep(pos * (double)divs, pv[kSwing]);
            if (pv[kLoop] >= 0.5f) idx = ((ls % N) + N) % N;
            else idx = ls < N ? ls : -1;
        }
        if (idx != lastIdx_)
        {
            int mask = 0;
            for (int l = 0; l < kLanes; ++l)
            {
                int v = 0;
                if (idx >= 0 && pv[kMuteBase + l] < 0.5f) v = (int)std::lround(pv[stepParam(l, idx)]);
                const bool prevOn = laneOn_[l];
                bool startHere = false;
                if (v == 1) startHere = true;
                else if (v == 2 && (!prevOn || lastIdx_ < 0 || idx == 0 || (lastIdx_ >= 0 && idx < lastIdx_))) startHere = true;
                laneOn_[l] = v != 0;
                if (laneOn_[l] && startHere) startEvt_[l] = true;
                if (laneOn_[l]) mask |= 1 << l;
            }
            if (startEvt_[M_RANDOM]) pickRandom(pv);
            if (laneOn_[M_RANDOM] && startEvt_[M_RANDOM] && randPick_ > 0) startEvt_[randPick_] = true;
            lastIdx_ = idx;
            stepOut.store(idx, std::memory_order_relaxed);
            activeOut.store(mask, std::memory_order_relaxed);
        }
    }
    void reseed(const float* pv) { rng_.seed((uint32_t)std::lround(pv[kSeed]) + 1u); }
    void pickRandom(const float* pv)
    {
        float tot = 0;
        for (int m = 1; m <= kModules; ++m) tot += pv[modParam(m, C_WEIGHT)];
        randPick_ = 0;
        if (tot <= 0.0001f) return;
        float x = rng_.uni() * tot;
        for (int m = 1; m <= kModules; ++m) { x -= pv[modParam(m, C_WEIGHT)]; if (x <= 0) { randPick_ = m; break; } }
        if (randPick_ == 0) randPick_ = kModules;
    }

    float sr_ = 44100;
    Module* mods_[kLanes] = {};
    Ring hist_[kLanes];
    Modulator modulator_; TapeStop tape_; Retrigger retrig_; Reverser rev_; Stretcher stretch_;
    Lofi lofi_; Distortion dist_; Gater gater_; Delay delay_; Shuffler shuf_;
    Rng rng_;
    bool laneOn_[kLanes] = {}, startEvt_[kLanes] = {};
    int lastIdx_ = -1, randPick_ = 0, held_ = 0;
    bool running_ = false, noteTrig_ = false, latched_ = false, wasPlaying_ = false;
    double origin_ = 0, freeBeats_ = 0;
};

} // namespace pp

#endif
