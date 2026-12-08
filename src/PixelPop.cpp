// PixelPop.cpp - ECHOSCAPE Pixel Pop: a step-sequenced glitch multi-effect for the MPC.
//
// SPDX-License-Identifier: MIT
//
// Eleven lanes (Randomizer + ten modules: Modulator, Tape Stop, Retrigger, Reverser, Stretcher,
// Lofi, Distortion, Gater, Delay, Shuffler) of up to 64 steps (8 beats x up to 8 divisions).
// Loads Glitch 2 banks (.g2bnk / .g2prg) from the MPC drive; this is an original implementation
// that reads those preset files, not a copy of that plugin.
//
// A worker thread does all file reading and the dice/mutate actions; the audio thread only
// reads parameters.

#include "mpc_plugin.h"

#include "pp_params.h"
#include "pp_engine.h"
#include "pp_g2.h"

#include <atomic>
#include <chrono>
#include <memory>
#include <mutex>
#include <thread>

using namespace pp;

class PixelPop : public mpc::Plugin
{
public:
    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo i;
        i.name = "Pixel Pop";
        i.vendor = "ECHOSCAPE";
        i.uniqueId = MPC_FOURCC('E', 'C', '4', 'p');   // == plugin.json "uid"
        i.version = 1000;
        i.isInstrument = false;
        i.numInputs = 2; i.numOutputs = 2;
        return i;
    }

    PixelPop() : mpc::Plugin(makeInfo())
    {
        engine_.reset(new Engine());
        registerParams(*this);
        if (numParams() != kNumParams) mpc::log("Pixel Pop: parameter count mismatch %d vs %d", numParams(), (int)kNumParams);
        addFactoryPrograms();
        worker_ = std::thread([this] { workerMain(); });
    }
    ~PixelPop() override { quit_.store(true); if (worker_.joinable()) worker_.join(); }

    void prepare(double sr, int) override { engine_->prepare(sr); }
    void reset() override { engine_->reset(); }

    void process(mpc::ProcessContext& ctx) override
    {
        for (int i = 0; i < kNumParams; ++i) pv_[i] = get(i);
        float* L = ctx.outputs[0];
        float* R = ctx.numOutputs > 1 ? ctx.outputs[1] : ctx.outputs[0];
        for (int ch = 0; ch < 2; ++ch)
        {
            float* o = ch == 0 ? L : R;
            const float* in = (ctx.inputs != nullptr && ch < ctx.numInputs && ctx.inputs[ch] != nullptr) ? ctx.inputs[ch]
                            : ((ctx.inputs != nullptr && ctx.numInputs > 0 && ctx.inputs[0] != nullptr) ? ctx.inputs[0] : nullptr);
            if (o == R && R == L) break;
            for (int i = 0; i < ctx.numFrames; ++i) o[i] = in ? in[i] : 0.0f;
        }
        for (int i = 0; i < ctx.numMidiEvents; ++i)
        {
            const mpc::MidiEvent& e = ctx.midi[i];
            if (e.isNoteOn()) engine_->noteOn(); else if (e.isNoteOff()) engine_->noteOff();
        }
        const bool playing = ctx.transport.playing && ctx.transport.ppqValid;
        const double bpm = ctx.transport.tempoValid ? ctx.transport.bpm : 120.0;
        if (R == L) { static thread_local float tmp[8192]; const int n = std::min(ctx.numFrames, 8192); for (int i = 0; i < n; ++i) tmp[i] = L[i]; engine_->process(L, tmp, n, pv_, bpm, ctx.transport.ppqPos, playing); return; }
        engine_->process(L, R, ctx.numFrames, pv_, bpm, ctx.transport.ppqPos, playing);
    }

    bool formatValue(int index, float plain, std::string& out) override
    {
        char t[64];
        auto pct = [&](float v) { std::snprintf(t, sizeof t, "%d%%", (int)std::lround(v * 100.0f)); out = t; return true; };
        auto bip = [&](float v) { std::snprintf(t, sizeof t, "%+d%%", (int)std::lround((v - 0.5f) * 200.0f)); out = t; return true; };
        auto panTxt = [&](float v) { const int p = (int)std::lround((v - 0.5f) * 200.0f); if (p == 0) out = "C"; else { std::snprintf(t, sizeof t, "%s%d", p < 0 ? "L" : "R", std::abs(p)); out = t; } return true; };
        auto msTxt = [&](float v) { const float s = 0.0001f * std::pow(10000.0f, v); if (s < 1.0f) std::snprintf(t, sizeof t, "%.1f ms", s * 1000.0f); else std::snprintf(t, sizeof t, "%.2f s", s); out = t; return true; };
        switch (index)
        {
            case kVolume: std::snprintf(t, sizeof t, "%d%%", (int)std::lround(plain * 200.0f)); out = t; return true;
            case kMix: return pct(plain);
            case kPan: return panTxt(plain);
            case kSwing: return pct(plain);
            case kBank:
            {
                if (!libReady_.load(std::memory_order_acquire)) { out = "scanning..."; return true; }
                const g2::BankFile* b = lib_.bank(plain); out = b ? b->name : "(no Glitch2_Presets found)"; trim(out); return true;
            }
            case kProgram:
            {
                if (!libReady_.load(std::memory_order_acquire)) { out = "-"; return true; }
                const g2::BankFile* b = lib_.bank(get(kBank));
                const int k = (int)std::lround(plain) - 1;
                if (b && k >= 0 && k < (int)b->programNames.size()) { std::snprintf(t, sizeof t, "%d  ", k + 1); out = t + b->programNames[(size_t)k]; }
                else { std::snprintf(t, sizeof t, "%d", k + 1); out = t; }
                trim(out); return true;
            }
            case kLoaded: { std::lock_guard<std::mutex> lk(nameMutex_); out = loaded_; trim(out); return true; }
            case kStep: { const int s = (int)std::lround(plain * (kMaxSteps - 1)); std::snprintf(t, sizeof t, "%d", s + 1); out = t; return true; }
            default: break;
        }
        if (index >= kStepBase && index < kNumParams) { const int v = (int)std::lround(plain); out = v == 1 ? "Start" : (v == 2 ? "Hold" : "Off"); return true; }
        if (index >= kGaterBase && index < kGaterBase + kGaterSteps) return pct(plain);
        if (index >= kModBase && index < kGaterBase)
        {
            const int m = 1 + (index - kModBase) / kModParams, s = (index - kModBase) % kModParams;
            if (s == C_WEIGHT || s == C_MIX) return pct(plain);
            if (s == C_PAN) return panTxt(plain);
            if (s == C_VOL) { std::snprintf(t, sizeof t, "%d%%", (int)std::lround(plain * 200.0f)); out = t; return true; }
            if (s == C_FREQ) { const float hz = filterHz(plain); if (hz >= 1000) std::snprintf(t, sizeof t, "%.1f kHz", hz / 1000.0f); else std::snprintf(t, sizeof t, "%d Hz", (int)hz); out = t; return true; }
            if (s == C_Q) { std::snprintf(t, sizeof t, "%.2f", filterQ(plain)); out = t; return true; }
            if (s == C_FTYPE) return false;
            const int k = s - 7;
            if (slotChoices(m, k) > 0) return false;
            const std::string nm = slotName(m, k);
            auto timing = [&](int ts) { return std::max(0, std::min(3, (int)std::lround(get(modParam(m, 7 + ts))))); };
            if (m == M_MODULATOR)
            {
                if (k == 0) { const float hz = 0.1f * std::pow(100000.0f, plain); std::snprintf(t, sizeof t, hz < 10 ? "%.2f Hz" : (hz < 1000 ? "%.0f Hz" : "%.0f Hz"), hz); out = t; return true; }
                if (k == 3) return bip(plain);
                if (k == 4 || k == 5) return msTxt(plain);
                if (k == 6) { std::snprintf(t, sizeof t, "%+d deg", (int)std::lround((plain - 0.5f) * 360.0f)); out = t; return true; }
                return pct(plain);
            }
            if (isTimeSlot(m, k)) { const int ts = timingSlot(m), tm = ts >= 0 ? timing(ts) : 1; out = noteText(knobLength(plain, tm, knobA(m, k), knobK(m)), tm); return true; }
            if (m == M_GATER && k == 3) { std::snprintf(t, sizeof t, "%d steps", gaterSteps(plain)); out = t; return true; }
            if (m == M_STRETCHER)
            {
                if (k == 0) { std::snprintf(t, sizeof t, "%d%%", (int)std::lround((0.05f + 0.95f * plain) * 100.0f)); out = t; return true; }
                if (k == 1) { std::snprintf(t, sizeof t, "%.0f ms", 4.0 * std::pow(2.0, plain * 7.0)); out = t; return true; }
                if (k == 3) return bip(plain);
                if (k == 4 || k == 5) return msTxt(plain);
                return pct(plain);
            }
            if (m == M_LOFI)
            {
                if (k == 0) { const float hz = 100.0f * std::pow(220.5f, plain); std::snprintf(t, sizeof t, hz >= 1000 ? "%.1f kHz" : "%.0f Hz", hz >= 1000 ? hz / 1000.0f : hz); out = t; return true; }
                if (k == 1) { std::snprintf(t, sizeof t, "%d bit", 1 + (int)std::lround(plain * 12.0f)); out = t; return true; }
                if (k == 3) return bip(plain);
                return msTxt(plain);
            }
            if (m == M_DISTORTION) { if (k == 1) { std::snprintf(t, sizeof t, "%.1f dB", plain * 48.0f); out = t; return true; } if (k == 2) return bip(plain); return pct(plain); }
            if (m == M_DELAY) { if (k == 3) return bip(plain); return pct(plain); }
            (void)nm;
            return pct(plain);
        }
        return false;
    }

    void saveExtraState(std::vector<uint8_t>& out) override
    {
        std::lock_guard<std::mutex> lk(nameMutex_);
        out.assign({ 'P', 'X', 'P', '1' });
        const size_t n = std::min<size_t>(loaded_.size(), 200);
        out.push_back((uint8_t)n); out.insert(out.end(), loaded_.begin(), loaded_.begin() + (long)n);
    }
    void loadExtraState(const uint8_t* d, size_t n) override
    {
        resync_.store(true);
        if (n < 5 || std::memcmp(d, "PXP1", 4) != 0) return;
        const size_t l = d[4]; if (5 + l > n) return;
        std::lock_guard<std::mutex> lk(nameMutex_); loaded_.assign((const char*)d + 5, l);
    }

