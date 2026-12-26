#include "Analyser.h"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace
{
constexpr double pi = 3.14159265358979323846;

// How often each note of the scale turns up in major and minor music. Profiles
// from A. Faraldo et al., "Key estimation in electronic dance music" and follow-up
// work, measured on club tracks. Of the five published sets tried, these scored best.
constexpr std::array<double, 12> majorProfile { 1.00, 0.00, 0.42, 0.00, 0.53, 0.37, 0.00, 0.77, 0.00, 0.38, 0.21, 0.30 };
constexpr std::array<double, 12> minorProfile { 1.00, 0.00, 0.36, 0.39, 0.00, 0.38, 0.00, 0.74, 0.27, 0.00, 0.42, 0.23 };

double correlation (const std::array<double, 12>& notes, const std::array<double, 12>& profile, int tonic)
{
    double meanN = 0, meanP = 0;
    for (int i = 0; i < 12; ++i) { meanN += notes[(size_t) i]; meanP += profile[(size_t) i]; }
    meanN /= 12; meanP /= 12;

    double np = 0, nn = 0, pp = 0;
    for (int i = 0; i < 12; ++i)
    {
        const double n = notes[(size_t) ((i + tonic) % 12)] - meanN;
        const double p = profile[(size_t) i] - meanP;
        np += n * p; nn += n * n; pp += p * p;
    }
    return nn > 0 ? np / std::sqrt (nn * pp) : 0.0;
}

constexpr float minFocus = 1.35f;
}

//==============================================================================
Analyser::FFT::FFT (int n)
    : size (n), window ((size_t) n), re ((size_t) n), im ((size_t) n),
      cosT ((size_t) n / 2), sinT ((size_t) n / 2), bitrev ((size_t) n)
{
    int bits = 0;
    while ((1 << bits) < n) ++bits;

    for (int i = 0; i < n; ++i)
    {
        window[(size_t) i] = (float) (0.5 - 0.5 * std::cos (2.0 * pi * i / n));
        int r = 0;
        for (int b = 0; b < bits; ++b) if (i & (1 << b)) r |= 1 << (bits - 1 - b);
        bitrev[(size_t) i] = r;
    }
    for (int i = 0; i < n / 2; ++i)
    {
        cosT[(size_t) i] = (float) std::cos (2.0 * pi * i / n);
        sinT[(size_t) i] = (float) -std::sin (2.0 * pi * i / n);
    }
}

void Analyser::FFT::magnitudes (const float* in, float* out)
{
    for (int i = 0; i < size; ++i)
    {
        const auto j = (size_t) bitrev[(size_t) i];
        re[j] = in[i] * window[(size_t) i];
        im[j] = 0.0f;
    }
    for (int len = 2; len <= size; len <<= 1)
    {
        const int half = len / 2, step = size / len;
        for (int start = 0; start < size; start += len)
            for (int k = 0; k < half; ++k)
            {
                const float wr = cosT[(size_t) (k * step)], wi = sinT[(size_t) (k * step)];
                const auto a = (size_t) (start + k), b = a + (size_t) half;
                const float tr = re[b] * wr - im[b] * wi, ti = re[b] * wi + im[b] * wr;
                re[b] = re[a] - tr; im[b] = im[a] - ti;
                re[a] += tr;        im[a] += ti;
            }
    }
    const float scale = 2.0f / (float) size;
    for (int i = 0; i < size / 2; ++i)
        out[i] = scale * std::sqrt (re[(size_t) i] * re[(size_t) i] + im[(size_t) i] * im[(size_t) i]);
}

//==============================================================================
Analyser::Analyser() { prepare (44100.0, 0.0f); }

