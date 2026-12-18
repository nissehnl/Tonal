#pragma once

#include <juce_core/juce_core.h>
#include "YinDetector.h"
#include "Scales.h"

#include <array>
#include <atomic>
#include <vector>
#include <cmath>
#include <algorithm>

namespace tonal
{
    //==========================================================================
    struct EngineSettings
    {
        int   key            = 0;
        int   scale          = 0;
        NoteMask removed     = 0;      // pitch classes excluded from targets
        bool  midiTarget     = false;  // target held MIDI notes instead of the scale
        NoteMask midiHeld    = 0;      // pitch classes currently held on MIDI input
        float retuneMs       = 20.0f;  // 0 = instant ("hard tune")
        float humanize       = 0.0f;   // 0..1
        float flex           = 0.0f;   // 0..1
        float formantSemis   = 0.0f;   // -6..+6
        float transposeSemis = 0.0f;
        float detuneCents    = 0.0f;
        float vibratoCents   = 0.0f;   // depth of synthetic vibrato
        float vibratoRateHz  = 5.5f;
        float mix            = 1.0f;   // 0..1
        float outputGain     = 1.0f;   // linear
    };

    /** One analysis frame, sent from the audio thread to the GUI. */
    struct PitchFrame
    {
        float inputMidi   = 0.0f;   // detected pitch (valid if voiced)
        float outputMidi  = 0.0f;   // pitch after correction
        float targetMidi  = -1.0f;  // target note, -1 = none
        float correction  = 0.0f;   // applied correction in semitones (scale correction only)
        float confidence  = 0.0f;
        bool  voiced      = false;
    };

    /** Lock-free single-producer / single-consumer queue of pitch frames. */
    class PitchFrameQueue
    {
    public:
        static constexpr int capacity = 4096;

        void push (const PitchFrame& f) noexcept
        {
            const auto w = writeIndex.load (std::memory_order_relaxed);
            frames[(size_t) (w & (capacity - 1))] = f;
            writeIndex.store (w + 1, std::memory_order_release);
        }

        template <typename Fn>
        void drain (Fn&& fn) noexcept
        {
            const auto w = writeIndex.load (std::memory_order_acquire);
            if (w - readIndex > capacity) readIndex = w - capacity;
            while (readIndex < w)
                fn (frames[(size_t) (readIndex++ & (capacity - 1))]);
        }

    private:
        std::array<PitchFrame, capacity> frames {};
        std::atomic<uint64_t> writeIndex { 0 };
        uint64_t readIndex = 0;
    };

    //==========================================================================
    enum class VoiceType { Soprano = 0, AltoTenor, LowMale, Instrument };

    struct VoiceRange { float minHz, maxHz; };

    inline VoiceRange rangeFor (VoiceType v) noexcept
    {
        switch (v)
        {
            case VoiceType::Soprano:    return { 150.0f, 1400.0f };
            case VoiceType::AltoTenor:  return {  80.0f, 1000.0f };
            case VoiceType::LowMale:    return {  55.0f,  600.0f };
            case VoiceType::Instrument: return {  45.0f, 1800.0f };
        }
        return { 80.0f, 1000.0f };
    }

    //==========================================================================
    /**
        Real-time pitch correction engine.

        Pipeline (per sample):
          1. input is written to per-channel ring buffers and a filtered mono
             detection ring;
          2. every hop (~2.7 ms) a YIN analysis estimates the period, the
             nearest allowed note is chosen and the correction is smoothed
             according to Retune Speed / Humanize / Flex;
          3. pitch-synchronous grains (TD-PSOLA) are taken from the input at
             analysis marks spaced one input period apart and overlap-added
             at synthesis marks spaced one *target* period apart. Formants
             therefore stay in place; an optional resampling of each grain
             shifts formants independently;
          4. output is read a fixed latency behind the input.

        Stereo input uses a shared set of pitch marks so the image is kept.
    */
    class CorrectionEngine
    {
    public:
        static constexpr float kMaxFormantSemis = 6.0f;

