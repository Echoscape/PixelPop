// pp_g2.h - reads Glitch 2 bank (.g2bnk) and program (.g2prg) files into Pixel Pop parameters.
//
// SPDX-License-Identifier: MIT
//
// The files are plain XML written by the original plugin:
//   <GlitchDocument> <ProgramN> Name, TriggerMode, MasterMix/Panning/Volume, DeviceOrder,
//   ActiveSceneIndex, SoftClip, <SceneK> ParameterValues (11 blocks of 10/20 normalised values),
//   <Sequencer> NumBeats, NumStepsPerBeat, LoopEnabled, Sequence0..10 ("*" start, "+" hold, "-" off)
//   </Sequencer> Seed, GaterVolumeSteps </SceneK> </ProgramN> </GlitchDocument>
// ParameterValues layout: module m (1..10) starts at 10 + 20*(m-1): 7 common values
// (randomizer weight, mix, pan, volume, filter type, freq, Q) then up to 7 module values.
//
// Library locations searched (first that exists): $PP_G2_PATH, <plugin>/Content/Glitch2_Presets,
// <drive>/Glitch2_Presets, <drive>/Glitch2/Glitch2_Presets, <drive>/VST Sound Banks/Glitch2_Presets,
// <drive>/VST Sound Banks/Glitch2 - and the same on other drives. Not realtime-safe.

#ifndef PP_G2_H
#define PP_G2_H

#include "mpc_resources.h"
#include "pp_params.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <string>
#include <vector>

#if !defined(_WIN32)
  #include <dirent.h>
  #include <sys/stat.h>
#endif