void Analyser::prepare (double inputSampleRate, float memorySeconds)
{
    inStep = inputSampleRate / rate;

    // Low-pass at whichever Nyquist is lower
    const double cutoff = std::min (1.0, 1.0 / inStep) * 0.94;
    const int half = (int) std::ceil (sincHalf / cutoff);
    inTaps = 2 * half;
    sincTable.assign ((size_t) ((sincSteps + 1) * inTaps), 0.0f);
    for (int s = 0; s <= sincSteps; ++s)
        for (int t = 0; t < inTaps; ++t)
        {
            const double x = (t - half + 1) - (double) s / sincSteps;
            const double w = std::abs (x) < half ? 0.5 + 0.5 * std::cos (pi * x / half) : 0.0;
            const double a = pi * cutoff * x;
            sincTable[(size_t) (s * inTaps + t)] = (float) (cutoff * w * (std::abs (a) < 1e-9 ? 1.0 : std::sin (a) / a));
        }
    inRing.assign ((size_t) inTaps, 0.0f);

    forget = memorySeconds > 0 ? std::exp (-(pitchHop / rate) / memorySeconds) : 1.0;
    maxOnsets = (size_t) ((memorySeconds > 0 ? 60.0 : 1200.0) * onsetRate);

    for (int b = 0; b <= numBands; ++b)
    {
        const double hz = 40.0 * std::pow (10000.0 / 40.0, (double) b / numBands);
        int bin = (int) std::lround (hz * onsetSize / rate);
        if (b > 0) bin = std::max (bin, bandEdges[(size_t) b - 1] + 1);
        bandEdges[(size_t) b] = std::min (bin, onsetSize / 2);
    }
    reset();
}

void Analyser::reset()
{
    std::fill (inRing.begin(), inRing.end(), 0.0f);
    inWrite = 0; inPos = 0.0; inCount = 0;
    ring.assign ((size_t) pitchSize, 0.0f);
    scratch.assign ((size_t) pitchSize, 0.0f);
    ringWrite = sincePitch = sinceOnset = 0;
    pitchMag.assign ((size_t) pitchSize / 2, 0.0f);
    prevPitchMag = prevPrevPitchMag = pitchMag;
    onsetMag.assign ((size_t) onsetSize / 2, 0.0f);
    cents.assign (1200, 0.0);
    bassCents.assign (1200, 0.0);
    tuning.fill (0.0);
    prevBands.fill (0.0f);
    onsets.clear();
    activeSeconds = 0.0;
    pitchFrames = 0;
}

void Analyser::push (const float* in, int n)
{
    for (int i = 0; i < n; ++i)
    {
        inRing[(size_t) inWrite] = std::isfinite (in[i]) ? in[i] : 0.0f;
        inWrite = (inWrite + 1) % inTaps;
        ++inCount;

        // inPos is the next output time, relative to the newest input sample
        while (inPos < 1.0)
        {
            const double f = inPos * sincSteps;
            const float* row = sincTable.data() + (size_t) std::lround (f) * (size_t) inTaps;
            float sum = 0.0f;
            for (int t = 0, r = inWrite; t < inTaps; ++t)
            {
                sum += row[t] * inRing[(size_t) r];
                if (++r == inTaps) r = 0;
            }
            pushResampled (sum);
            inPos += inStep;
        }
        inPos -= 1.0;
    }
}

void Analyser::pushResampled (float x)
{
    ring[(size_t) ringWrite] = x;
    ringWrite = (ringWrite + 1) % pitchSize;
    if (++sinceOnset >= onsetHop) { sinceOnset = 0; onsetFrame(); }
    if (++sincePitch >= pitchHop) { sincePitch = 0; pitchFrame(); }
}

