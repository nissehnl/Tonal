// Offline test harness for the Tonal correction engine.
//
//   TonalOfflineTest                 -> runs the synthetic test-suite, writes WAVs to ./test-out
//   TonalOfflineTest in.wav out.wav [key] [scale] [retuneMs] [transpose]
//                                    -> processes a file (latency compensated)

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>
#define TONAL_DEBUG_GRAINS 1
#include "dsp/CorrectionEngine.h"

#include <iostream>
#include <random>

using namespace juce;
using namespace tonal;

//==============================================================================
// Synthetic "voice": additive harmonics under a vowel-like formant envelope,
// with breath noise, jitter, vibrato and a deliberately off-key melody.
struct NoteSeg { float midi; float seconds; float detuneCents; };

static std::vector<float> synthVoice (double sr, const std::vector<NoteSeg>& notes, std::vector<float>& truePitch,
                                      float vibratoCents = 25.0f, float glideSec = 0.06f)
{
    std::mt19937 rng (1234);
    std::normal_distribution<float> noise (0.0f, 1.0f);

    std::vector<float> contour;
    for (size_t i = 0; i < notes.size(); ++i)
    {
        const int len = (int) (notes[i].seconds * sr);
        const float from = i > 0 ? notes[i - 1].midi + notes[i - 1].detuneCents * 0.01f : notes[i].midi + notes[i].detuneCents * 0.01f;
        const float to = notes[i].midi + notes[i].detuneCents * 0.01f;
        for (int n = 0; n < len; ++n)
        {
            const float t = (float) n / (float) sr;
            const float g = glideSec > 0 ? std::min (1.0f, t / glideSec) : 1.0f;
            const float gs = g * g * (3 - 2 * g);
            float m = from + (to - from) * gs;
            const float vibFade = std::clamp ((t - 0.2f) / 0.3f, 0.0f, 1.0f);
            m += vibratoCents * 0.01f * vibFade * std::sin (2.0f * MathConstants<float>::pi * 5.2f * t);
            contour.push_back (m);
        }
    }

    // formant envelope ("ah")
    auto env = [] (float hz)
    {
        const float F[] = { 730, 1090, 2440, 3400 }, B[] = { 90, 110, 170, 250 }, A[] = { 1.0f, 0.5f, 0.25f, 0.1f };
        float e = 0.02f;
        for (int k = 0; k < 4; ++k)
            e += A[k] / (1.0f + std::pow ((hz - F[k]) / B[k], 2.0f));
        return e;
    };

    std::vector<float> out (contour.size(), 0.0f);
    truePitch = contour;
    double phase = 0.0;
    for (size_t n = 0; n < contour.size(); ++n)
    {
        const float f0 = midiToHz (contour[n]) * (1.0f + 0.002f * noise (rng) * 0.3f);
        phase += f0 / sr;
        phase -= std::floor (phase);
        float s = 0.0f;
        for (int h = 1; h * f0 < sr * 0.45 && h < 60; ++h)
            s += env (h * f0) / std::pow ((float) h, 0.6f) * (float) std::sin (2.0 * MathConstants<double>::pi * phase * h);
        out[n] = 0.25f * s + 0.003f * noise (rng);
    }

    // note-level amplitude envelope
    size_t pos = 0;
    for (auto& nseg : notes)
    {
        const size_t len = (size_t) (nseg.seconds * sr);
        for (size_t i = 0; i < len && pos + i < out.size(); ++i)
        {
            const float a = std::min ({ 1.0f, (float) i / (0.02f * (float) sr), (float) (len - i) / (0.02f * (float) sr) });
            out[pos + i] *= 0.3f + 0.7f * a;
        }
        pos += len;
    }
    return out;
}

static void writeWav (const File& f, const std::vector<float>& x, double sr)
{
    f.deleteFile();
    WavAudioFormat wav;
    std::unique_ptr<OutputStream> os (f.createOutputStream());
    auto writer = std::unique_ptr<AudioFormatWriter> (wav.createWriterFor (os.get(), sr, 1, 24, {}, 0));
    if (writer == nullptr) return;
    os.release();
    const float* ch[] = { x.data() };
    writer->writeFromFloatArrays (ch, 1, (int) x.size());
}