namespace pp {
namespace g2 {

inline std::string lower(std::string s) { for (char& c : s) c = (char)std::tolower((unsigned char)c); return s; }

// returns the inner text of the first <tag>..</tag> in [from, to), or npos-range when missing
inline bool element(const std::string& x, const std::string& tag, size_t from, size_t to, size_t& ib, size_t& ie)
{
    const std::string open = "<" + tag + ">", close = "</" + tag + ">";
    const size_t a = x.find(open, from);
    if (a == std::string::npos || a >= to) return false;
    const size_t b = x.find(close, a + open.size());
    if (b == std::string::npos || b > to) return false;
    ib = a + open.size(); ie = b; return true;
}
inline std::string text(const std::string& x, const std::string& tag, size_t from, size_t to, const char* def = "")
{
    size_t a, b; if (!element(x, tag, from, to, a, b)) return def;
    std::string s = x.substr(a, b - a);
    // unescape the few XML entities names may contain
    const char* ent[5][2] = { { "&amp;", "&" }, { "&lt;", "<" }, { "&gt;", ">" }, { "&quot;", "\"" }, { "&apos;", "'" } };
    for (auto& e : ent) { size_t p; while ((p = s.find(e[0])) != std::string::npos) s.replace(p, std::string(e[0]).size(), e[1]); }
    return s;
}
inline std::vector<float> floats(const std::string& s)
{
    std::vector<float> v; const char* p = s.c_str(); char* e = nullptr;
    while (*p) { const double d = std::strtod(p, &e); if (e == p) { ++p; continue; } v.push_back((float)d); p = e; }
    return v;
}

struct ProgramSpan { size_t b, e; std::string name; };

// Splits a document into programs (a .g2prg is one program).
inline std::vector<ProgramSpan> programs(const std::string& x)
{
    std::vector<ProgramSpan> out;
    for (int i = 0; i < 16; ++i)
    {
        size_t a, b;
        if (!element(x, "Program" + std::to_string(i), 0, x.size(), a, b)) continue;
        out.push_back({ a, b, text(x, "Name", a, b, "") });
    }
    if (out.empty() && x.find("<Scene") != std::string::npos) out.push_back({ 0, x.size(), text(x, "Name", 0, x.size(), "Program") });
    return out;
}

// Writes the program's active scene into pv (plain values; module values are normalised).
inline bool importProgram(const std::string& x, const ProgramSpan& ps, float* pv)
{
    const size_t B = ps.b, E = ps.e;
    const int trig = std::atoi(text(x, "TriggerMode", B, E, "0").c_str());
    pv[kTrigger] = (float)std::max(0, std::min(2, trig));
    pv[kMix] = std::strtof(text(x, "MasterMix", B, E, "1").c_str(), nullptr);
    pv[kPan] = std::strtof(text(x, "MasterPanning", B, E, "0.5").c_str(), nullptr);
    pv[kVolume] = std::strtof(text(x, "MasterVolume", B, E, "0.5").c_str(), nullptr);
    pv[kSoftClip] = lower(text(x, "SoftClip", B, E, "false")) == "true" ? 1.0f : 0.0f;
    // processing order: the bank lists device indices 0..10 (0 = randomizer)
    {
        const std::vector<float> ord = floats(text(x, "DeviceOrder", B, E, ""));
        int k = 0;
        for (float f : ord) { const int d = (int)f; if (d >= 1 && d <= kModules && k < kModules) pv[kOrderBase + k++] = (float)(d - 1); }
        for (int m = 1; m <= kModules && k < kModules; ++m)
        {
            bool have = false; for (int j = 0; j < k; ++j) if ((int)pv[kOrderBase + j] == m - 1) have = true;
            if (!have) pv[kOrderBase + k++] = (float)(m - 1);
        }
    }
    const int sceneIdx = std::atoi(text(x, "ActiveSceneIndex", B, E, "0").c_str());
    size_t sb, se;
    if (!element(x, "Scene" + std::to_string(sceneIdx), B, E, sb, se) && !element(x, "Scene0", B, E, sb, se)) return false;
    const std::vector<float> v = floats(text(x, "ParameterValues", sb, se, ""));
    for (int m = 1; m <= kModules; ++m)
    {
        const size_t base = 10 + 20 * (size_t)(m - 1);
        for (int s = 0; s < kModParams; ++s)
        {
            if (base + (size_t)s >= v.size()) break;
            float val = std::max(0.0f, std::min(1.0f, v[base + (size_t)s]));
            const int idx = modParam(m, s);
            if (s == C_FTYPE) val = (float)std::lround(val * 4.0f);
            else if (s >= 7)
            {
                const int nc = slotChoices(m, s - 7);
                if (nc > 0) val = (float)std::lround(val * (float)(nc - 1));
            }
            pv[idx] = val;
        }
    }
    size_t qb, qe;
    if (element(x, "Sequencer", sb, se, qb, qe))
    {
        pv[kBeats] = (float)std::max(1, std::min(8, std::atoi(text(x, "NumBeats", qb, qe, "4").c_str())));
        pv[kDivs] = (float)std::max(2, std::min(8, std::atoi(text(x, "NumStepsPerBeat", qb, qe, "4").c_str())));
        pv[kLoop] = lower(text(x, "LoopEnabled", qb, qe, "true")) == "true" ? 1.0f : 0.0f;
        for (int l = 0; l < kLanes; ++l)
        {
            const std::string s = text(x, "Sequence" + std::to_string(l), qb, qe, "");
            char prev = '-';
            for (int i = 0; i < kMaxSteps; ++i)
            {
                const char ch = i < (int)s.size() ? s[(size_t)i] : '-';
                // a block start right after another block needs an explicit retrigger (1); otherwise "on" (2)
                pv[stepParam(l, i)] = ch == '*' ? (prev == '-' ? 2.0f : 1.0f) : (ch == '+' ? 2.0f : 0.0f);
                prev = ch;
            }
        }
    }
    pv[kSeed] = (float)(std::strtoul(text(x, "Seed", sb, se, "1234").c_str(), nullptr, 10) % 1000000ul);
    const std::vector<float> gs = floats(text(x, "GaterVolumeSteps", sb, se, ""));
    for (int i = 0; i < kGaterSteps && i < (int)gs.size(); ++i) pv[kGaterBase + i] = std::max(0.0f, std::min(1.0f, gs[(size_t)i]));
    return true;
}

// ------------------------------------------------------------------ library
struct BankFile { std::string name, path; std::vector<std::string> programNames; };

class Library
{
public:
    std::string root;
    std::vector<BankFile> banks;
    int programCount = 0;