private:
    static void trim(std::string& s) { if (s.size() > 36) s = s.substr(0, 35) + "~"; }

    // ------------------------------------------------------------------ worker
    void setv(int i, float v) { set(i, v); }

    void randomPattern(Rng& r, bool keepExisting)
    {
        const int N = std::min(kMaxSteps, getInt(kBeats) * getInt(kDivs));
        if (!keepExisting) for (int l = 0; l < kLanes; ++l) for (int s = 0; s < kMaxSteps; ++s) setv(stepParam(l, s), 0.0f);
        float w[kLanes]; float tot = 0;
        w[0] = 0.35f; tot += w[0];
        for (int m = 1; m <= kModules; ++m) { w[m] = get(modParam(m, C_WEIGHT)); tot += w[m]; }
        int s = 0;
        while (s < N)
        {
            if (r.uni() < 0.3f) { s += 1 + (int)(r.uni() * 2.0f); continue; }
            float x = r.uni() * tot; int lane = kLanes - 1;
            for (int l = 0; l < kLanes; ++l) { x -= w[l]; if (x <= 0) { lane = l; break; } }
            const int len = 1 + (int)(r.uni() * r.uni() * 6.0f);
            for (int k = 0; k < len && s + k < N; ++k) setv(stepParam(lane, s + k), k == 0 ? 1.0f : 2.0f);
            s += len;
        }
        for (int l = 0; l < kLanes; ++l) tidyStarts(l);
    }
    // starts that follow an empty step don't need the explicit retrigger value
    void tidyStarts(int lane)
    {
        int prev = 0;
        for (int s = 0; s < kMaxSteps; ++s) { const int v = getInt(stepParam(lane, s)); if (v == 1 && prev == 0) setv(stepParam(lane, s), 2.0f); prev = v; }
    }
    void laneDice(Rng& r, int lane)
    {
        const int N = std::min(kMaxSteps, getInt(kBeats) * getInt(kDivs));
        for (int s = 0; s < kMaxSteps; ++s) setv(stepParam(lane, s), 0.0f);
        int s = 0;
        while (s < N)
        {
            if (r.uni() < 0.62f) { ++s; continue; }
            const int len = 1 + (int)(r.uni() * 4.0f);
            for (int k = 0; k < len && s + k < N; ++k) setv(stepParam(lane, s + k), k == 0 ? 1.0f : 2.0f);
            s += len + 1;
        }
        tidyStarts(lane);
    }
    void randomModules(Rng& r, float amount)
    {
        for (int m = 1; m <= kModules; ++m)
            for (int sl = 0; sl < kModParams; ++sl)
            {
                if (sl == C_PAN || sl == C_VOL) continue;
                const int idx = modParam(m, sl);
                if (sl == C_FTYPE) { if (amount >= 1.0f) setv(idx, r.uni() < 0.6f ? 0.0f : (float)(1 + (int)(r.uni() * 4.0f))); continue; }
                if (sl >= 7 && std::string(slotName(m, sl - 7)).empty()) continue;
                const int nc = sl >= 7 ? slotChoices(m, sl - 7) : 0;
                if (nc > 0) { if (amount >= 1.0f || r.uni() < amount) setv(idx, (float)(int)(r.uni() * (float)nc)); continue; }
                float v = get(idx);
                v = amount >= 1.0f ? r.uni() : clampf(v + (r.uni() * 2.0f - 1.0f) * amount, 0.0f, 1.0f);
                if (sl == C_MIX && amount >= 1.0f) v = 0.6f + 0.4f * r.uni();
                setv(idx, v);
            }
    }
    void mutatePattern(Rng& r)
    {
        const int N = std::min(kMaxSteps, getInt(kBeats) * getInt(kDivs));
        for (int l = 0; l < kLanes; ++l)
            for (int s = 0; s < N; ++s)
            {
                const int v = getInt(stepParam(l, s));
                if (v == 1 && r.uni() < 0.25f)
                {   // nudge a block start one step
                    const int d = r.uni() < 0.5f ? -1 : 1;
                    const int ns = s + d;
                    if (ns >= 0 && ns < N && getInt(stepParam(l, ns)) == 0) { setv(stepParam(l, ns), 1.0f); setv(stepParam(l, s), d > 0 ? 0.0f : 2.0f); if (d > 0) ++s; }
                }
            }
    }

    void workerMain()
    {
        lib_.build();
        libReady_.store(true, std::memory_order_release);
        mpc::log("Pixel Pop: Glitch 2 library %s (%d banks, %d programs)", lib_.root.empty() ? "not found" : lib_.root.c_str(), (int)lib_.banks.size(), lib_.programCount);
        const g2::BankFile* lastBank = nullptr; int lastProg = -1;
        bool first = true; float tick = 0;
        Rng r; r.seed((uint32_t)std::chrono::steady_clock::now().time_since_epoch().count());
        std::vector<float> v((size_t)kNumParams);
        int lastStep = -2;
        while (!quit_.load(std::memory_order_acquire))
        {
            const g2::BankFile* b = lib_.bank(get(kBank));
            const int pr = getInt(kProgram);
            if (first || resync_.exchange(false)) { lastBank = b; lastProg = pr; first = false; }
            if (b && (b != lastBank || pr != lastProg))
            {
                lastBank = b; lastProg = pr;
                std::string txt;
                if (g2::Library::readText(b->path, txt))
                {
                    const auto progs = g2::programs(txt);
                    const int k = std::max(0, std::min((int)progs.size() - 1, pr - 1));
                    if (!progs.empty())
                    {
                        for (int i = 0; i < kNumParams; ++i) v[(size_t)i] = param(i).def;
                        if (g2::importProgram(txt, progs[(size_t)k], v.data()))
                        {
                            for (int i = 0; i < kNumParams; ++i)
                            {
                                if (i == kBank || i == kProgram || (i >= kLoaded && i <= kActive) || (i >= kMuteBase && i < kStepBase)) continue;
                                if (i >= kRandScene && i <= kClear) continue;
                                setv(i, v[(size_t)i]);
                            }
                            { std::lock_guard<std::mutex> lk(nameMutex_); loaded_ = progs[(size_t)k].name.empty() ? b->name : progs[(size_t)k].name; }
                            tick += 0.0137f; if (tick > 1) tick -= 1; setNormalised(kLoaded, tick);
                        }
                    }
                }
            }
            // dice actions (momentary buttons)
            if (getBool(kRandScene)) { randomModules(r, 1.0f); randomPattern(r, false); setv(kSeed, (float)(r.next() % 1000000u)); setv(kRandScene, 0); rename("Random Scene"); }
            if (getBool(kRandPattern)) { randomPattern(r, false); setv(kRandPattern, 0); }
            if (getBool(kMutate)) { randomModules(r, 0.12f); mutatePattern(r); setv(kMutate, 0); }
            if (getBool(kClear)) { for (int l = 0; l < kLanes; ++l) for (int s = 0; s < kMaxSteps; ++s) setv(stepParam(l, s), 0.0f); setv(kClear, 0); }
            for (int l = 0; l < kLanes; ++l) if (getBool(kLaneRandBase + l)) { laneDice(r, l); setv(kLaneRandBase + l, 0); }
            const int st = engine_->stepOut.load(std::memory_order_relaxed);
            if (st != lastStep) { lastStep = st; setNormalised(kStep, st < 0 ? 0.0f : (float)st / (float)(kMaxSteps - 1)); }
            std::this_thread::sleep_for(std::chrono::milliseconds(12));
        }
    }
    void rename(const char* n) { std::lock_guard<std::mutex> lk(nameMutex_); loaded_ = n; }

    // ------------------------------------------------------------------ factory programs
    struct Prog
    {
        std::vector<float> v;
        explicit Prog(PixelPop& pl) : v((size_t)kNumParams) { for (int i = 0; i < kNumParams; ++i) v[(size_t)i] = pl.param(i).def; for (int l = 0; l < kLanes; ++l) lane(l, ""); }
        Prog& s(int i, float x) { v[(size_t)i] = x; return *this; }
        Prog& mp(int m, int slot, float x) { v[(size_t)modParam(m, slot)] = x; return *this; }
        Prog& lane(int l, const char* pat)
        {
            const std::string p = pat;
            char prev = '-';
            for (int i = 0; i < kMaxSteps; ++i) { const char c = i < (int)p.size() ? p[(size_t)i] : '-'; v[(size_t)stepParam(l, i)] = c == '*' ? (prev == '-' ? 2.0f : 1.0f) : (c == '+' ? 2.0f : 0.0f); prev = c; }
            return *this;
        }
        Prog& gate(std::initializer_list<float> g) { int i = 0; for (float x : g) { if (i < kGaterSteps) v[(size_t)(kGaterBase + i)] = x; ++i; } return *this; }
    };
    void addFactoryPrograms()
    {
        auto add = [&](const char* n, Prog& p) { addProgram(n, p.v); };
        { Prog p(*this); p.s(kBeats, 8).s(kDivs, 4)
            .lane(M_RETRIGGER, "------------*+++----------*+*+*+")
            .lane(M_REVERSER,  "--------*+++--------------------")
            .lane(M_TAPESTOP,  "------------------------*+++++++")
            .mp(M_RETRIGGER, 8, 0.33f).mp(M_RETRIGGER, 9, 0.5f).mp(M_RETRIGGER, 10, 0.4f); add("Bubblegum Stutter", p); }
        { Prog p(*this); p.s(kBeats, 8).s(kDivs, 4)
            .lane(M_TAPESTOP,  "------------*+++----------*+++++")
            .lane(M_LOFI,      "*+++++++++++------------*+++++++")
            .mp(M_TAPESTOP, 7, 0.45f).mp(M_TAPESTOP, 8, 0.2f).mp(M_LOFI, 7, 0.62f).mp(M_LOFI, 8, 0.5f).mp(M_LOFI, C_MIX, 0.6f); add("Y2K Tapestop", p); }
        { Prog p(*this); p.s(kBeats, 8).s(kDivs, 4).s(kSeed, 777)
            .lane(M_RANDOM,    "*+*+*+*+--------*+*+*+*+*+*+*+*+")
            .mp(M_SHUFFLER, C_WEIGHT, 1.0f).mp(M_RETRIGGER, C_WEIGHT, 0.9f).mp(M_REVERSER, C_WEIGHT, 0.6f).mp(M_DELAY, C_WEIGHT, 0.0f).mp(M_MODULATOR, C_WEIGHT, 0.2f); add("Digicore Dice", p); }
        { Prog p(*this); p.s(kBeats, 8).s(kDivs, 4)
            .lane(M_GATER, "*+++++++++++++++++++++++++++++++")
            .mp(M_GATER, 8, 0.4f).mp(M_GATER, 7, 0.15f).mp(M_GATER, 10, 1.0f)
            .gate({ 1, 0, 1, 0.3f, 1, 0, 0.8f, 0, 1, 0, 1, 0.3f, 1, 0.6f, 0.2f, 1 }); add("Glossy Gate", p); }
        { Prog p(*this); p.s(kBeats, 8).s(kDivs, 4)
            .lane(M_SHUFFLER, "*+++++++++++++++++++++++++++++++")
            .mp(M_SHUFFLER, 7, 1.0f).mp(M_SHUFFLER, 8, 0.5f).mp(M_SHUFFLER, 9, 0.33f).mp(M_SHUFFLER, 10, 0.6f).mp(M_SHUFFLER, 11, 0.7f).mp(M_SHUFFLER, 12, 0.35f).mp(M_SHUFFLER, 13, 0.15f); add("Nightcore Chop", p); }
        { Prog p(*this); p.s(kBeats, 8).s(kDivs, 4)
            .lane(M_LOFI,       "*+++----*+++----*+++----*+++++++")
            .lane(M_DISTORTION, "----*+------*+------------*+++++")
            .mp(M_LOFI, 7, 0.4f).mp(M_LOFI, 8, 0.25f).mp(M_DISTORTION, 7, 2.0f).mp(M_DISTORTION, 8, 0.45f); add("Pixel Crush", p); }
        { Prog p(*this); p.s(kBeats, 8).s(kDivs, 4)
            .lane(M_DELAY,    "*+------*+------*+------*+++++++")
            .lane(M_REVERSER, "--------------------------*+++++")
            .mp(M_DELAY, 7, 0.333f).mp(M_DELAY, 8, 3.0f).mp(M_DELAY, 11, 0.8f).mp(M_DELAY, 12, 0.55f).mp(M_DELAY, C_FTYPE, 3.0f).mp(M_DELAY, C_FREQ, 0.7f); add("Sparkle Delay", p); }
        { Prog p(*this); p.s(kBeats, 8).s(kDivs, 4)
            .lane(M_RETRIGGER, "----------------*+++++++++++++++")
            .mp(M_RETRIGGER, 8, 0.17f).mp(M_RETRIGGER, 9, 0.67f).mp(M_RETRIGGER, 10, 0.0f).mp(M_RETRIGGER, 11, 0.1f).mp(M_RETRIGGER, C_FTYPE, 2.0f).mp(M_RETRIGGER, C_FREQ, 0.35f); add("Hyper Roll Build", p); }
        { Prog p(*this); p.s(kBeats, 8).s(kDivs, 4)
            .lane(M_REVERSER, "*+++++++--------*+++++++++++++++")
            .lane(M_DELAY,    "*+++++++--------*+++++++++++++++")
            .mp(M_REVERSER, 7, 0.0f).mp(M_REVERSER, 9, 0.3f).mp(M_DELAY, 7, 0.375f).mp(M_DELAY, 11, 0.4f).mp(M_DELAY, 12, 0.6f); add("Vapor Reverse", p); }
        { Prog p(*this); p.s(kBeats, 8).s(kDivs, 4)
            .lane(M_STRETCHER, "*+++++++--------*+++++++--------")
            .lane(M_MODULATOR, "--------*+++----*+++------------")
            .mp(M_STRETCHER, 7, 0.4f).mp(M_STRETCHER, 8, 0.3f).mp(M_STRETCHER, 13, 0.3f).mp(M_MODULATOR, 7, 0.55f).mp(M_MODULATOR, 9, 0.2f); add("Chipmunk Grain", p); }
        { Prog p(*this); p.s(kBeats, 4).s(kDivs, 8)
            .lane(M_RETRIGGER, "*+*+*+*+--------*+++*+++--------")
            .lane(M_LOFI,      "--------*+++++++--------*+++++++")
            .mp(M_RETRIGGER, 8, 0.33f).mp(M_RETRIGGER, 9, 0.5f).mp(M_LOFI, 7, 0.55f).mp(M_LOFI, 8, 0.33f); add("8-Bit Stutter", p); }
        { Prog p(*this); p.s(kBeats, 8).s(kDivs, 4).s(kSeed, 4242)
            .lane(M_RANDOM, "*+--*+--*+*+--*+*+--*+--*+*+*+*+")
            .mp(M_TAPESTOP, C_WEIGHT, 0.4f).mp(M_STRETCHER, C_WEIGHT, 0.5f).mp(M_DELAY, C_WEIGHT, 0.1f); add("Chaos Candy (8 beats)", p); }
    }

    std::unique_ptr<Engine> engine_;
    float pv_[kNumParams] = {};
    g2::Library lib_;
    std::atomic<bool> libReady_{ false }, quit_{ false }, resync_{ true };
    std::mutex nameMutex_;
    std::string loaded_ = "Pixel Pop";
    std::thread worker_;
};

MPC_PLUGIN_ENTRY(PixelPop)