static std::vector<float> runEngine (const std::vector<float>& in, double sr, const EngineSettings& s, VoiceType v, int& latency, int block = 256)
{
    CorrectionEngine e;
    e.setVoiceType (v);
    e.prepare (sr, 1);
    latency = e.getLatencySamples();
    std::vector<float> buf (in);
    buf.resize (in.size() + (size_t) latency, 0.0f);
    for (size_t pos = 0; pos < buf.size(); pos += (size_t) block)
    {
        const int n = (int) std::min ((size_t) block, buf.size() - pos);
        float* ch[] = { buf.data() + pos };
        e.process (ch, 1, n, s);
    }
    return std::vector<float> (buf.begin() + latency, buf.end());
}

// Measure pitch with a separate (high resolution) YIN pass
static std::vector<float> measurePitch (const std::vector<float>& xIn, double sr, int hop, float minHz, float maxHz)
{
    // low-pass first (3 kHz, 8th order) so the parabolic lag interpolation is unbiased
    std::vector<float> x (xIn);
    for (int st = 0; st < 4; ++st)
    {
        dsp::IIR::Filter<float> f (dsp::IIR::Coefficients<float>::makeLowPass (sr, 3000.0f));
        for (auto& v : x) v = f.processSample (v);
    }
    for (auto& v : x) v *= 2.0f;

    YinDetector y;
    const int maxP = (int) std::ceil (sr / minHz);
    y.prepare (maxP);
    std::vector<float> res;
    for (size_t pos = (size_t) 2 * maxP; pos < x.size(); pos += (size_t) hop)
    {
        auto r = y.analyse (x.data() + pos - 2 * maxP, maxP, (int) (sr / maxHz), maxP, 0.1f);
        res.push_back (r.periodSamples > 0 && r.aperiodicity < 0.2f && r.rms > 0.01f ? hzToMidi ((float) sr / r.periodSamples) : -1.0f);
    }
    return res;
}

struct Stats { float medianCents, p95Cents, voicedPct; };

static Stats errorToScale (const std::vector<float>& pitch, NoteMask mask, float offsetSemis = 0.0f)
{
    std::vector<float> errs;
    int voiced = 0;
    for (float m : pitch)
    {
        if (m < 0) continue;
        ++voiced;
        float best = 1e9f;
        for (int n = (int) m - 12; n <= (int) m + 12; ++n)
            if (maskHas (mask, n))
                best = std::min (best, std::abs (m - offsetSemis - (float) n));
        errs.push_back (best * 100.0f);
    }
    if (errs.empty()) return { -1, -1, 0 };
    std::sort (errs.begin(), errs.end());
    return { errs[errs.size() / 2], errs[(size_t) (errs.size() * 0.95)], 100.0f * voiced / (float) pitch.size() };
}

static double rms (const std::vector<float>& x, size_t from = 0)
{
    double s = 0; size_t n = 0;
    for (size_t i = from; i < x.size(); ++i) { s += (double) x[i] * x[i]; ++n; }
    return std::sqrt (s / std::max<size_t> (1, n));
}

static bool check (bool cond, const String& what)
{
    std::cout << (cond ? "  [PASS] " : "  [FAIL] ") << what << "\n";
    return cond;
}