        void prepare (double sampleRate, int numChannels)
        {
            sr = sampleRate;
            channels = std::max (1, numChannels);

            const int absMaxPeriod = (int) std::ceil (sr / 40.0);
            int size = 1;
            while (size < absMaxPeriod * 10 + 8192) size <<= 1;
            ringSize = size;
            mask = size - 1;

            inRing.assign ((size_t) channels, std::vector<float> ((size_t) ringSize, 0.0f));
            acc.assign ((size_t) channels, std::vector<float> ((size_t) ringSize, 0.0f));
            wacc.assign ((size_t) ringSize, 0.0f);
            monoRing.assign ((size_t) ringSize, 0.0f);
            decimRing.assign ((size_t) ringSize, 0.0f);

            // coarse analysis runs on a ~8 kHz decimated signal, refined at full rate
            decim = std::max (1, (int) (sr / 8000.0));
            const int maxDecimPeriod = absMaxPeriod / decim + 8;
            yin.prepare (maxDecimPeriod);
            analysisBuf.assign ((size_t) maxDecimPeriod * 2 + 16, 0.0f);

            hop = std::max (32, (int) std::lround (sr * 0.0027));

            // detection filters: DC blocker + 2nd-order low-pass at 1.6 kHz
            hpCoeff = (float) std::exp (-2.0 * juce::MathConstants<double>::pi * 40.0 / sr);
            designLowpass (1800.0);

            configureVoice (voice);
            reset();
        }

        void setVoiceType (VoiceType v)
        {
            if (v == voice) return;
            voice = v;
            configureVoice (v);
            reset();
        }

        VoiceType getVoiceType() const noexcept { return voice; }
        int getLatencySamples() const noexcept  { return latency; }

        void reset()
        {
            for (auto& c : inRing) std::fill (c.begin(), c.end(), 0.0f);
            for (auto& c : acc)    std::fill (c.begin(), c.end(), 0.0f);
            std::fill (wacc.begin(), wacc.end(), 0.0f);
            std::fill (monoRing.begin(), monoRing.end(), 0.0f);
            std::fill (decimRing.begin(), decimRing.end(), 0.0f);

            inPos = 0;
            decimPos = 0;
            decimCounter = 0;
            hopCounter = 0;
            synthPos = 0.0;
            aLast = 0.0;
            contentDrift = 0.0;
            lastGrainVoiced = false;
            historyCount = 0;

            hpX = hpY = 0.0f;
            for (auto& z : lpZ) z = 0.0f;

            voiced = false;
            period = (float) unvoicedPeriod;
            ratio = 1.0f;
            corr = 0.0f;
            currentTarget = -1;
            holdTime = 0.0f;
            unvoicedTime = 1.0f;
            vibPhase = 0.0f;
            periodHist[0] = periodHist[1] = periodHist[2] = 0.0f;
            histCount = 0;
            gainSmoothed = -1.0f;
            mixSmoothed  = -1.0f;
        }