//==============================================================================
void Analyser::pitchFrame()
{
    std::rotate_copy (ring.begin(), ring.begin() + ringWrite, ring.end(), scratch.begin());

    double energy = 0;
    for (float s : scratch) energy += s * s;
    if (energy / pitchSize < 1e-7) return;          // below about -70 dBFS

    std::swap (prevPrevPitchMag, prevPitchMag);
    std::swap (prevPitchMag, pitchMag);
    pitchFFT.magnitudes (scratch.data(), pitchMag.data());
    activeSeconds += pitchHop / rate;
    if (++pitchFrames < 3) return;

    // Use the frame between its two neighbours. Taking the median of the three
    // keeps notes that last and drops drum hits, which don't.
    const auto& a = prevPrevPitchMag; const auto& b = prevPitchMag; const auto& c = pitchMag;
    auto held = [&] (int k)
    {
        const auto i = (size_t) k;
        return std::max (std::min (a[i], b[i]), std::min (std::max (a[i], b[i]), c[i]));
    };

    const double binHz = rate / pitchSize;
    const int lo = (int) (50.0 / binHz), hi = (int) (2100.0 / binHz);

    peaks.clear();
    double strongest = 0;

    for (int k = lo; k < hi; ++k)
    {
        const float m = b[(size_t) k];
        if (m <= b[(size_t) k - 1] || m < b[(size_t) k + 1] || m < 1e-6f) continue;

        // A note stands out from the bins around it, noise doesn't
        double around = 0;
        for (int d = 4; d <= 9; ++d) around += b[(size_t) (k - d)] + b[(size_t) (k + d)];
        if (m < 3.0 * around / 12.0) continue;

        const double l = std::log (b[(size_t) k - 1] + 1e-12), p = std::log (m + 1e-12), r = std::log (b[(size_t) k + 1] + 1e-12);
        const double offset = 0.5 * (l - r) / (l - 2 * p + r);
        const double amp = held (k);
        peaks.push_back ({ (k + offset) * binHz, amp });
        strongest = std::max (strongest, amp);
    }
    if (strongest <= 0) return;

    for (auto& v : cents)     v *= forget;
    for (auto& v : bassCents) v *= forget;
    for (auto& v : tuning)    v *= forget;

    // The 3rd and 5th harmonics of a note land on other notes of the scale (a C
    // also sounds a quiet G and E). Turn those down when their source is there.
    auto levelAt = [&] (double hz)
    {
        const auto k = (size_t) std::lround (hz / binHz);
        return hz < 45.0 ? 0.0 : (double) std::max ({ b[k - 1], b[k], b[k + 1] });
    };

    for (const auto& pk : peaks)
    {
        if (pk.amp < strongest * 0.01) continue;
        double w = std::sqrt (pk.amp / strongest);      // compress, so loud parts don't own the result
        const double source = std::max (levelAt (pk.hz / 3.0), levelAt (pk.hz / 5.0));
        w *= 1.0 - 0.5 * source / (source + pk.amp);
        const double pitch = 1200.0 * std::log2 (pk.hz / 440.0) + 900.0 + 12000.0;   // C = 0
        const auto bin = (size_t) ((int64_t) std::lround (pitch) % 1200);

        const double high = pk.hz > 1000.0 ? 1000.0 / pk.hz : 1.0;   // upper partials say less about the key
        cents[bin] += w * high;
        if (pk.hz < 220.0) bassCents[bin] += w;

        // Low notes are too coarsely resolved to say much about tuning
        tuning[bin % 100] += w * std::min (1.0, pk.hz / 220.0);
    }
}

void Analyser::onsetFrame()
{
    for (int i = 0, r = (ringWrite - onsetSize + pitchSize) % pitchSize; i < onsetSize; ++i)
    {
        scratch[(size_t) i] = ring[(size_t) r];
        if (++r == pitchSize) r = 0;
    }
    onsetFFT.magnitudes (scratch.data(), onsetMag.data());

    float flux = 0.0f;
    for (int b = 0; b < numBands; ++b)
    {
        float sum = 0.0f;
        for (int k = bandEdges[(size_t) b]; k < bandEdges[(size_t) b + 1]; ++k) sum += onsetMag[(size_t) k];
        const float level = std::log1p (300.0f * sum);
        flux += std::max (0.0f, level - prevBands[(size_t) b]);
        prevBands[(size_t) b] = level;
    }
    onsets.push_back (flux);
    if (onsets.size() >= maxOnsets + 1024)
        onsets.erase (onsets.begin(), onsets.begin() + (std::ptrdiff_t) (onsets.size() - maxOnsets));
}

//==============================================================================
Analyser::Result Analyser::analyse() const
{
    Result r;
    r.secondsHeard = (float) activeSeconds;
    if (activeSeconds >= 1.0) analyseKey (r);
    analyseTempo (r);
    return r;
}