int runSuite()
{
    const File outDir = File::getCurrentWorkingDirectory().getChildFile ("test-out");
    outDir.createDirectory();
    bool ok = true;

    for (double sr : { 44100.0, 48000.0, 96000.0 })
    {
        std::cout << "\n=== Sample rate " << sr << " Hz ===\n";

        // C minor melody, sung off-key (+-20..45 cents) with glides and vibrato
        std::vector<NoteSeg> melody = {
            { 60, 0.5f, 35 }, { 63, 0.4f, -30 }, { 67, 0.6f, 42 }, { 65, 0.35f, -45 },
            { 63, 0.5f, 25 }, { 62, 0.4f, -38 }, { 60, 0.8f, 20 }, { 55, 0.6f, -25 },
        };
        std::vector<float> truth;
        auto voice = synthVoice (sr, melody, truth);
        const NoteMask cMinor = scaleMask (0, 2);
        const int hop = (int) (sr * 0.005);

        auto inPitch = measurePitch (voice, sr, hop, 80, 1000);
        auto inStats = errorToScale (inPitch, cMinor);
        std::cout << "  input   : median " << inStats.medianCents << " ct, p95 " << inStats.p95Cents << " ct off-scale\n";

        // ---- hard tune --------------------------------------------------------
        EngineSettings hard; hard.key = 0; hard.scale = 2; hard.retuneMs = 0.0f;
        int lat = 0;
        auto hardOut = runEngine (voice, sr, hard, VoiceType::AltoTenor, lat);
        auto hs = errorToScale (measurePitch (hardOut, sr, hop, 80, 1000), cMinor);
        std::cout << "  hard    : median " << hs.medianCents << " ct, p95 " << hs.p95Cents << " ct, voiced " << hs.voicedPct
                  << " %, latency " << lat << " smp (" << 1000.0 * lat / sr << " ms)\n";
        ok &= check (hs.medianCents < 3.0f, "hard tune median error < 3 cents");
        ok &= check (hs.p95Cents < 15.0f, "hard tune p95 error < 15 cents (includes note transitions)");
        const double gainRatio = rms (hardOut, (size_t) sr / 4) / rms (voice, (size_t) sr / 4);
        ok &= check (gainRatio > 0.85 && gainRatio < 1.15, "level preserved (ratio " + String (gainRatio, 3) + ")");

        // ---- natural (retune 60 ms, vibrato should survive) --------------------
        EngineSettings nat = hard; nat.retuneMs = 60.0f; nat.humanize = 0.5f;
        auto natOut = runEngine (voice, sr, nat, VoiceType::AltoTenor, lat);
        auto ns = errorToScale (measurePitch (natOut, sr, hop, 80, 1000), cMinor);
        std::cout << "  natural : median " << ns.medianCents << " ct, p95 " << ns.p95Cents << " ct\n";
        ok &= check (ns.medianCents < inStats.medianCents * 0.6f, "natural mode reduces pitch error");

        // ---- transpose ---------------------------------------------------------
        for (int tr : { -12, -5, 7, 12 })
        {
            EngineSettings tp = hard; tp.transposeSemis = (float) tr;
            auto tOut = runEngine (voice, sr, tp, VoiceType::AltoTenor, lat);
            auto ts = errorToScale (measurePitch (tOut, sr, hop, 60, 1400), scaleMask ((0 + tr + 120) % 12, 2));
            std::cout << "  trans " << (tr > 0 ? "+" : "") << tr << " : median " << ts.medianCents << " ct, p95 " << ts.p95Cents << " ct\n";
            ok &= check (ts.medianCents < 5.0f, "transpose " + String (tr) + " median error < 5 cents");
            if (sr == 48000.0) writeWav (outDir.getChildFile ("transpose_" + String (tr) + ".wav"), tOut, sr);
        }

        // ---- dry (mix 0) must be a pure delay ----------------------------------
        EngineSettings dry = hard; dry.mix = 0.0f;
        auto dryOut = runEngine (voice, sr, dry, VoiceType::AltoTenor, lat);
        double maxDiff = 0;
        for (size_t i = 0; i < voice.size(); ++i) maxDiff = std::max (maxDiff, (double) std::abs (dryOut[i] - voice[i]));
        ok &= check (maxDiff < 1e-5, "mix 0 == latency-aligned dry signal (max diff " + String (maxDiff, 8) + ")");

        // ---- wet path without correction: keeps pitch and level ----------------
        EngineSettings ident = hard; ident.scale = 0; ident.removed = 0x0fff; // no targets
        auto idOut = runEngine (voice, sr, ident, VoiceType::AltoTenor, lat);
        {
            auto pi = measurePitch (voice, sr, hop, 80, 1000), po = measurePitch (idOut, sr, hop, 80, 1000);
            std::vector<float> d;
            for (size_t i = 0; i < std::min (pi.size(), po.size()); ++i)
                if (pi[i] > 0 && po[i] > 0) d.push_back (std::abs (pi[i] - po[i]) * 100.0f);
            std::sort (d.begin(), d.end());
            const float med = d.empty() ? 99.0f : d[d.size() / 2];
            ok &= check (med < 1.5f, "unity path keeps pitch (median deviation " + String (med, 2) + " ct)");
            const double lr = rms (idOut, (size_t) sr / 4) / rms (voice, (size_t) sr / 4);
            ok &= check (lr > 0.9 && lr < 1.1, "unity path keeps level (ratio " + String (lr, 3) + ")");
        }

        // ---- steady tone through unity path is waveform-identical ---------------
        {
            std::vector<float> tr;
            auto tone = synthVoice (sr, { { 57, 1.0f, 0 } }, tr, 0.0f);
            auto to = runEngine (tone, sr, ident, VoiceType::AltoTenor, lat);
            double e = 0, r = 0;
            for (size_t i = (size_t) (sr * 0.25); i < (size_t) (sr * 0.85); ++i) { const double d = to[i] - tone[i]; e += d * d; r += (double) tone[i] * tone[i]; }
            const double snr = 10 * std::log10 (r / std::max (e, 1e-20));
            ok &= check (snr > 35.0, "steady tone unity SNR " + String (snr, 1) + " dB > 35 dB");
        }

        if (sr == 48000.0)
        {
            writeWav (outDir.getChildFile ("input.wav"), voice, sr);
            writeWav (outDir.getChildFile ("hardtune.wav"), hardOut, sr);
            writeWav (outDir.getChildFile ("natural.wav"), natOut, sr);
        }

        // ---- every voice type works ---------------------------------------------
        for (auto [vt, name, base] : { std::tuple { VoiceType::Soprano, "soprano", 72 }, std::tuple { VoiceType::LowMale, "lowmale", 43 },
                                       std::tuple { VoiceType::Instrument, "instrument", 48 } })
        {
            std::vector<NoteSeg> mel;
            for (auto& m : melody) mel.push_back ({ m.midi - 60 + (float) base, m.seconds, m.detuneCents });
            std::vector<float> tr2;
            auto v2 = synthVoice (sr, mel, tr2);
            EngineSettings hv = hard; hv.key = base % 12;
            auto o2 = runEngine (v2, sr, hv, vt, lat);
            const auto rg = rangeFor (vt);
            auto s2 = errorToScale (measurePitch (o2, sr, hop, rg.minHz, rg.maxHz), scaleMask (base % 12, 2));
            std::cout << "  " << name << " : median " << s2.medianCents << " ct, p95 " << s2.p95Cents << " ct, latency "
                      << 1000.0 * lat / sr << " ms\n";
            ok &= check (s2.medianCents < 4.0f, String (name) + " hard tune median error < 4 cents");
        }
    }

    // ---- performance --------------------------------------------------------
    {
        const double sr = 48000.0;
        std::vector<float> truth;
        auto v = synthVoice (sr, { { 60, 5.0f, 30 } }, truth);
        std::vector<float> st (v);
        CorrectionEngine e; e.prepare (sr, 2);
        EngineSettings s; s.scale = 2; s.retuneMs = 0; s.formantSemis = 2.0f;
        std::vector<float> l (v), r (v);
        const auto t0 = Time::getHighResolutionTicks();
        for (size_t pos = 0; pos + 256 <= l.size(); pos += 256)
        {
            float* ch[] = { l.data() + pos, r.data() + pos };
            e.process (ch, 2, 256, s);
        }
        const double secs = Time::highResolutionTicksToSeconds (Time::getHighResolutionTicks() - t0);
        const double rt = 5.0 / secs;
        std::cout << "\n  stereo 48 kHz throughput: " << rt << "x realtime\n";
        ok &= check (rt > 40.0, "CPU: > 40x realtime");
    }

    std::cout << "\n" << (ok ? "ALL TESTS PASSED" : "SOME TESTS FAILED") << "\n";
    return ok ? 0 : 1;
}