        /** In-place processing of numSamples samples on up to `channels` channels. */
        void process (float* const* io, int numChannels, int numSamples, const EngineSettings& s)
        {
            settings = s;
            const int nch = std::min (numChannels, channels);
            formantStep = std::exp2 (std::clamp (s.formantSemis, -kMaxFormantSemis, kMaxFormantSemis) / 12.0f);

            const float gainTarget = s.outputGain, mixTarget = std::clamp (s.mix, 0.0f, 1.0f);
            if (gainSmoothed < 0.0f) gainSmoothed = gainTarget;
            if (mixSmoothed  < 0.0f) mixSmoothed  = mixTarget;
            const float smoothK = 1.0f - std::exp (-1.0f / (0.02f * (float) sr));

            for (int i = 0; i < numSamples; ++i)
            {
                // ---- 1. write input --------------------------------------------------
                float mono = 0.0f;
                const auto wi = (size_t) (inPos & mask);
                for (int c = 0; c < nch; ++c)
                {
                    const float x = io[c][i];
                    inRing[(size_t) c][wi] = x;
                    mono += x;
                }
                for (int c = nch; c < channels; ++c)
                    inRing[(size_t) c][wi] = nch > 0 ? inRing[0][wi] : 0.0f;
                mono /= (float) std::max (1, nch);
                const float det = filterDetection (mono);
                monoRing[wi] = det;
                ++inPos;
                if (++decimCounter >= decim)
                {
                    decimCounter = 0;
                    decimRing[(size_t) (decimPos & mask)] = det;
                    ++decimPos;
                }

                // ---- 2. analysis -----------------------------------------------------
                if (++hopCounter >= hop)
                {
                    hopCounter = 0;
                    analyse();
                }

                // ---- 3. grain scheduling ---------------------------------------------
                while ((double) (inPos - 1) >= synthPos + (double) reach)
                    placeGrain();

                // ---- 4. output -------------------------------------------------------
                const int64_t t = inPos - 1 - latency;
                const auto ti = (size_t) (t & mask);
                const float w = wacc[ti];
                // normalise overlap build-up (shifting up) but never amplify the natural gaps between
                // pulses when shifting down: those gaps are real (a lower voice has longer periods)
                const float norm = 1.0f / std::max (w, 0.8f);
                wacc[ti] = 0.0f;

                gainSmoothed += (gainTarget - gainSmoothed) * smoothK;
                mixSmoothed  += (mixTarget - mixSmoothed) * smoothK;

                for (int c = 0; c < nch; ++c)
                {
                    float wet = acc[(size_t) c][ti] * norm;
                    acc[(size_t) c][ti] = 0.0f;
                    const float dry = t >= 0 ? inRing[(size_t) c][ti] : 0.0f;
                    if (t < 0) wet = 0.0f;
                    io[c][i] = (dry + mixSmoothed * (wet - dry)) * gainSmoothed;
                }
                for (int c = nch; c < channels; ++c)
                    acc[(size_t) c][ti] = 0.0f;
            }
        }

        PitchFrameQueue& getFrameQueue() noexcept { return frames; }
       #ifdef TONAL_DEBUG_GRAINS
        std::vector<std::array<double, 5>>* debugGrains = nullptr;
       #endif

        // Latest values, readable from any thread (for meters)
        std::atomic<float> lastCorrectionCents { 0.0f };
        std::atomic<bool>  lastVoiced { false };

    private:
        //======================================================================
        void configureVoice (VoiceType v)
        {
            const auto r = rangeFor (v);
            maxPeriod = (int) std::ceil (sr / r.minHz);
            minPeriod = std::max (2, (int) std::floor (sr / r.maxHz));
            hMax = (float) maxPeriod;
            unvoicedPeriod = (float) std::max (64.0, sr * 0.006);

            // Grain reach: furthest input sample a grain may read past its synthesis mark
            // (grains are centred within half a period of their synthesis mark and the
            //  formant resampler never reads further than hMax from the grain centre)
            reach = (int) std::ceil (hMax + 0.62f * (float) maxPeriod + 8.0f);
            latency = reach + (int) std::ceil (hMax) + 4;
            gate = 0.0025f; // ~ -52 dBFS on the filtered detection signal
        }

        void designLowpass (double fc)
        {
            const double w0 = 2.0 * juce::MathConstants<double>::pi * fc / sr;
            const double q = 0.7071;
            const double alpha = std::sin (w0) / (2.0 * q);
            const double cw = std::cos (w0);
            const double a0 = 1.0 + alpha;
            lpB0 = (float) (((1.0 - cw) * 0.5) / a0);
            lpB1 = (float) ((1.0 - cw) / a0);
            lpB2 = lpB0;
            lpA1 = (float) ((-2.0 * cw) / a0);
            lpA2 = (float) ((1.0 - alpha) / a0);
        }