void Analyser::analyseKey (Result& r) const
{
    // Tuning: with everything folded into one semitone, where does the peak sit?

    int best = 0;
    double bestSum = -1, meanSum = 0;
    std::array<double, 100> smooth {};
    for (int c = 0; c < 100; ++c)
    {
        double s = 0;
        for (int d = -16; d <= 16; ++d) s += tuning[(size_t) ((c + d + 100) % 100)] * (0.5 + 0.5 * std::cos (pi * d / 17.0));
        smooth[(size_t) c] = s;
        meanSum += s / 100.0;
        if (s > bestSum) { bestSum = s; best = c; }
    }
    if (meanSum <= 0) return;

    const double l = smooth[(size_t) ((best + 99) % 100)], p = smooth[(size_t) best], h = smooth[(size_t) ((best + 1) % 100)];
    const double curve = l - 2 * p + h;
    double offset = best + (curve < 0 ? 0.5 * (l - h) / curve : 0.0);
    if (offset > 50.0) offset -= 100.0;

    // Drums and noise spread evenly over the semitone. Music piles up in one place.
    r.focus = (float) (bestSum / meanSum);
    if (r.focus < minFocus) return;

    r.tuningKnown = true;
    r.cents = (float) offset;

    // Notes, measured on the track's own tuning rather than on A = 440
    auto fromCents = [offset] (const std::vector<double>& src)
    {
        std::array<double, 12> out {};
        for (int n = 0; n < 12; ++n)
            for (int d = -45; d <= 45; ++d)
            {
                const int i = ((int) std::lround (n * 100 + offset) + d + 2400) % 1200;
                out[(size_t) n] += src[(size_t) i] * std::exp (-0.5 * (d / 18.0) * (d / 18.0));
            }
        return out;
    };
    const auto all = fromCents (cents), bass = fromCents (bassCents);

    const double top = *std::max_element (all.begin(), all.end());
    if (top <= 0) return;
    for (size_t i = 0; i < 12; ++i) r.notes[i] = (float) (all[i] / top);

    const double bassTop = *std::max_element (bass.begin(), bass.end());
    std::array<double, 12> notes {};
    for (size_t i = 0; i < 12; ++i) notes[i] = all[i] / top + (bassTop > 0 ? 0.5 * bass[i] / bassTop : 0.0);

    double first = -2, second = -2;
    for (int k = 0; k < 24; ++k)
    {
        const Key key { k % 12, k >= 12 };
        const double score = correlation (notes, key.minor ? minorProfile : majorProfile, key.tonic);
        if (score > first)       { second = first; r.runnerUp = r.key; first = score; r.key = key; }
        else if (score > second) { second = score; r.runnerUp = key; }
    }
    if (first < 0.5)     // tuned drums, or no clear scale
    {
        r.key = r.runnerUp = {};
        r.tuningKnown = false;
        r.notes = {};
        return;
    }

    // On the test songs, answers with a lead under 0.06 were right about 1 time
    // in 3. Above it, about 9 in 10.
    r.keyIsClose = first - second < 0.06;
}