    void build()
    {
        banks.clear(); programCount = 0;
        root = findRoot();
        if (root.empty()) return;
        walk(root, "", 0);
        std::sort(banks.begin(), banks.end(), [](const BankFile& a, const BankFile& b) { return lower(a.name) < lower(b.name); });
    }
    const BankFile* bank(float norm) const
    {
        if (banks.empty()) return nullptr;
        const int k = std::max(0, std::min((int)banks.size() - 1, (int)std::lround(norm * (float)(banks.size() - 1))));
        return &banks[(size_t)k];
    }
    static bool readText(const std::string& path, std::string& out)
    {
        std::vector<uint8_t> b; if (!mpc::readFile(path, b)) return false;
        out.assign(b.begin(), b.end()); return true;
    }

private:
    static bool isDir(const std::string& p)
    {
#if defined(_WIN32)
        (void)p; return false;
#else
        struct stat st; return stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
#endif
    }
    void walk(const std::string& dir, const std::string& prefix, int depth)
    {
#if !defined(_WIN32)
        DIR* d = opendir(dir.c_str()); if (!d) return;
        std::vector<std::string> sub, files;
        while (dirent* e = readdir(d))
        {
            const std::string n = e->d_name;
            if (n.empty() || n[0] == '.') continue;
            const std::string full = dir + "/" + n;
            if (isDir(full)) sub.push_back(n);
            else { const std::string l = lower(n); if (l.size() > 6 && (l.substr(l.size() - 6) == ".g2bnk" || l.substr(l.size() - 6) == ".g2prg")) files.push_back(n); }
        }
        closedir(d);
        for (const std::string& f : files)
        {
            std::string txt;
            if (!readText(dir + "/" + f, txt)) continue;
            BankFile bf; bf.path = dir + "/" + f;
            bf.name = prefix + f.substr(0, f.size() - 6);
            for (const ProgramSpan& ps : programs(txt)) bf.programNames.push_back(ps.name);
            if (bf.programNames.empty()) continue;
            programCount += (int)bf.programNames.size();
            banks.push_back(std::move(bf));
        }
        if (depth < 3) for (const std::string& s : sub) walk(dir + "/" + s, depth == 0 ? s + " / " : prefix, depth + 1);
#else
        (void)dir; (void)prefix; (void)depth;
#endif
    }
    static std::string findRoot()
    {
        std::vector<std::string> c;
        if (const char* env = std::getenv("PP_G2_PATH")) c.push_back(env);
        c.push_back(mpc::contentPath("Glitch2_Presets"));
        auto addDrive = [&](const std::string& d) {
            c.push_back(d + "/Glitch2_Presets"); c.push_back(d + "/Glitch2/Glitch2_Presets");
            c.push_back(d + "/VST Sound Banks/Glitch2_Presets"); c.push_back(d + "/VST Sound Banks/Glitch2"); c.push_back(d + "/Expansions/Glitch2_Presets"); };
        const std::string pf = mpc::pluginFolder();
        if (!pf.empty())
        {
            std::string drive = pf;
            for (int i = 0; i < 2; ++i) { const size_t k = drive.find_last_of('/'); if (k == std::string::npos || k == 0) break; drive = drive.substr(0, k); }
            addDrive(drive);
#if !defined(_WIN32)
            const size_t k = drive.find_last_of('/');
            if (k != std::string::npos && k > 0)
            {
                const std::string parent = drive.substr(0, k);
                if (DIR* d = opendir(parent.c_str()))
                {
                    while (dirent* e = readdir(d)) { const std::string n = e->d_name; if (!n.empty() && n[0] != '.' && parent + "/" + n != drive) addDrive(parent + "/" + n); }
                    closedir(d);
                }
            }
#endif
        }
        for (const std::string& x : c) if (!x.empty() && isDir(x)) return x;
        return std::string();
    }
};

} // namespace g2
} // namespace pp

#endif