        float filterDetection (float x) noexcept
        {
            // DC blocker
            float y = x - hpX + hpCoeff * hpY;
            hpX = x; hpY = y;
            // 4th-order low-pass (two cascaded biquads, transposed direct form II):
            // de-emphasises upper harmonics and acts as the anti-alias filter for decimation
            for (int st = 0; st < 2; ++st)
            {
                float& z1 = lpZ[st * 2];
                float& z2 = lpZ[st * 2 + 1];
                const float in = y;
                y = lpB0 * in + z1;
                z1 = lpB1 * in - lpA1 * y + z2;
                z2 = lpB2 * in - lpA2 * y;
            }
            return y;
        }

        /** Fine period estimate on the full-rate detection signal around a coarse lag. */
        bool refinePeriod (float coarse, float& periodOut, float& diffMinOut) const noexcept
        {
            const int W = std::max (16, ((maxPeriod + decim - 1) / decim + 2) * decim);
            int lo = std::max (2, (int) std::floor (coarse - (float) decim - 1.0f));
            int hi = (int) std::ceil (coarse + (float) decim + 1.0f);
            if (hi - lo + 1 > kMaxRefineLags) hi = lo + kMaxRefineLags - 1;
            const int64_t base = inPos - (int64_t) (W + hi + 1);
            if (base < 0) return false;

            std::array<float, kMaxRefineLags> d {};
            for (int tau = lo; tau <= hi; ++tau)
            {
                float sum = 0.0f;
                for (int j = 0; j < W; ++j)
                {
                    const float e = monoRing[(size_t) ((base + j) & mask)] - monoRing[(size_t) ((base + j + tau) & mask)];
                    sum += e * e;
                }
                d[(size_t) (tau - lo)] = sum;
            }

            int best = 0;
            for (int i = 1; i <= hi - lo; ++i)
                if (d[(size_t) i] < d[(size_t) best]) best = i;

            float p = (float) (lo + best);
            if (best > 0 && best < hi - lo)
            {
                const float s0 = d[(size_t) best - 1], s1 = d[(size_t) best], s2 = d[(size_t) best + 1];
                const float denom = s0 - 2.0f * s1 + s2;
                if (denom > 1.0e-12f)
                    p += std::clamp (0.5f * (s0 - s2) / denom, -0.5f, 0.5f);
            }
            periodOut = p;
            diffMinOut = d[(size_t) best];
            return true;
        }