int processFile (const StringArray& args)
{
    AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<AudioFormatReader> reader (fm.createReaderFor (File (args[1])));
    if (! reader) { std::cerr << "cannot read input\n"; return 1; }
    const int nch = (int) std::min (2u, reader->numChannels);
    const int len = (int) reader->lengthInSamples;

    EngineSettings s;
    s.key = args.size() > 3 ? args[3].getIntValue() : 0;
    s.scale = args.size() > 4 ? args[4].getIntValue() : 0;
    s.retuneMs = args.size() > 5 ? args[5].getFloatValue() : 0.0f;
    s.transposeSemis = args.size() > 6 ? args[6].getFloatValue() : 0.0f;

    CorrectionEngine e; e.prepare (reader->sampleRate, nch);
    const int lat = e.getLatencySamples();
    AudioBuffer<float> buf (nch, len + lat);
    buf.clear();
    reader->read (&buf, 0, len, 0, true, true);
    for (int pos = 0; pos < buf.getNumSamples(); pos += 512)
    {
        const int n = std::min (512, buf.getNumSamples() - pos);
        float* ch[2] = { buf.getWritePointer (0, pos), buf.getWritePointer (nch - 1, pos) };
        e.process (ch, nch, n, s);
    }

    File outF (args[2]); outF.deleteFile();
    WavAudioFormat wav;
    std::unique_ptr<OutputStream> os (outF.createOutputStream());
    std::unique_ptr<AudioFormatWriter> w (wav.createWriterFor (os.get(), reader->sampleRate, (unsigned) nch, 24, {}, 0));
    os.release();
    w->writeFromAudioSampleBuffer (buf, lat, len);
    std::cout << "written " << outF.getFullPathName() << "\n";
    return 0;
}

