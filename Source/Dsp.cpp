#include "Dsp.h"
#include <complex>
#include <cmath>
#include <algorithm>
#include <numeric>

namespace ts
{
using cpx = std::complex<float>;
static constexpr double kPi = 3.14159265358979323846;

const char* const noteNames[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

juce::String keyName (int pc, bool minor)
{
    return juce::String (noteNames[((pc % 12) + 12) % 12]) + (minor ? " min" : " maj");
}

juce::String camelot (int pc, bool minor)
{
    static const int mn[12] = { 5, 12, 7, 2, 9, 4, 11, 6, 1, 8, 3, 10 };  // C..B minor
    static const int mj[12] = { 8, 3, 10, 5, 12, 7, 2, 9, 4, 11, 6, 1 };  // C..B major
    pc = ((pc % 12) + 12) % 12;
    return minor ? juce::String (mn[pc]) + "A" : juce::String (mj[pc]) + "B";
}

void relativeKey (int pc, bool minor, int& rpc, bool& rminor)
{
    rpc = minor ? (pc + 3) % 12 : (pc + 9) % 12;
    rminor = ! minor;
}

// ───────────── FFT (radix-2, önceden hesaplı twiddle) ─────────────
struct FFT
{
    explicit FFT (int size) : n (size), tw ((size_t) size / 2), rev ((size_t) size)
    {
        for (int k = 0; k < n / 2; ++k)
            tw[(size_t) k] = cpx ((float) std::cos (-2.0 * kPi * k / n), (float) std::sin (-2.0 * kPi * k / n));
        int bits = 0;
        while ((1 << bits) < n) ++bits;
        for (int i = 0; i < n; ++i)
        {
            int r = 0;
            for (int b = 0; b < bits; ++b)
                if (i & (1 << b)) r |= 1 << (bits - 1 - b);
            rev[(size_t) i] = r;
        }
    }

    void run (cpx* a, bool inverse) const
    {
        for (int i = 0; i < n; ++i)
            if (i < rev[(size_t) i]) std::swap (a[i], a[rev[(size_t) i]]);

        for (int len = 2; len <= n; len <<= 1)
        {
            const int half = len / 2, step = n / len;
            for (int i = 0; i < n; i += len)
                for (int j = 0; j < half; ++j)
                {
                    cpx w = tw[(size_t) (j * step)];
                    if (inverse) w = std::conj (w);
                    const cpx u = a[i + j], v = a[i + j + half] * w;
                    a[i + j] = u + v;
                    a[i + j + half] = u - v;
                }
        }
        if (inverse)
        {
            const float s = 1.0f / (float) n;
            for (int i = 0; i < n; ++i) a[i] *= s;
        }
    }

    int n;
    std::vector<cpx> tw;
    std::vector<int> rev;
};

static std::vector<float> hann (int n)
{
    std::vector<float> w ((size_t) n);
    for (int i = 0; i < n; ++i)
        w[(size_t) i] = (float) (0.5 - 0.5 * std::cos (2.0 * kPi * i / n));
    return w;
}

static std::vector<float> toMonoDecimated (const juce::AudioBuffer<float>& buf, int factor)
{
    const int n = buf.getNumSamples(), ch = buf.getNumChannels();
    std::vector<float> out ((size_t) (n / factor));
    for (size_t i = 0; i < out.size(); ++i)
    {
        double s = 0;
        for (int c = 0; c < ch; ++c)
        {
            const float* d = buf.getReadPointer (c) + i * (size_t) factor;
            for (int k = 0; k < factor; ++k) s += d[k];
        }
        out[i] = (float) (s / (factor * std::max (ch, 1)));
    }
    return out;
}

static double pearson (const double* a, const double* b, int n)
{
    double ma = 0, mb = 0;
    for (int i = 0; i < n; ++i) { ma += a[i]; mb += b[i]; }
    ma /= n; mb /= n;
    double sab = 0, saa = 0, sbb = 0;
    for (int i = 0; i < n; ++i)
    {
        sab += (a[i] - ma) * (b[i] - mb);
        saa += (a[i] - ma) * (a[i] - ma);
        sbb += (b[i] - mb) * (b[i] - mb);
    }
    return sab / std::sqrt (saa * sbb + 1e-12);
}

// ───────────── tempo ─────────────
static void analyseTempo (const juce::AudioBuffer<float>& buf, double sr, Analysis& res)
{
    const int dec = std::max (1, (int) std::round (sr / 11025.0));
    const auto x = toMonoDecimated (buf, dec);
    const double sr2 = sr / dec;
    const int N = 1024, H = 64;
    const double fps = sr2 / H;
    if ((int) x.size() < N * 8) { res.bpm = 120; res.bpmConf = 0; return; }

    FFT fft (N);
    const auto w = hann (N);
    const int frames = ((int) x.size() - N) / H;
    std::vector<float> prev ((size_t) N / 2 + 1, 0.0f), cur ((size_t) N / 2 + 1);
    std::vector<double> env ((size_t) frames, 0.0);
    std::vector<cpx> a ((size_t) N);

    for (int f = 0; f < frames; ++f)
    {
        const float* src = x.data() + (size_t) f * H;
        for (int i = 0; i < N; ++i) a[(size_t) i] = cpx (src[i] * w[(size_t) i], 0.0f);
        fft.run (a.data(), false);
        double flux = 0;
        for (int k = 1; k <= N / 2; ++k)
        {
            cur[(size_t) k] = std::log1p (100.0f * std::abs (a[(size_t) k]));
            const float d = cur[(size_t) k] - prev[(size_t) k];
            if (d > 0) flux += d;
        }
        env[(size_t) f] = f == 0 ? 0 : flux;
        std::swap (prev, cur);
    }

    // yerel ortalamayı çıkar (~0.4 s), yarım dalga doğrult
    const int win = std::max (1, (int) (fps * 0.4));
    std::vector<double> o ((size_t) frames);
    double run = 0;
    std::vector<double> cs ((size_t) frames + 1, 0.0);
    for (int i = 0; i < frames; ++i) cs[(size_t) i + 1] = cs[(size_t) i] + env[(size_t) i];
    for (int i = 0; i < frames; ++i)
    {
        const int lo = std::max (0, i - win), hi = std::min (frames, i + win + 1);
        run = (cs[(size_t) hi] - cs[(size_t) lo]) / (hi - lo);
        o[(size_t) i] = std::max (0.0, env[(size_t) i] - run);
    }

    auto ac = [&] (int lag) -> double
    {
        if (lag <= 0 || lag >= frames) return 0;
        double s = 0;
        for (int i = 0; i + lag < frames; ++i) s += o[(size_t) i] * o[(size_t) (i + lag)];
        return s / (frames - lag);
    };

    const int minLag = (int) std::floor (fps * 60.0 / 200.0);
    const int maxLag = (int) std::ceil (fps * 60.0 / 55.0);
    std::vector<double> acv ((size_t) maxLag + 3, 0.0);
    for (int L = std::max (1, minLag - 1); L <= maxLag + 1; ++L) acv[(size_t) L] = ac (L);

    int best = minLag;
    double bestScore = -1;
    for (int L = minLag; L <= maxLag; ++L)
    {
        const double bpm = 60.0 * fps / L;
        const double l2 = std::log2 (bpm / 120.0);
        const double score = acv[(size_t) L] * std::exp (-0.5 * l2 * l2 / (0.9 * 0.9));
        if (score > bestScore) { bestScore = score; best = L; }
    }

    auto refinePeak = [&] (double center, int radius) -> double
    {
        int c = (int) std::round (center);
        int bi = c;
        double bv = -1;
        for (int L = c - radius; L <= c + radius; ++L)
        {
            const double v = ac (L);
            if (v > bv) { bv = v; bi = L; }
        }
        const double y0 = ac (bi - 1), y1 = bv, y2 = ac (bi + 1);
        const double den = y0 - 2 * y1 + y2;
        const double off = std::abs (den) > 1e-12 ? 0.5 * (y0 - y2) / den : 0.0;
        return bi + juce::jlimit (-0.5, 0.5, off);
    };

    double lag = refinePeak (best, 1);
    // katlarda tekrar ara -> çok daha hassas periyot
    for (int m : { 2, 4, 8, 16 })
    {
        if (lag * m > frames / 3.0) break;
        lag = refinePeak (lag * m, std::max (2, m / 2)) / m;
    }

    double bpm = 60.0 * fps / lag;
    while (bpm < 85.0) bpm *= 2.0;
    while (bpm >= 175.0) bpm /= 2.0;

    double mean = 0;
    for (int L = minLag; L <= maxLag; ++L) mean += acv[(size_t) L];
    mean /= (maxLag - minLag + 1);
    res.bpm = std::round (bpm * 100.0) / 100.0;
    res.bpmConf = juce::jlimit (0.05, 1.0, (acv[(size_t) best] / (mean + 1e-12) - 1.0) / 1.5);
}

// ───────────── ton ─────────────
// Her yarım ton eşit ağırlıkta (nota başına max), zamanda medyan filtre (davulları bastırır),
// EDM/trap için ayarlı "edma" ton profili.
static void analyseKey (const juce::AudioBuffer<float>& buf, double sr, Analysis& res)
{
    const int dec = std::max (1, (int) std::round (sr / 22050.0));
    const auto x = toMonoDecimated (buf, dec);
    const double sr2 = sr / dec;
    const int N = 8192, H = 2048, loM = 28, hiM = 96, nNotes = hiM - loM + 1, med = 9;
    if ((int) x.size() < N * 2) return;

    FFT fft (N);
    const auto w = hann (N);
    std::vector<int> binNote ((size_t) N / 2 + 1, -1);
    for (int k = 1; k <= N / 2; ++k)
    {
        const double f = k * sr2 / N;
        const int m = (int) std::round (69.0 + 12.0 * std::log2 (f / 440.0));
        if (m >= loM && m <= hiM) binNote[(size_t) k] = m - loM;
    }

    std::vector<std::vector<float>> rows;
    std::vector<cpx> a ((size_t) N);
    for (size_t start = 0; start + (size_t) N <= x.size(); start += (size_t) H)
    {
        for (int i = 0; i < N; ++i) a[(size_t) i] = cpx (x[start + (size_t) i] * w[(size_t) i], 0.0f);
        fft.run (a.data(), false);
        std::vector<float> note ((size_t) nNotes, 0.0f);
        for (int k = 1; k <= N / 2; ++k)
            if (binNote[(size_t) k] >= 0)
                note[(size_t) binNote[(size_t) k]] = std::max (note[(size_t) binNote[(size_t) k]], std::abs (a[(size_t) k]));
        rows.push_back (std::move (note));
    }
    const int F = (int) rows.size();

    double chroma[12] = {};
    std::vector<float> win;
    for (int t = 0; t < F; ++t)
    {
        double c[12] = {};
        for (int n = 0; n < nNotes; ++n)
        {
            win.clear();
            for (int u = std::max (0, t - med / 2); u <= std::min (F - 1, t + med / 2); ++u) win.push_back (rows[(size_t) u][(size_t) n]);
            std::nth_element (win.begin(), win.begin() + (long) win.size() / 2, win.end());
            c[(n + loM) % 12] += win[win.size() / 2];
        }
        const double mx = *std::max_element (c, c + 12);
        if (mx > 1e-9)
            for (int i = 0; i < 12; ++i) chroma[i] += c[i] / mx;
    }

    static const double major[12] = { 0.16519551, 0.04749026, 0.08293076, 0.06687112, 0.09994645, 0.09274123,
                                      0.05294487, 0.13159476, 0.05218986, 0.07443653, 0.06940723, 0.0642515 };
    static const double minor[12] = { 0.17235348, 0.04, 0.0761009, 0.12, 0.05621498, 0.08527853,
                                      0.0497915, 0.13451001, 0.07458916, 0.05003023, 0.09187879, 0.05545106 };
    double best = -2, second = -2;
    int bestPc = 0;
    bool bestMin = true;
    for (int pc = 0; pc < 12; ++pc)
    {
        double rolled[12];
        for (int i = 0; i < 12; ++i) rolled[i] = chroma[(i + pc) % 12];
        const double rM = pearson (rolled, major, 12), rm = pearson (rolled, minor, 12);
        for (auto [r, isMin] : { std::pair<double, bool> { rM, false }, { rm, true } })
        {
            if (r > best) { second = best; best = r; bestPc = pc; bestMin = isMin; }
            else if (r > second) second = r;
        }
    }
    res.keyPc = bestPc;
    res.minor = bestMin;
    res.keyConf = juce::jlimit (0.05, 1.0, best * 0.6 + (best - second) * 4.0);
}

Analysis analyse (const juce::AudioBuffer<float>& buf, double sr)
{
    Analysis r;
    analyseTempo (buf, sr, r);
    analyseKey (buf, sr, r);
    return r;
}

// ───────────── resample / pitch ─────────────
static inline float cubicAt (const float* x, int n, double pos)
{
    const int i = (int) std::floor (pos);
    const float t = (float) (pos - i);
    auto g = [&] (int k) { return x[juce::jlimit (0, n - 1, k)]; };
    const float y0 = g (i - 1), y1 = g (i), y2 = g (i + 1), y3 = g (i + 2);
    return y1 + 0.5f * t * (y2 - y0 + t * (2.0f * y0 - 5.0f * y1 + 4.0f * y2 - y3 + t * (3.0f * (y1 - y2) + y3 - y0)));
}

void changeSpeed (const float* in, int n, double speed, std::vector<float>& out)
{
    const int m = std::max (1, (int) std::round (n / speed));
    out.resize ((size_t) m);
    for (int i = 0; i < m; ++i)
        out[(size_t) i] = cubicAt (in, n, i * speed);
}

void pitchShift (const float* in, int n, double semis, std::vector<float>& out)
{
    if (std::abs (semis) < 1e-6 || n < 16) { out.assign (in, in + n); return; }

    const int N = 2048, Ha = 512;
    const double f = std::pow (2.0, semis / 12.0);
    const int Hs = std::max (1, (int) std::round (Ha * f));
    const double realF = (double) Hs / Ha;

    FFT fft (N);
    const auto w = hann (N);
    const int frames = n / Ha + 2;
    const size_t outLen = (size_t) frames * (size_t) Hs + (size_t) N;
    std::vector<float> st (outLen, 0.0f), ws (outLen, 0.0f);
    std::vector<double> prevPh ((size_t) N / 2 + 1, 0.0), sumPh ((size_t) N / 2 + 1, 0.0);
    std::vector<cpx> a ((size_t) N);

    for (int m = 0; m < frames; ++m)
    {
        const int start = m * Ha - N / 2;
        for (int i = 0; i < N; ++i)
        {
            const int idx = start + i;
            const float v = (idx >= 0 && idx < n) ? in[idx] : 0.0f;
            a[(size_t) i] = cpx (v * w[(size_t) i], 0.0f);
        }
        fft.run (a.data(), false);

        for (int k = 0; k <= N / 2; ++k)
        {
            const double mag = std::abs (a[(size_t) k]);
            const double ph = std::arg (a[(size_t) k]);
            const double omega = 2.0 * kPi * k / N;
            if (m == 0)
                sumPh[(size_t) k] = ph;
            else
            {
                double d = ph - prevPh[(size_t) k] - omega * Ha;
                d -= 2.0 * kPi * std::round (d / (2.0 * kPi));
                sumPh[(size_t) k] += (omega + d / Ha) * Hs;
            }
            prevPh[(size_t) k] = ph;
            a[(size_t) k] = std::polar ((float) mag, (float) sumPh[(size_t) k]);
        }
        a[0] = cpx (a[0].real(), 0.0f);
        a[(size_t) N / 2] = cpx (a[(size_t) N / 2].real(), 0.0f);
        for (int k = 1; k < N / 2; ++k) a[(size_t) (N - k)] = std::conj (a[(size_t) k]);
        fft.run (a.data(), true);

        const size_t o = (size_t) m * (size_t) Hs;
        for (int i = 0; i < N; ++i)
        {
            st[o + (size_t) i] += a[(size_t) i].real() * w[(size_t) i];
            ws[o + (size_t) i] += w[(size_t) i] * w[(size_t) i];
        }
    }
    for (size_t i = 0; i < outLen; ++i)
        if (ws[i] > 1e-3f) st[i] /= ws[i];

    // gerilmiş sinyal N/2*realF kadar kaymış başlar
    const double offset = (N / 2) * realF;
    out.resize ((size_t) n);
    for (int i = 0; i < n; ++i)
        out[(size_t) i] = cubicAt (st.data(), (int) outLen, offset + i * realF);
}

std::vector<float> peaks (const juce::AudioBuffer<float>& b, int bins)
{
    std::vector<float> p ((size_t) bins, 0.0f);
    const int n = b.getNumSamples();
    if (n == 0) return p;
    for (int i = 0; i < bins; ++i)
    {
        const int s = (int) ((int64_t) i * n / bins), e = std::max (s + 1, (int) ((int64_t) (i + 1) * n / bins));
        float mx = 0;
        for (int c = 0; c < b.getNumChannels(); ++c)
        {
            const float* d = b.getReadPointer (c);
            for (int k = s; k < e && k < n; k += 4) mx = std::max (mx, std::abs (d[k]));
        }
        p[(size_t) i] = mx;
    }
    const float mx = *std::max_element (p.begin(), p.end());
    if (mx > 0) for (auto& v : p) v /= mx;
    return p;
}
} // namespace ts