        //======================================================================
        void analyse()
        {
            const float dt = (float) hop / (float) sr;
            const int window = (maxPeriod + decim - 1) / decim + 2;
            const int frameLen = window * 2;
            if (decimPos < frameLen) return;

            const int64_t start = decimPos - frameLen;
            for (int i = 0; i < frameLen; ++i)
                analysisBuf[(size_t) i] = decimRing[(size_t) ((start + i) & mask)];

            auto r = yin.analyse (analysisBuf.data(), window, std::max (2, minPeriod / decim - 1), window, 0.15f);

            // Energy balance of the frame: a strongly lopsided frame is an onset or an offset,
            // where YIN is biased (half the frame is near-silent). Don't trust its estimate.
            float eOld = 1.0e-12f, eNew = 1.0e-12f;
            for (int i = 0; i < window; ++i)
            {
                eOld += analysisBuf[(size_t) i] * analysisBuf[(size_t) i];
                eNew += analysisBuf[(size_t) (i + window)] * analysisBuf[(size_t) (i + window)];
            }
            const float balance = eNew / eOld;
            const bool offsetFrame = balance < 0.2f;
            const bool onsetFrame  = balance > 5.0f;

            if (r.periodSamples > 0.0f)
            {
                float fine = 0.0f, dmin = 0.0f;
                if (refinePeriod (r.periodSamples * (float) decim, fine, dmin))
                {
                    r.periodSamples = fine;
                    if (r.meanDiff > 1.0e-12f)
                        r.aperiodicity = std::min (r.aperiodicity, dmin / ((float) decim * r.meanDiff));
                }
                if (r.periodSamples < (float) minPeriod * 0.97f || r.periodSamples > (float) maxPeriod * 1.03f)
                    r.periodSamples = 0.0f;
            }

            const float onThresh = 0.20f, offThresh = 0.35f;
            const bool loud = r.rms > (voiced ? gate * 0.6f : gate);
            const bool periodic = r.periodSamples > 0.0f && r.aperiodicity < (voiced ? offThresh : onThresh);
            bool nowVoiced = loud && periodic;
            bool holdPrevious = false;

            if (onsetFrame && ! voiced)
                nowVoiced = false;                     // wait until the note has settled in the frame
            else if (offsetFrame && voiced && loud)
                holdPrevious = nowVoiced = true;       // keep the last reliable pitch through the decay

            // A sudden large jump with mediocre periodicity is almost always a transient
            // (note onset/offset, consonant): hold it as unvoiced instead of chasing it.
            if (nowVoiced && voiced && period > 0.0f && ! holdPrevious)
            {
                const float jump = std::abs (12.0f * std::log2 (r.periodSamples / period));
                if (jump > 2.5f && r.aperiodicity > 0.08f && ++jumpRejects <= 3)
                    nowVoiced = false;
                else
                    jumpRejects = 0;
            }
            else
            {
                jumpRejects = 0;
            }

            PitchFrame f;
            f.confidence = std::clamp (1.0f - r.aperiodicity, 0.0f, 1.0f);

            if (nowVoiced)
            {
                // median-of-three over consecutive voiced estimates kills isolated octave errors
                const float measured = holdPrevious ? period : r.periodSamples;
                periodHist[2] = periodHist[1];
                periodHist[1] = periodHist[0];
                periodHist[0] = measured;
                histCount = std::min (histCount + 1, 3);
                float p = measured;
                if (histCount == 3)
                {
                    float a = periodHist[0], b = periodHist[1], c = periodHist[2];
                    p = std::max (std::min (a, b), std::min (std::max (a, b), c));
                }

                if (! voiced) holdTime = 0.0f;
                voiced = true;
                unvoicedTime = 0.0f;
                period = p;

                const float midi = hzToMidi ((float) sr / p);
                const NoteMask allowed = allowedNotes();
                const int target = pickTarget (midi, allowed);

                if (target != currentTarget) holdTime = 0.0f;
                else holdTime += dt;
                currentTarget = target;

                float raw = target >= 0 ? (float) target - midi : 0.0f;

                // Flex: leave small deviations from the note centre partially untouched
                if (settings.flex > 0.0f && target >= 0)
                {
                    const float zone = settings.flex * 0.5f; // up to 50 cents
                    const float ad = std::abs (raw);
                    if (ad < zone)
                    {
                        const float g = ad / zone;
                        raw *= g * g * (3.0f - 2.0f * g);
                    }
                }

                // Retune speed + humanize (slower correction on sustained notes)
                const float sustain = smoothstep (0.08f, 0.35f, holdTime);
                const float tau = settings.retuneMs * 0.001f + settings.humanize * 0.30f * sustain;
                const float alpha = tau <= 1.0e-4f ? 1.0f : 1.0f - std::exp (-dt / tau);
                corr += (raw - corr) * alpha;

                // synthetic vibrato, fading in on sustained notes
                vibPhase += dt * settings.vibratoRateHz;
                vibPhase -= std::floor (vibPhase);
                const float vibFade = smoothstep (0.15f, 0.45f, holdTime);
                const float vib = settings.vibratoCents * 0.01f * vibFade
                                  * std::sin (2.0f * juce::MathConstants<float>::pi * vibPhase);

                const float shift = corr + settings.transposeSemis + settings.detuneCents * 0.01f + vib;
                ratio = std::exp2 (std::clamp (shift, -24.0f, 24.0f) / 12.0f);

                f.voiced = true;
                f.inputMidi = midi;
                f.outputMidi = midi + shift;
                f.targetMidi = target >= 0 ? (float) target + settings.transposeSemis : -1.0f;
                f.correction = corr;
            }
            else
            {
                voiced = false;
                histCount = 0;
                unvoicedTime += dt;
                if (unvoicedTime > 0.06f)
                {
                    corr = 0.0f;
                    currentTarget = -1;
                }
                ratio = 1.0f;
                f.voiced = false;
            }

            // remember this analysis together with the input time it describes, so each
            // grain can later use the estimate that matches its own position
            {
                const int W = ((maxPeriod + decim - 1) / decim + 2) * decim;
                auto& h = history[(size_t) (historyCount & (kHistory - 1))];
                h.centre = (double) inPos - 0.5 * ((double) W + (double) (voiced ? period : 0.0f));
                h.voiced = voiced;
                h.period = period;
                h.ratio = ratio;
                ++historyCount;
            }

            lastCorrectionCents.store (voiced ? corr * 100.0f : 0.0f, std::memory_order_relaxed);
            lastVoiced.store (voiced, std::memory_order_relaxed);
            frames.push (f);
        }