int debugIdentity (const String& args1)
{
    const double sr = 48000.0;
    std::vector<float> truth;
    auto v = synthVoice (sr, { { 57, 1.0f, 0 } }, truth, args1 == "vib" ? 25.0f : 0.0f);
    EngineSettings id; id.scale = 0; id.removed = 0x0fff;
    int lat = 0;
    auto o = runEngine (v, sr, id, VoiceType::AltoTenor, lat);
    {
        CorrectionEngine e; e.prepare (sr, 1);
        std::vector<std::array<double, 5>> g; e.debugGrains = &g;
        std::vector<float> b (v);
        for (size_t pos = 0; pos + 256 <= b.size(); pos += 256) { float* ch[] = { b.data() + pos }; e.process (ch, 1, 256, id); }
        for (size_t i = 0; i < g.size(); i += 8)
        {
            const double sp = g[i][0];
            const float tp = sp >= 0 && sp < truth.size() ? (float) (sr / midiToHz (truth[(size_t) sp])) : 0.0f;
            std::cout << "sp " << (int) sp << " a-sp " << g[i][1] - sp << " tin " << g[i][2] << " true " << tp << " v " << g[i][4] << "\n";
        }
    }
    for (int lag = -12; lag <= 12; ++lag)
    {
        double e = 0, r = 0;
        for (size_t i = 12000; i < 40000; ++i) { double d = o[i] - v[i + lag]; e += d * d; r += v[i] * v[i]; }
        std::cout << "lag " << lag << " snr " << 10 * std::log10 (r / e) << "\n";
    }
    auto base = measurePitch (v, sr, 480, 80, 1000);
    auto po = measurePitch (o, sr, 480, 80, 1000);
    for (size_t i = 0; i < base.size(); i += 10) std::cout << base[i] << " -> " << po[i] << "\n";
    return 0;
}

int debugLow()
{
    const double sr = 48000.0;
    std::vector<NoteSeg> mel = { { 43, 0.5f, 35 }, { 46, 0.4f, -30 }, { 50, 0.6f, 42 }, { 48, 0.35f, -45 },
                                 { 46, 0.5f, 25 }, { 45, 0.4f, -38 }, { 43, 0.8f, 20 }, { 38, 0.6f, -25 } };
    std::vector<float> truth;
    auto v = synthVoice (sr, mel, truth);
    EngineSettings s; s.key = 7; s.scale = 2; s.retuneMs = 0;
    CorrectionEngine e; e.setVoiceType (VoiceType::LowMale); e.prepare (sr, 1);
    const int lat = e.getLatencySamples();
    std::vector<float> buf (v); buf.resize (v.size() + (size_t) lat);
    std::vector<PitchFrame> fr;
    for (size_t pos = 0; pos < buf.size(); pos += 256)
    {
        float* ch[] = { buf.data() + pos };
        e.process (ch, 1, (int) std::min<size_t> (256, buf.size() - pos), s);
        e.getFrameQueue().drain ([&] (const PitchFrame& f) { fr.push_back (f); });
    }
    std::vector<float> o (buf.begin() + lat, buf.end());
    auto po = measurePitch (o, sr, 480, 55, 600);
    const int hopE = std::max (32, (int) std::lround (sr * 0.0027));
    for (size_t i = 0; i < po.size(); ++i)
    {
        const size_t sample = i * 480 + 2 * (size_t) std::ceil (sr / 55);
        if (sample >= truth.size()) break;
        float best = 1e9f; for (int n = (int) po[i] - 2; n <= (int) po[i] + 2; ++n) if (maskHas (scaleMask (7, 2), n)) best = std::min (best, std::abs (po[i] - n));
        if (po[i] > 0 && best > 0.3f)
        {
            const size_t fi = std::min (fr.size() - 1, sample / (size_t) hopE);
            std::cout << "t=" << sample / sr << " true=" << truth[sample] << " out=" << po[i]
                      << " engine in=" << fr[fi].inputMidi << " tgt=" << fr[fi].targetMidi << " v=" << fr[fi].voiced << "\n";
        }
    }
    return 0;
}

int main (int argc, char* argv[])
{
    StringArray args;
    for (int i = 0; i < argc; ++i) args.add (argv[i]);
    if (args.size() == 2 && args[1] == "debug") return debugIdentity ("");
    if (args.size() == 2 && args[1] == "debugvib") return debugIdentity ("vib");
    if (args.size() == 2 && args[1] == "debuglow") return debugLow();
    return args.size() >= 3 ? processFile (args) : runSuite();
}
