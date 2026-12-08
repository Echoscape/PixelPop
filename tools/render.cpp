// render.cpp - desktop harness: runs a synthetic drum loop through a factory program or a Glitch 2
// bank program and writes dry/wet WAVs plus a per-step activity report.
//   render prog <index> out.wav [seconds]
//   render bank <file.g2bnk> <program 1..16> out.wav [seconds]
#include "../src/PixelPop.cpp"
#include <cstdio>
static void wav(const char* path, const std::vector<float>& L, const std::vector<float>& R, int sr)
{
    FILE* f = std::fopen(path, "wb"); if (!f) return; const uint32_t n = (uint32_t)L.size();
    auto w32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); }; auto w16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, f); };
    std::fwrite("RIFF", 1, 4, f); w32(36 + n * 4); std::fwrite("WAVEfmt ", 1, 8, f); w32(16); w16(1); w16(2); w32((uint32_t)sr); w32((uint32_t)sr * 4); w16(4); w16(16); std::fwrite("data", 1, 4, f); w32(n * 4);
    for (uint32_t i = 0; i < n; ++i) { int16_t a = (int16_t)std::max(-32767.f, std::min(32767.f, L[i] * 32767.f)), b = (int16_t)std::max(-32767.f, std::min(32767.f, R[i] * 32767.f)); std::fwrite(&a, 2, 1, f); std::fwrite(&b, 2, 1, f); }
    std::fclose(f);
}
int main(int argc, char** argv)
{
    const int sr = 44100, B = 256; const double bpm = 120;
    PixelPop* pl = new PixelPop();
    std::string mode = argv[1], out; double secs = 8;
    if (mode == "prog") { pl->setProgram(std::atoi(argv[2])); out = argv[3]; if (argc > 4) secs = std::atof(argv[4]); }
    else
    {
        std::string txt;
        pp::g2::Library::readText(argv[2], txt);
        auto progs = pp::g2::programs(txt); int k = std::atoi(argv[3]) - 1;
        std::vector<float> v(kNumParams); for (int i = 0; i < kNumParams; ++i) v[i] = pl->param(i).def;
        if (!pp::g2::importProgram(txt, progs[k], v.data())) { std::printf("import failed\n"); return 2; }
        for (int i = 0; i < kNumParams; ++i) if (i != kBank && i != kProgram) pl->set(i, v[i]);
        std::printf("program: %s  trig=%d beats=%d divs=%d\n", progs[k].name.c_str(), pl->getInt(kTrigger), pl->getInt(kBeats), pl->getInt(kDivs));
        out = argv[4]; if (argc > 5) secs = std::atof(argv[5]);
    }
    pl->set(kTrigger, 0);  // host
    pl->prepare(sr, B); pl->reset();
    const int total = (int)(secs * sr);
    // synthetic drum loop: kick on 1,3; snare 2,4; hats 8ths; plus a saw chord
    std::vector<float> dl(total), dr(total), ol(total), orr(total);
    uint32_t rs = 1; auto rnd = [&]() { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return (float)(int32_t)rs / 2147483648.f; };
    const double spb = 60.0 / bpm * sr;
    for (int i = 0; i < total; ++i)
    {
        const double beat = i / spb; const double fb = beat - std::floor(beat); const int bi = (int)beat % 4;
        const double t = fb * spb / sr; float x = 0;
        if (bi == 0 || bi == 2) x += std::sin(2 * M_PI * (50 + 120 * std::exp(-t * 30)) * t) * std::exp(-t * 6) * 0.8f;
        if (bi == 1 || bi == 3) x += rnd() * std::exp(-t * 18) * 0.5f;
        const double fe = std::fmod(beat * 2, 1.0) * spb / 2 / sr; x += rnd() * std::exp(-fe * 60) * 0.15f;
        const double ph = std::fmod(i * 220.0 / sr, 1.0); x += (float)(ph * 2 - 1) * 0.08f;
        dl[i] = x; dr[i] = x;
    }
    float il[B], ir[B], a[B], b[B]; float* ins[2] = { il, ir }; float* outs[2] = { a, b };
    double ppq = 0, diff = 0, peak = 0;
    for (int pos = 0; pos < total; pos += B)
    {
        const int n = std::min(B, total - pos);
        for (int i = 0; i < n; ++i) { il[i] = dl[pos + i]; ir[i] = dr[pos + i]; }
        mpc::ProcessContext ctx; ctx.inputs = ins; ctx.numInputs = 2; ctx.outputs = outs; ctx.numOutputs = 2; ctx.numFrames = n; ctx.sampleRate = sr;
        ctx.transport.valid = true; ctx.transport.tempoValid = true; ctx.transport.bpm = bpm; ctx.transport.playing = true; ctx.transport.ppqValid = true; ctx.transport.ppqPos = ppq;
        pl->process(ctx); ppq += n * bpm / 60.0 / sr;
        for (int i = 0; i < n; ++i) { ol[pos + i] = a[i]; orr[pos + i] = b[i]; diff += std::fabs(a[i] - dl[pos + i]); peak = std::max(peak, (double)std::fabs(a[i])); }
    }
    wav(out.c_str(), ol, orr, sr);
    wav("/tmp/pp_dry.wav", dl, dr, sr);
    std::printf("%-28s wet-dry mean diff %.4f  peak %.1f dBFS\n", mode == "prog" ? pl->programName(std::atoi(argv[2])) : "bank", diff / total, 20 * std::log10(peak + 1e-9));
    delete pl; return 0;
}