        NoteMask allowedNotes() const noexcept
        {
            if (settings.midiTarget && settings.midiHeld != 0)
                return settings.midiHeld;
            return (NoteMask) (scaleMask (settings.key, settings.scale) & ~settings.removed & 0x0fff);
        }

        int pickTarget (float midi, NoteMask allowed) const noexcept
        {
            if (allowed == 0) return -1;
            const int base = (int) std::floor (midi);
            int best = -1;
            float bestD = 1.0e9f;
            for (int n = base - 12; n <= base + 13; ++n)
            {
                if (! maskHas (allowed, n)) continue;
                const float d = std::abs ((float) n - midi);
                if (d < bestD) { bestD = d; best = n; }
            }
            // hysteresis: keep the current note unless the new one is clearly closer
            if (currentTarget >= 0 && currentTarget != best && maskHas (allowed, currentTarget))
            {
                const float dCur = std::abs ((float) currentTarget - midi);
                if (dCur < bestD + 0.12f && dCur < 1.0f)
                    return currentTarget;
            }
            return best;
        }

        static float smoothstep (float e0, float e1, float x) noexcept
        {
            const float t = std::clamp ((x - e0) / (e1 - e0), 0.0f, 1.0f);
            return t * t * (3.0f - 2.0f * t);
        }

        //======================================================================
        inline float readCubic (const std::vector<float>& ring, double pos) const noexcept
        {
            const double fl = std::floor (pos);
            const auto i = (int64_t) fl;
            const float f = (float) (pos - fl);
            const float y0 = ring[(size_t) ((i - 1) & mask)];
            const float y1 = ring[(size_t) (i & mask)];
            const float y2 = ring[(size_t) ((i + 1) & mask)];
            const float y3 = ring[(size_t) ((i + 2) & mask)];
            // Catmull-Rom
            const float c0 = y1;
            const float c1 = 0.5f * (y2 - y0);
            const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
            const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
            return ((c3 * f + c2) * f + c1) * f + c0;
        }