void Analyser::analyseTempo (Result& r) const
{
    // Take out the slow drift, keep the hits
    const int n = (int) std::min (onsets.size(), maxOnsets);
    const float* src = onsets.data() + (onsets.size() - (size_t) n);
    if (n < (int) (2.0 * onsetRate)) return;

    std::vector<double> sums ((size_t) n + 1, 0.0), env ((size_t) n);
    for (int i = 0; i < n; ++i) sums[(size_t) i + 1] = sums[(size_t) i] + src[i];
    const int half = (int) (0.4 * onsetRate);
    double power = 0;
    for (int i = 0; i < n; ++i)
    {
        const int a = std::max (0, i - half), b = std::min (n, i + half + 1);
        env[(size_t) i] = std::max (0.0, src[i] - (sums[(size_t) b] - sums[(size_t) a]) / (b - a));
    }
    const double mean = std::accumulate (env.begin(), env.end(), 0.0) / n;
    for (auto& v : env) { v -= mean; power += v * v; }
    if (power <= 1e-9) return;

    // Autocorrelation: how well does the track line up with itself, shifted by a beat?
    const int maxLag = std::min (n - 1, (int) (8.0 * onsetRate) + 4);
    std::vector<double> ac ((size_t) maxLag + 1, 0.0);
    for (int lag = 1; lag <= maxLag; ++lag)
    {
        double s = 0;
        for (int i = lag; i < n; ++i) s += env[(size_t) i] * env[(size_t) (i - lag)];
        ac[(size_t) lag] = s / power * n / (n - lag);
    }
    auto at = [&] (double lag)
    {
        const int i = (int) lag;
        if (i + 1 > maxLag) return 0.0;
        // Best of the neighbourhood: beats rarely land exactly on a frame
        const double f = lag - i;
        return std::max (ac[(size_t) i] * (1 - f) + ac[(size_t) i + 1] * f,
                         0.9 * std::max (ac[(size_t) i], ac[(size_t) i + 1]));
    };

    const double maxUsable = std::min ((double) maxLag, 0.6 * n);
    auto fit = [&] (double bpm)
    {
        // A bar or two later counts most: that's where syncopated patterns, which
        // can look like a faster beat close up, give themselves away.
        const double lag = 60.0 / bpm * onsetRate;
        double sum = at (lag) + at (2 * lag) + 0.5 * at (3 * lag) + 1.5 * at (4 * lag), weight = 4.0;
        if (8 * lag < maxUsable) { sum += 1.5 * at (8 * lag); weight += 1.5; }
        return sum / weight;
    };
    auto preference = [] (double bpm, double centre, double octaves)
    {
        const double d = std::log2 (bpm / centre) / octaves;
        return std::exp (-0.5 * d * d);
    };

    // First find the beat, with hardly any preference for one tempo over another...
    double bestScore = 0, coarse = 0;
    for (double bpm = 60.0; bpm <= 200.0; bpm *= 1.004)
    {
        const double score = fit (bpm) * preference (bpm, 125.0, 1.5);
        if (score > bestScore) { bestScore = score; coarse = bpm; }
    }
    if (bestScore <= 0) return;

    // ...then decide whether to call it that, half or double. A beat fits all three
    // about as well, so this goes by the range most tracks are written in.
    const double beat = coarse;
    bestScore = 0;
    for (double bpm : { beat * 0.5, beat, beat * 2.0 })
    {
        if (bpm < 60.0 || bpm > 200.0) continue;
        const double score = fit (bpm) * preference (bpm, 130.0, 0.65);
        if (score > bestScore) { bestScore = score; coarse = bpm; }
    }
    if (fit (coarse) < 0.15) return;        // no steady beat

    // Fine tuning: over the whole recording even a 0.05 BPM error drifts out of
    // step, so find the tempo that stays in step to the end.
    const double range = std::max (0.012, 1.2 / (n / onsetRate) / (coarse / 60.0));
    const double step = 0.08 / ((n / onsetRate) * 4.0);      // Hz
    double bestSum = -1, fineHz = coarse / 60.0;
    const double centre = coarse / 60.0;
    std::vector<double> fits, freqs;
    for (double f = centre * (1 - range); f <= centre * (1 + range); f += step)
    {
        double sum = 0;
        for (int hN = 1; hN <= 4; ++hN)
        {
            const double w = 2.0 * pi * f * hN / onsetRate;
            const double cr = std::cos (w), ci = std::sin (w);
            double pr = 1, pin = 0, sr = 0, si = 0;
            for (int i = 0; i < n; ++i)
            {
                sr += env[(size_t) i] * pr; si += env[(size_t) i] * pin;
                const double t = pr * cr - pin * ci; pin = pr * ci + pin * cr; pr = t;
            }
            sum += std::sqrt (sr * sr + si * si);
        }
        fits.push_back (sum); freqs.push_back (f);
        if (sum > bestSum) { bestSum = sum; fineHz = f; }
    }
    const auto bi = (size_t) (std::max_element (fits.begin(), fits.end()) - fits.begin());
    if (bi > 0 && bi + 1 < fits.size())
    {
        const double a = fits[bi - 1], b = fits[bi], c = fits[bi + 1], d = a - 2 * b + c;
        if (d < 0) fineHz = freqs[bi] + 0.5 * (a - c) / d * step;
    }

    r.bpm = (float) (fineHz * 60.0);
}