        /** Refines a candidate analysis mark by maximising correlation with the previous
            grain; sub-sample accurate via parabolic interpolation of the score. */
        double refineMark (double candidate, double previous, float tin) const noexcept
        {
            const int radius = std::clamp ((int) std::lround (tin * 0.08f), 1, kMaxMarkRadius);
            const int half = std::max (8, (int) std::lround (tin * 0.5f));
            const auto prev = (int64_t) std::llround (previous);
            const auto cand = (int64_t) std::llround (candidate);

            std::array<double, 2 * kMaxMarkRadius + 1> score {};
            int bestIdx = 0;
            for (int o = -radius; o <= radius; ++o)
            {
                double xy = 0.0, yy = 0.0;
                for (int j = -half; j < half; ++j)
                {
                    const float x = monoRing[(size_t) ((prev + j) & mask)];
                    const float y = monoRing[(size_t) ((cand + o + j) & mask)];
                    xy += (double) x * y;
                    yy += (double) y * y;
                }
                const int idx = o + radius;
                score[(size_t) idx] = xy / std::sqrt (yy + 1.0e-12);
                if (score[(size_t) idx] > score[(size_t) bestIdx]) bestIdx = idx;
            }

            double off = (double) (bestIdx - radius);
            if (bestIdx > 0 && bestIdx < 2 * radius)
            {
                const double s0 = score[(size_t) bestIdx - 1], s1 = score[(size_t) bestIdx], s2 = score[(size_t) bestIdx + 1];
                const double denom = s0 - 2.0 * s1 + s2;
                if (denom < -1.0e-12)
                    off += std::clamp (0.5 * (s0 - s2) / denom, -0.5, 0.5);
            }
            // waveform at `prev` lines up with `cand + off`; carry over the previous mark's fraction
            return (double) cand + off + (previous - (double) prev);
        }

        /** Analysis values interpolated at input time t (falls back to the latest values). */
        void lookupAnalysis (double t, bool& v, float& per, float& rat) const noexcept
        {
            if (historyCount == 0) return;
            const uint64_t newest = historyCount - 1;
            const uint64_t oldest = historyCount > kHistory ? historyCount - kHistory : 0;

            uint64_t i = newest;
            while (i > oldest && history[(size_t) (i & (kHistory - 1))].centre > t)
                --i;

            const auto& a = history[(size_t) (i & (kHistory - 1))];
            if (a.centre > t || i == newest)
            {
                v = a.voiced; per = a.period; rat = a.ratio;
                return;
            }
            const auto& b = history[(size_t) ((i + 1) & (kHistory - 1))];
            const double span = b.centre - a.centre;
            const float w = span > 0.0 ? (float) std::clamp ((t - a.centre) / span, 0.0, 1.0) : 1.0f;

            if (a.voiced && b.voiced)
            {
                v = true;
                per = a.period + (b.period - a.period) * w;
                rat = a.ratio + (b.ratio - a.ratio) * w;
            }
            else
            {
                const auto& n = w < 0.5f ? a : b;
                v = n.voiced; per = n.period; rat = n.ratio;
            }
        }

        void placeGrain()
        {
            const double sp = synthPos;
            const auto s = (int64_t) std::floor (sp);
            const double frac = sp - (double) s;
            bool v = voiced;
            float estPeriod = period, estRatio = ratio;
            lookupAnalysis (sp, v, estPeriod, estRatio);
            const float tin = v ? estPeriod : unvoicedPeriod;
            const float r = v ? estRatio : 1.0f;
            const float tout = tin / r;

            // grain half-length: one output period when shifting up (constant overlap),
            // one input period when shifting down (keeps the source periodicity clean)
            float h = std::max (std::min (tin, tout), 0.7f * tout);
            h = std::clamp (h, 16.0f, hMax);
            const double step = (double) formantStep;
            if (step > 1.0) h = std::min (h, hMax / (float) step); // bounded read-ahead

            double a;
            if (! v || ! lastGrainVoiced || std::abs (sp - aLast) > 3.0 * maxPeriod)
            {
                a = sp;
                contentDrift = 0.0;
            }
            else
            {
                // advance the analysis mark by a whole number of input periods so that
                // consecutive grains stay phase coherent; round() keeps it centred on sp
                // the synthesis clock advanced by the previous grain's period, so step the
                // analysis mark with that same period: identity stays drift-free
                const double periodStep = (double) lastTin;
                const double k = std::round ((sp - aLast) / periodStep);
                a = aLast + k * periodStep;
                if (k != 0.0)
                {
                    const double refined = refineMark (a, aLast, tin);
                    contentDrift += refined - a; // accumulated period-estimate error
                    a = refined;
                }
            }
            aLast = a;
            lastGrainVoiced = v;
            lastTin = tin;
           #ifdef TONAL_DEBUG_GRAINS
            if (debugGrains) debugGrains->push_back ({ sp, a, tin, tout, v ? 1.0 : 0.0 });
           #endif

            const int H = (int) std::ceil (h);
            const float invH = juce::MathConstants<float>::pi / h;

            for (int j = -H; j <= H; ++j)
            {
                const double x = (double) j - frac;          // exact distance from the synthesis mark
                if (std::abs (x) >= (double) h) continue;
                const float w = 0.5f + 0.5f * std::cos ((float) x * invH);
                const auto oi = (size_t) ((s + j) & mask);
                wacc[oi] += w;
                const double rp = a + x * step;
                for (int c = 0; c < channels; ++c)
                    acc[(size_t) c][oi] += w * readCubic (inRing[(size_t) c], rp);
            }

            // Let the synthesis clock absorb the accumulated estimate error, so the wet
            // signal stays time-aligned with the dry signal (important for Mix < 100 %).
            // The step change is capped at 0.3 % (< 5 cents, typically < 1 cent).
            double steer = 0.0;
            if (v)
            {
                // only near unity ratio (no audible pitch change requested): there the dry/wet
                // alignment matters; while correcting, exact output pitch has priority
                const double shiftSemis = std::abs (12.0 * std::log2 ((double) r));
                const double weight = std::clamp (1.0 - shiftSemis / 0.25, 0.0, 1.0);
                steer = weight * std::clamp (contentDrift * 0.25, -0.003 * (double) tout, 0.003 * (double) tout);
                contentDrift -= steer;
                if (weight <= 0.0) contentDrift *= 0.9; // forget drift accumulated while shifting
            }
            synthPos += std::max (1.0, (double) tout + steer);
        }

        //======================================================================
        double sr = 44100.0;
        int channels = 2;
        int ringSize = 0;
        int64_t mask = 0;

        std::vector<std::vector<float>> inRing, acc;
        std::vector<float> wacc, monoRing, decimRing, analysisBuf;
        static constexpr int kMaxRefineLags = 64;
        static constexpr int kMaxMarkRadius = 160;

        struct AnalysisFrame { double centre = 0.0; bool voiced = false; float period = 256.0f, ratio = 1.0f; };
        static constexpr uint64_t kHistory = 128;
        std::array<AnalysisFrame, kHistory> history {};
        uint64_t historyCount = 0;
        int decim = 1, decimCounter = 0;
        int64_t decimPos = 0;

        YinDetector yin;
        PitchFrameQueue frames;
        EngineSettings settings;

        VoiceType voice = VoiceType::AltoTenor;
        int maxPeriod = 600, minPeriod = 40, reach = 900, latency = 1500, hop = 128;
        float hMax = 600.0f, unvoicedPeriod = 256.0f, gate = 0.0025f;

        int64_t inPos = 0;
        int hopCounter = 0;
        double synthPos = 0.0, aLast = 0.0, contentDrift = 0.0;
        float lastTin = 256.0f;
        bool lastGrainVoiced = false;
        float formantStep = 1.0f;

        float hpCoeff = 0.995f, hpX = 0.0f, hpY = 0.0f;
        float lpB0 = 0, lpB1 = 0, lpB2 = 0, lpA1 = 0, lpA2 = 0;
        float lpZ[4] {};

        bool voiced = false;
        float period = 256.0f, ratio = 1.0f, corr = 0.0f;
        int currentTarget = -1;
        float holdTime = 0.0f, unvoicedTime = 1.0f, vibPhase = 0.0f;
        float periodHist[3] {};
        int histCount = 0, jumpRejects = 0;
        float gainSmoothed = -1.0f, mixSmoothed = -1.0f;
    };
}
