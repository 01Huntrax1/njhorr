#include "NjoFactory.h"
#ifndef NJO_NO_SFDATA
#include "NjoSfData.h"
#include "NjoRecData.h"
#endif
#include "NjoFactoryPresets.h"
#include "NjoAkwfData.h"
#include <cmath>
#include <complex>
#include <functional>

namespace njo
{
    namespace
    {
        using cd = std::complex<double>;
        constexpr int N = 2048, H = N / 2;       // harmonics 1 .. H-1 are used
        constexpr double PEAK = 0.97, PI = 3.14159265358979323846;
        using Vec = std::vector<double>;

        // in-place radix-2 FFT, sign -1 forward / +1 inverse (not normalized)
        void fft (std::vector<cd>& a, int sign)
        {
            const size_t n = a.size();
            for (size_t i = 1, j = 0; i < n; ++i)
            {
                size_t bit = n >> 1;
                for (; j & bit; bit >>= 1) j ^= bit;
                j ^= bit;
                if (i < j) std::swap (a[i], a[j]);
            }
            for (size_t len = 2; len <= n; len <<= 1)
            {
                const double ang = sign * 2.0 * PI / (double) len;
                const cd wl (std::cos (ang), std::sin (ang));
                for (size_t i = 0; i < n; i += len)
                {
                    cd w (1.0, 0.0);
                    for (size_t k = 0; k < len / 2; ++k, w *= wl)
                    {
                        cd u = a[i + k], v = a[i + k + len / 2] * w;
                        a[i + k] = u + v; a[i + k + len / 2] = u - v;
                    }
                }
            }
        }

        Vec normalized (Vec x)
        {
            double m = 0; for (double v : x) m = std::max (m, std::abs (v));
            if (m > 1e-9) for (double& v : x) v = v / m * PEAK;
            return x;
        }

        // one cycle = sum over h of amp[h] * sin (2 pi h n / N + ph[h]); band-limited, normalized
        Vec frame (const Vec& amp, const Vec* ph = nullptr)
        {
            std::vector<cd> c ((size_t) N, cd (0, 0));
            for (int k = 1; k < H; ++k) c[(size_t) k] = std::polar (amp[(size_t) k], ph ? (*ph)[(size_t) k] : 0.0);
            fft (c, +1);
            Vec x ((size_t) N);
            for (int n = 0; n < N; ++n) x[(size_t) n] = c[(size_t) n].imag();
            return normalized (x);
        }

        // spectrum (amplitude / phase) of a one-cycle waveform of any length that is a power of two
        void analyse (const Vec& w, Vec& a, Vec& p)
        {
            std::vector<cd> c (w.size());
            for (size_t i = 0; i < w.size(); ++i) c[i] = cd (w[i], 0.0);
            fft (c, -1);
            a.assign ((size_t) H + 1, 0.0); p.assign ((size_t) H + 1, 0.0);
            for (int k = 1; k < H; ++k)
            {
                a[(size_t) k] = std::abs (c[(size_t) k]) / ((double) w.size() / 2.0);
                p[(size_t) k] = std::arg (c[(size_t) k]) + PI / 2;
            }
        }

        Vec fromWave (const Vec& w) { Vec a, p; analyse (w, a, p); return frame (a, &p); }


        // amplitude recipes (index = harmonic number)
        Vec ampSaw()  { Vec a ((size_t) H + 1, 0.0); for (int k = 1; k < H; ++k) a[(size_t) k] = 1.0 / k; return a; }
        Vec ampSq()   { Vec a ((size_t) H + 1, 0.0); for (int k = 1; k < H; k += 2) a[(size_t) k] = 1.0 / k; return a; }
        Vec ampTri()  { Vec a ((size_t) H + 1, 0.0); for (int k = 1; k < H; k += 2) a[(size_t) k] = 1.0 / ((double) k * k); return a; }
        Vec phTri()   { Vec p ((size_t) H + 1, 0.0); for (int k = 1; k <= H; ++k) p[(size_t) k] = ((k - 1) / 2) % 2 == 0 ? 0.0 : PI; return p; }
        Vec ampSine() { Vec a ((size_t) H + 1, 0.0); a[1] = 1.0; return a; }

        Vec pulse (double w)
        {
            Vec a ((size_t) H + 1, 0.0), p ((size_t) H + 1, 0.0);
            for (int k = 1; k < H; ++k) { a[(size_t) k] = std::sin (PI * k * w) / k; p[(size_t) k] = PI / 2 - PI * k * w; }
            return frame (a, &p);
        }

        std::vector<Vec> morph (const Vec& f0, const Vec& f1, int n)
        {
            std::vector<Vec> out;
            for (int i = 0; i < n; ++i)
            {
                const double t = (double) i / (n - 1);
                Vec x (f0.size());
                for (size_t j = 0; j < x.size(); ++j) x[j] = (1 - t) * f0[j] + t * f1[j];
                out.push_back (normalized (x));
            }
            return out;
        }

        // frames with 1, 2, ... 64 harmonics (the fractional top harmonic fades in)
        std::vector<Vec> grow (const Vec& amp, int n)
        {
            std::vector<Vec> out;
            for (int i = 0; i < n; ++i)
            {
                const double t = (double) i / (n - 1), nh = 1 + t * 63;
                Vec a (amp);
                for (int k = 0; k <= H; ++k) a[(size_t) k] *= std::min (1.0, std::max (0.0, nh - (k - 1)));
                out.push_back (frame (a));
            }
            return out;
        }

        Vec cyc2 (const std::function<double (double, double)>& fn, double k) { Vec x ((size_t) N); for (int n = 0; n < N; ++n) x[(size_t) n] = fn (2 * PI * n / N, k); return x; }
        Vec cyc (double (*fn) (double)) { Vec x ((size_t) N); for (int n = 0; n < N; ++n) x[(size_t) n] = fn (2 * PI * n / N); return x; }

        Vec syncFrame (double r)
        {
            const int M = N * 16;
            Vec x ((size_t) M);
            for (int n = 0; n < M; ++n) { double ph = std::fmod ((double) n / M * r, 1.0); x[(size_t) n] = 2 * ph - 1; }
            return fromWave (x);
        }

        Vec fmFrame (double idx)
        {
            Vec x ((size_t) N);
            for (int n = 0; n < N; ++n) { double t = 2 * PI * n / N; x[(size_t) n] = std::sin (t + idx * std::sin (t)); }
            return fromWave (x);
        }

        Vec resoFrame (double pos)
        {
            const double c = 1 + pos * 40, q = 6.0;
            Vec a = ampSaw();
            for (int k = 0; k <= H; ++k)
            {
                double res = 1 + q * std::exp (-0.5 * std::pow ((k - c) / 1.2, 2.0));
                double env = k < c * 3 + 8 ? 1.0 : std::exp (-(k - c * 3 - 8) / 6.0);
                a[(size_t) k] *= res * env;
            }
            return frame (a);
        }

        Vec vowelAmp (int v)
        {
            static const double F[5][3] = { { 800, 1150, 2900 }, { 400, 1600, 2700 }, { 350, 1700, 2700 }, { 450, 800, 2830 }, { 325, 700, 2530 } };   // A E I O U
            static const double BW[3] = { 80, 90, 120 }, G[3] = { 1.0, 0.6, 0.35 };
            Vec a = ampSaw();
            for (int k = 0; k <= H; ++k)
            {
                double f = k * 130.0, e = 0;
                for (int j = 0; j < 3; ++j) e += G[j] * std::exp (-0.5 * std::pow ((f - F[v][j]) / BW[j], 2.0));
                a[(size_t) k] *= e + 0.02;
            }
            return a;
        }

        void add (std::vector<FactoryTable>& out, const char* name, const std::vector<Vec>& frames)
        {
            FactoryTable t; t.name = name;
            for (auto& f : frames) for (double v : f) t.samples.push_back ((float) v);
            out.push_back (std::move (t));
        }

        bool writeWav (const juce::File& f, const std::vector<float>& s)
        {
            juce::MemoryOutputStream o;
            const int bytes = (int) s.size() * 2;
            auto u32 = [&] (int v) { o.writeInt (v); };
            o.write ("RIFF", 4); u32 (36 + bytes); o.write ("WAVE", 4); o.write ("fmt ", 4); u32 (16);
            o.writeShort (1); o.writeShort (1); u32 (44100); u32 (44100 * 2); o.writeShort (2); o.writeShort (16);
            o.write ("data", 4); u32 (bytes);
            for (float v : s) o.writeShort ((short) juce::jlimit (-32768, 32767, (int) std::lround (v * 32767.0f)));
            return f.replaceWithData (o.getData(), o.getDataSize());
        }
    }

    std::vector<FactoryTable> makeFactoryWavetables()
    {
        std::vector<FactoryTable> out;
        const Vec sine = frame (ampSine()), triP = phTri(), tri = frame (ampTri(), &triP), saw = frame (ampSaw()), sq = frame (ampSq());

        add (out, "Basic Shapes", { sine, tri, saw, sq, pulse (0.25), pulse (0.125),
            fromWave (cyc ([] (double t) { return std::max (std::sin (t), 0.0); })),
            fromWave (cyc ([] (double t) { return std::abs (std::sin (t)); })) });
        add (out, "Sine to Saw",      grow (ampSaw(), 64));
        add (out, "Sine to Square",   grow (ampSq(), 64));
        add (out, "Triangle to Saw",  morph (tri, saw, 64));
        add (out, "Saw to Square",    morph (saw, sq, 64));
        add (out, "Sine to Triangle", morph (sine, tri, 32));

        { std::vector<Vec> f; for (int i = 0; i < 64; ++i) f.push_back (pulse (0.5 - 0.47 * i / 63)); add (out, "PWM", f); }
        { std::vector<Vec> f; for (int i = 0; i < 64; ++i) f.push_back (syncFrame (1 + 7.0 * i / 63)); add (out, "Hard Sync", f); }
        { std::vector<Vec> f; for (int k = 1; k <= 32; ++k) { Vec a ((size_t) H + 1, 0.0); a[(size_t) k] = 1.0; f.push_back (frame (a)); } add (out, "Harmonics", f); }
        {
            Vec a ((size_t) H + 1, 0.0); for (int k = 1; k <= H; k += 2) a[(size_t) k] = 1.0 / std::sqrt ((double) k);
            add (out, "Odd Harmonics", grow (a, 32));   // 32 frames
        }
        { std::vector<Vec> f; for (int i = 0; i < 64; ++i) f.push_back (fmFrame (8.0 * i / 63)); add (out, "FM Sine", f); }
        { std::vector<Vec> f; for (int i = 0; i < 64; ++i) f.push_back (resoFrame ((double) i / 63)); add (out, "Resonant Saw", f); }
        {
            std::vector<Vec> f;
            for (int v = 0; v < 4; ++v)
                for (int i = 0; i < 8; ++i)
                {
                    const double t = i / 8.0; Vec a = vowelAmp (v), b = vowelAmp (v + 1);
                    for (size_t k = 0; k < a.size(); ++k) a[k] = (1 - t) * a[k] + t * b[k];
                    f.push_back (frame (a));
                }
            f.push_back (frame (vowelAmp (4)));
            add (out, "Vowels", f);
        }
        {
            static const int bars[9] = { 1, 2, 3, 4, 6, 8, 10, 12, 16 };
            static const double w[8][9] = { { 1, 0, 0, 0, 0, 0, 0, 0, 0 }, { 1, 1, 0, 0, 0, 0, 0, 0, 0 }, { 1, 1, 1, 0, 0, 0, 0, 0, 0 }, { 1, .8, .6, .8, 0, 0, 0, 0, 0 },
                                            { 1, .8, .6, .8, .5, .4, .3, .2, .2 }, { .8, 1, 1, 1, .8, .6, .5, .4, .3 }, { .5, 1, .3, .8, .2, .6, .1, .4, .1 }, { 0, 1, 0, 1, 0, 1, 0, 1, 0 } };
            std::vector<Vec> f;
            for (auto& row : w) { Vec a ((size_t) H + 1, 0.0); for (int j = 0; j < 9; ++j) a[(size_t) bars[j]] = row[j]; f.push_back (frame (a)); }
            add (out, "Organ", f);
        }
        // ---- set 2 (appended: a start installs only the tables after those the marker counts)
        using Fn = std::function<double (double, double)>;   // (t in 0..2pi, k in 0..1) -> value
        auto sweep = [&] (const char* name, int frames, Fn fn) { std::vector<Vec> f; for (int i = 0; i < frames; ++i) f.push_back (fromWave (cyc2 (fn, (double) i / (frames - 1)))); add (out, name, f); };
        auto sawf = [] (double t) { return 2.0 * (t / (2 * PI) - std::floor (t / (2 * PI))) - 1.0; };
        const Vec pul2 = pulse (0.2);
        add (out, "Triangle to Square", morph (tri, sq, 32));
        add (out, "Sine to Pulse",      morph (sine, pul2, 32));
        sweep ("Saw Stack", 64, [&] (double t, double k) { double a = 0; for (int j = 0; j < 4; ++j) a += sawf (t + j * k * 1.2); return a; });
        { Vec hr = fromWave (cyc ([] (double t) { return std::max (std::sin (t), 0.0) * 2 - 0.6; })); add (out, "Half Wave", morph (sine, hr, 32)); }
        sweep ("Staircase", 32, [&] (double t, double k) { const double n = 2 + 30 * k; return std::floor (sawf (t) * n * 0.5 + 0.5) / (n * 0.5); });
        { std::vector<Vec> f; for (int i = 0; i < 64; ++i) f.push_back (pulse (0.5 * std::pow (0.04, (double) i / 63))); add (out, "Pulse Trail", f); }

        sweep ("Ring Mod",   32, [] (double t, double k) { return std::sin (t) * std::sin (t * (1 + std::round (k * 15))); });
        sweep ("Phase Distortion", 64, [&] (double t, double k) { const double p = t / (2 * PI), a = 0.5 - 0.46 * k; const double q = p < a ? 0.5 * p / a : 0.5 + 0.5 * (p - a) / (1 - a); return std::sin (2 * PI * q); });
        sweep ("Wavefold",   64, [] (double t, double k) { double x = std::sin (t) * (1 + 6 * k); x = std::fmod (x + 1, 4.0); if (x < 0) x += 4.0; return x < 2 ? x - 1 : 3 - x; });
        sweep ("Bit Crush",  32, [] (double t, double k) { const double l = std::max (1.0, std::round (32 * std::pow (0.06, k))); return std::round (std::sin (t) * l) / l; });
        sweep ("FM 2 to 1",  64, [] (double t, double k) { return std::sin (t + 6 * k * std::sin (2 * t)); });
        sweep ("FM 3 to 1",  64, [] (double t, double k) { return std::sin (t + 5 * k * std::sin (3 * t)); });
        sweep ("Feedback FM", 64, [] (double t, double k) { double y = 0; for (int it = 0; it < 24; ++it) y = std::sin (t + 2.6 * k * y); return y; });
        sweep ("AM Sweep",   32, [] (double t, double k) { return std::sin (t) * (1 + std::sin (t * (2 + std::round (k * 10)))) * 0.5; });
        { std::vector<Vec> f; for (int i = 0; i < 32; ++i) { Vec a = ampSaw(); const double c = 1 + 7.0 * i / 31; for (int k = 1; k < H; ++k) a[(size_t) k] *= 0.5 + 0.5 * std::cos (2 * PI * k / c); f.push_back (frame (a)); } add (out, "Comb Saw", f); }

        { std::vector<Vec> f; for (int i = 0; i < 48; ++i) { Vec a = ampSaw(); const double c = 130.0 + 2400.0 * i / 47; for (int k = 0; k <= H; ++k) a[(size_t) k] *= 0.04 + std::exp (-0.5 * std::pow ((k * 110.0 - c) / 260.0, 2.0)) * 1.5; f.push_back (frame (a)); } add (out, "Formant Sweep", f); }
        { Vec a ((size_t) H + 1, 0.0); for (int k = 2; k <= H; k += 2) a[(size_t) k] = 1.0 / k; Vec b = a; b[1] = 1.0; std::vector<Vec> f; for (int i = 0; i < 32; ++i) { Vec c = a; c[1] = 1.0 - (double) i / 31; for (int k = 2; k <= H; k += 2) c[(size_t) k] *= std::min (1.0, (i + 1) / 32.0 * 3); f.push_back (frame (c)); } add (out, "Even Harmonics", f); }
        { std::vector<Vec> f; for (int i = 0; i < 32; ++i) { Vec a ((size_t) H + 1, 0.0); const double pw = 2.2 * i / 31; for (int k = 1; k < H; ++k) a[(size_t) k] = std::pow ((double) k, -pw); f.push_back (frame (a)); } add (out, "Spectral Tilt", f); }
        { std::vector<Vec> f; for (int i = 0; i < 64; ++i) { Vec a = ampSaw(); const double c = 2 + 60.0 * i / 63; for (int k = 0; k <= H; ++k) a[(size_t) k] /= std::sqrt (1 + std::pow (k / c, 8.0)); f.push_back (frame (a)); } add (out, "Filtered Saw", f); }
        { std::vector<Vec> f; static const int P[8] = { 1, 2, 3, 5, 7, 9, 11, 14 }; for (int i = 0; i < 32; ++i) { Vec a ((size_t) H + 1, 0.0); for (int j = 0; j < 8; ++j) a[(size_t) P[j]] = std::exp (-(double) j * (0.1 + 0.5 * (1 - i / 31.0))) * (j % 2 ? 0.8 : 1.0); f.push_back (frame (a)); } add (out, "Bell Partials", f); }
        { std::vector<Vec> f; for (int i = 0; i < 32; ++i) { Vec a ((size_t) H + 1, 0.0); const int sp = 1 + i / 4; for (int k = sp; k < H; k += sp) a[(size_t) k] = 1.0 / std::sqrt ((double) (k / sp)); f.push_back (frame (a)); } add (out, "Harmonic Comb", f); }
        { std::vector<Vec> f; for (int i = 0; i < 48; ++i) { Vec a = ampSq(); const double c = 1 + 40.0 * i / 47; for (int k = 0; k <= H; ++k) a[(size_t) k] /= std::sqrt (1 + std::pow (k / c, 6.0)); f.push_back (frame (a)); } add (out, "Soft Square", f); }
        {
            uint32_t seed = 12345u; auto rnd = [&] { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return (double) (seed & 0xffff) / 65535.0; };
            std::vector<Vec> keys; for (int j = 0; j < 8; ++j) { Vec a ((size_t) H + 1, 0.0); for (int k = 1; k <= 24; ++k) a[(size_t) k] = rnd() * rnd() / std::sqrt ((double) k); keys.push_back (frame (a)); }
            std::vector<Vec> f; for (int j = 0; j < 7; ++j) { auto m = morph (keys[(size_t) j], keys[(size_t) j + 1], 9); f.insert (f.end(), m.begin(), j == 6 ? m.end() : m.end() - 1); } add (out, "Random Spectra", f);
            std::vector<Vec> g; Vec ph ((size_t) H + 1, 0.0); const Vec sa = ampSaw(); for (int i = 0; i < 32; ++i) { for (int k = 1; k < H; ++k) ph[(size_t) k] += (rnd() - 0.5) * 0.9; g.push_back (frame (sa, &ph)); } add (out, "Random Phases", g);
            std::vector<Vec> h; for (int i = 0; i < 16; ++i) { std::vector<double> lv; const int n = 4 + i; for (int j = 0; j < n; ++j) lv.push_back (rnd() * 2 - 1); h.push_back (fromWave (cyc2 ([&] (double t, double) { return lv[(size_t) (std::min (0.9999, t / (2 * PI)) * n)]; }, 0))); } add (out, "Glitch Steps", h);
            std::vector<Vec> nz; for (int i = 0; i < 16; ++i) { Vec a ((size_t) H + 1, 0.0), p ((size_t) H + 1, 0.0); for (int k = 1; k < H; ++k) { a[(size_t) k] = 1.0 / std::pow ((double) k, 0.35); p[(size_t) k] = rnd() * 2 * PI; } nz.push_back (frame (a, &p)); } add (out, "Noise Cycles", nz);
        }
        // ---- set 3: the AKWF collection (CC0), see tools/wavetables/build_akwf.py: cycles of 256 samples (127 harmonics) become frames of 2048 samples
        {
            juce::MemoryInputStream mem (akwf::kBlob, (size_t) akwf::kBlobSize, false);
            juce::GZIPDecompressorInputStream gz (&mem, false, juce::GZIPDecompressorInputStream::gzipFormat);
            juce::MemoryBlock raw; gz.readIntoMemoryBlock (raw);
            const auto* d = static_cast<const int16_t*> (raw.getData()); size_t pos = 0; const size_t total = raw.getSize() / sizeof (int16_t);
            for (int t = 0; t < akwf::kCount; ++t)
            {
                std::vector<Vec> f;
                for (int c = 0; c < akwf::kTables[t].frames && pos + akwf::kCycle <= total; ++c, pos += (size_t) akwf::kCycle)
                {
                    std::vector<cd> sp ((size_t) akwf::kCycle); for (int i = 0; i < akwf::kCycle; ++i) sp[(size_t) i] = cd (d[pos + (size_t) i] / 32000.0, 0.0);
                    fft (sp, -1);
                    Vec a ((size_t) H + 1, 0.0), p ((size_t) H + 1, 0.0);
                    for (int k = 1; k < akwf::kCycle / 2; ++k) { a[(size_t) k] = std::abs (sp[(size_t) k]) / (akwf::kCycle / 2.0); p[(size_t) k] = std::arg (sp[(size_t) k]) + PI / 2; }
                    f.push_back (frame (a, &p));
                }
                if (! f.empty()) add (out, akwf::kTables[t].name, f);
            }
        }
        return out;
    }

    // folder of a factory wavetable inside Wavetables/Factory
    juce::String factoryTableFolder (const juce::String& name)
    {
        for (int t = 0; t < akwf::kCount; ++t) if (name == akwf::kTables[t].name) return akwf::kTables[t].folder;
        for (auto n : { "PWM", "Hard Sync", "FM Sine", "Resonant Saw", "Ring Mod", "Phase Distortion", "Wavefold", "Bit Crush", "FM 2 to 1", "FM 3 to 1", "Feedback FM", "AM Sweep", "Comb Saw" })
            if (name == n) return "Modulated";
        for (auto n : { "Harmonics", "Odd Harmonics", "Organ", "Vowels", "Formant Sweep", "Even Harmonics", "Spectral Tilt", "Filtered Saw", "Bell Partials", "Harmonic Comb", "Soft Square" })
            if (name == n) return "Harmonic";
        for (auto n : { "Random Spectra", "Random Phases", "Glitch Steps", "Noise Cycles" })
            if (name == n) return "Digital";
        return "Basic";
    }

    int installFactoryWavetables (const juce::File& root)
    {
        auto dir = root.getChildFile ("Wavetables").getChildFile ("Factory");
        auto marker = dir.getChildFile (".factory-2"), oldMarker = dir.getChildFile (".factory-1");
        // the marker says how many tables of the list were installed: later versions append tables and install only those (what you deleted stays deleted)
        // (the first version of the marker has no number: it stood for the first 14 tables)
        size_t covered = 0;
        if (marker.existsAsFile())
        {
            const auto first = marker.loadFileAsString().upToFirstOccurrenceOf ("\n", false, false).trim();
            covered = first.containsOnly ("0123456789") && first.isNotEmpty() ? (size_t) first.getIntValue() : 14u;
        }
        auto tables = makeFactoryWavetables();
        if (covered >= tables.size()) return 0;
        if (! dir.createDirectory()) return 0;
        const bool upgrade = oldMarker.existsAsFile() && ! marker.existsAsFile();   // version 1 wrote the files flat into Factory: they move into the folders, deleted ones stay deleted
        int n = 0;
        for (size_t i = covered; i < tables.size(); ++i)
        {
            auto& t = tables[i];
            auto d = dir.getChildFile (factoryTableFolder (t.name));
            auto f = d.getChildFile (t.name + ".wav"), old = dir.getChildFile (t.name + ".wav");
            if (! d.createDirectory() || f.existsAsFile()) continue;
            if (old.existsAsFile()) old.moveFileTo (f);
            else if ((! upgrade || i >= 14) && writeWav (f, t.samples)) ++n;
        }
        root.getChildFile ("Wavetables").getChildFile ("User").createDirectory();   // the place for your own files
        marker.replaceWithText (juce::String ((int) tables.size()) + "\nnumber of factory wavetables installed; delete this file to install them again\n");
        return n;
    }


    // ------------------------------------------------------------------ factory samples: synthesised here (no recordings, no licences), mono 16 bit / 44.1 kHz
    namespace
    {
        constexpr double SR = 44100.0;
        struct Rng { uint32_t s = 2463534242u; double next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (double) s / 2147483648.0 - 1.0; } };

        struct OnePole { double a = 0, z = 0; void lp (double hz) { a = 1.0 - std::exp (-2.0 * PI * hz / SR); } double run (double x) { z += a * (x - z); return z; } };
        struct Reso   // state variable filter: lp / bp / hp
        {
            double f = 0, q = 1, lo = 0, bd = 0;
            void set (double hz, double res) { f = 2.0 * std::sin (PI * std::min (hz, SR * 0.17) / SR);   // above that the filter is not stable
            q = 1.0 / std::max (res, 0.5); }
            void run (double x, double& l, double& b, double& h) { lo += f * bd; h = x - lo - q * bd; bd += f * h; l = lo; b = bd; }
        };

        using Sig = std::vector<float>;
        Sig blank (double sec) { return Sig ((size_t) (sec * SR), 0.0f); }
        double ex (double t, double tau) { return std::exp (-t / tau); }
        double midiHz (double n) { return 440.0 * std::pow (2.0, (n - 69.0) / 12.0); }

        Sig finish (Sig x, double peak = 0.89, double fadeSec = -1.0)
        {
            if (fadeSec < 0) fadeSec = std::min (0.25, std::max (0.006, 0.1 * (double) x.size() / SR));   // a longer fade-out for longer samples: nothing ends with a click
            double m = 0; for (float v : x) m = std::max (m, (double) std::abs (v));
            if (m > 1e-9) for (auto& v : x) v = (float) (v / m * peak);
            const size_t f = std::min (x.size(), (size_t) (fadeSec * SR));
            for (size_t i = 0; i < f; ++i) { const float g = (float) i / (float) f; x[x.size() - 1 - i] *= g * g; }
            return x;
        }

        // kick: sine with a pitch drop; click = noise burst, drive = soft clip
        Sig kick (double f0, double f1, double pitchTau, double ampTau, double drive, double click, double len = 0.9)
        {
            Sig x = blank (len); Rng r; double ph = 0;
            for (size_t i = 0; i < x.size(); ++i)
            {
                const double t = (double) i / SR, f = f1 + (f0 - f1) * ex (t, pitchTau);
                ph += 2.0 * PI * f / SR;
                double v = std::sin (ph) * ex (t, ampTau) + click * r.next() * ex (t, 0.002);
                x[i] = (float) std::tanh (v * drive);
            }
            return finish (x);
        }

        Sig snare (double body, double noiseAmt, double noiseTau, double hp, double len = 0.5)
        {
            Sig x = blank (len); Rng r; Reso f; f.set (hp, 0.9); double ph = 0;
            for (size_t i = 0; i < x.size(); ++i)
            {
                const double t = (double) i / SR; ph += 2.0 * PI * (body + 70.0 * ex (t, 0.02)) / SR;
                double l, b, h; f.run (r.next(), l, b, h);
                x[i] = (float) (0.7 * std::sin (ph) * ex (t, 0.07) + noiseAmt * h * ex (t, noiseTau));
            }
            return finish (x);
        }

        Sig clap (int bursts, double tail, double bpHz)
        {
            Sig x = blank (0.45); Rng r; Reso f; f.set (bpHz, 3.0);
            for (size_t i = 0; i < x.size(); ++i)
            {
                const double t = (double) i / SR; double e = 0;
                for (int k = 0; k < bursts; ++k) { const double tk = t - k * 0.011; if (tk >= 0) e += ex (tk, 0.004); }
                e += ex (std::max (0.0, t - bursts * 0.011), tail) * (t >= bursts * 0.011 ? 1.0 : 0.0);
                double l, b, h; f.run (r.next(), l, b, h);
                x[i] = (float) (b * e);
            }
            return finish (x);
        }

        // hi-hat: six detuned square oscillators (the classic metallic cluster) + noise through a high pass
        Sig hat (double tau, double len, double bright = 1.0)
        {
            static const double F[6] = { 205.3, 304.4, 369.6, 522.7, 540.0, 800.0 };
            Sig x = blank (len); Rng r; Reso f; f.set (7000.0 * bright, 1.0); double ph[6] = {};
            for (size_t i = 0; i < x.size(); ++i)
            {
                const double t = (double) i / SR; double m = 0;
                for (int k = 0; k < 6; ++k) { ph[k] += F[k] * 2.0 / SR; m += (std::fmod (ph[k], 1.0) < 0.5 ? 1.0 : -1.0); }
                double l, b, h; f.run (m * 0.2 + r.next() * 0.5, l, b, h);
                x[i] = (float) (h * ex (t, tau));
            }
            return finish (x);
        }

        Sig tom (double f0)
        {
            Sig x = blank (0.7); Rng r; double ph = 0;
            for (size_t i = 0; i < x.size(); ++i)
            {
                const double t = (double) i / SR; ph += 2.0 * PI * (f0 * (1.0 + 0.6 * ex (t, 0.03))) / SR;
                x[i] = (float) (std::sin (ph) * ex (t, 0.17) + 0.15 * r.next() * ex (t, 0.004));
            }
            return finish (x);
        }

        Sig rim()
        {
            Sig x = blank (0.15); Rng r;
            for (size_t i = 0; i < x.size(); ++i) { const double t = (double) i / SR; x[i] = (float) (0.6 * std::sin (2 * PI * 1750 * t) * ex (t, 0.006) + 0.5 * std::sin (2 * PI * 480 * t) * ex (t, 0.012) + 0.2 * r.next() * ex (t, 0.002)); }
            return finish (x);
        }

        Sig cowbell()
        {
            Sig x = blank (0.6);
            for (size_t i = 0; i < x.size(); ++i) { const double t = (double) i / SR; auto sq = [&] (double f) { return std::fmod (t * f, 1.0) < 0.5 ? 1.0 : -1.0; }; x[i] = (float) ((sq (562) + sq (845)) * 0.5 * (0.35 * ex (t, 0.4) + 0.65 * ex (t, 0.03))); }
            Reso f; f.set (1500, 2.5); for (auto& v : x) { double l, b, h; f.run (v, l, b, h); v = (float) b; }
            return finish (x);
        }

        Sig shaker (double len, double attack)
        {
            Sig x = blank (len); Rng r; Reso f; f.set (6500, 1.2);
            for (size_t i = 0; i < x.size(); ++i) { const double t = (double) i / SR; double l, b, h; f.run (r.next(), l, b, h); x[i] = (float) (b * (t / attack) * ex (t, len * 0.28) * (t < attack ? 1.0 : ex (t - attack, len * 0.22) / ex (0.0, 1.0))); }
            return finish (x);
        }

        Sig crash (double len)
        {
            Sig x = blank (len); Rng r; Reso f; f.set (5500, 0.8);
            static const double F[8] = { 340, 520, 765, 1120, 1670, 2290, 3300, 4100 }; double ph[8] = {};
            for (size_t i = 0; i < x.size(); ++i)
            {
                const double t = (double) i / SR; double m = 0;
                for (int k = 0; k < 8; ++k) { ph[k] += F[k] * 2.0 / SR; m += (std::fmod (ph[k], 1.0) < 0.5 ? 1.0 : -1.0) * 0.12; }
                double l, b, h; f.run (r.next() * 0.6 + m, l, b, h);
                x[i] = (float) (h * (0.55 * ex (t, len * 0.45) + 0.45 * ex (t, 0.05)));
            }
            return finish (x);
        }

        // sine-based bass hit with a few harmonics, optional FM
        Sig bassHit (double hz, double tau, double harm, double fm)
        {
            Sig x = blank (1.2); double ph = 0;
            for (size_t i = 0; i < x.size(); ++i)
            {
                const double t = (double) i / SR; ph += 2.0 * PI * hz / SR;
                const double m = std::sin (ph * 2.0) * fm * ex (t, tau * 0.5);
                x[i] = (float) (std::tanh ((std::sin (ph + m) + harm * std::sin (2 * ph + m)) * 1.4) * ex (t, tau));
            }
            return finish (x);
        }

        // Karplus-Strong string
        Sig pluck (double hz, double damp, double len, double bright)
        {
            const int N = std::max (2, (int) std::lround (SR / hz)); std::vector<double> d ((size_t) N); Rng r; OnePole lp; lp.lp (bright);
            for (auto& v : d) v = lp.run (r.next());
            Sig x = blank (len); double prev = 0; size_t p = 0;
            for (size_t i = 0; i < x.size(); ++i) { const double cur = d[p]; d[p] = damp * 0.5 * (cur + prev); prev = cur; x[i] = (float) cur; p = (p + 1) % (size_t) N; }
            return finish (x);
        }

        // two operator FM voice (bells, electric pianos, kalimba)
        Sig fmVoice (double hz, double ratio, double idx, double idxTau, double ampTau, double len, double fb = 0.0)
        {
            Sig x = blank (len); double pc = 0, pm = 0, last = 0;
            for (size_t i = 0; i < x.size(); ++i)
            {
                const double t = (double) i / SR; pm += 2.0 * PI * hz * ratio / SR; pc += 2.0 * PI * hz / SR;
                const double m = std::sin (pm + fb * last) * idx * ex (t, idxTau); last = m;
                x[i] = (float) (std::sin (pc + m) * ex (t, ampTau) * (1.0 - std::exp (-t / 0.002)));
            }
            return finish (x);
        }

        // detuned saw stack through a resonant low pass with a slow filter movement (pads, strings, brass)
        Sig sawStack (double hz, int voices, double detuneCents, double cutLo, double cutHi, double attack, double len, double res = 0.9)
        {
            Sig x = blank (len); std::vector<double> ph ((size_t) voices), fr ((size_t) voices); Reso f1, f2;
            for (int v = 0; v < voices; ++v) { fr[(size_t) v] = hz * std::pow (2.0, (voices > 1 ? (v / (double) (voices - 1) - 0.5) * detuneCents : 0.0) / 1200.0); ph[(size_t) v] = v * 0.137; }
            for (size_t i = 0; i < x.size(); ++i)
            {
                const double t = (double) i / SR; double m = 0;
                for (int v = 0; v < voices; ++v) { ph[(size_t) v] += fr[(size_t) v] / SR; m += 2.0 * std::fmod (ph[(size_t) v], 1.0) - 1.0; }
                const double cut = cutLo + (cutHi - cutLo) * std::sin (PI * std::min (1.0, t / len)); double l, b, h;
                f1.set (cut, res); f1.run (m / voices, l, b, h); f2.set (cut, res); double l2; f2.run (l, l2, b, h);
                x[i] = (float) (l2 * (1.0 - std::exp (-t / attack)));
            }
            return finish (x);
        }

        // formant "aah / ooh" choir: pulse train through three band passes
        Sig choir (double hz, const double (&F)[3], double len)
        {
            Sig x = blank (len); Reso f[3]; double ph = 0; Rng r;
            static const double G[3] = { 1.0, 0.7, 0.4 };
            for (size_t i = 0; i < x.size(); ++i)
            {
                const double t = (double) i / SR; const double vib = 1.0 + 0.006 * std::sin (2 * PI * 5.2 * t) * std::min (1.0, t * 2);
                ph += hz * vib / SR; const double src = (2.0 * std::fmod (ph, 1.0) - 1.0) * 0.6 + r.next() * 0.05; double o = 0;
                for (int k = 0; k < 3; ++k) { double l, b, h; f[k].set (F[k], 9.0); f[k].run (src, l, b, h); o += b * G[k]; }
                x[i] = (float) (o * (1.0 - std::exp (-t / 0.25)));
            }
            return finish (x);
        }

        Sig noiseSweep (double len, bool up, double q, double fLo, double fHi, bool swell)
        {
            Sig x = blank (len); Rng r; Reso f;
            for (size_t i = 0; i < x.size(); ++i)
            {
                const double t = (double) i / len / SR, u = up ? t : 1.0 - t; double l, b, h;
                f.set (fLo * std::pow (fHi / fLo, u), q); f.run (r.next(), l, b, h);
                x[i] = (float) (b * (swell ? std::pow (u, 1.5) : std::sin (PI * std::min (1.0, t))));
            }
            return finish (x, 0.8);
        }

        Sig laser (double f0, double f1, double len)
        {
            Sig x = blank (len); double ph = 0;
            for (size_t i = 0; i < x.size(); ++i) { const double t = (double) i / SR; ph += 2 * PI * (f1 + (f0 - f1) * ex (t, len * 0.2)) / SR; x[i] = (float) (std::sin (ph + 2.0 * std::sin (ph * 0.5)) * ex (t, len * 0.5)); }
            return finish (x);
        }

        Sig impact()
        {
            Sig x = blank (2.4); Rng r; Reso f; double ph = 0;
            for (size_t i = 0; i < x.size(); ++i)
            {
                const double t = (double) i / SR; ph += 2 * PI * (38.0 + 90.0 * ex (t, 0.06)) / SR; double l, b, h; f.set (400.0 + 6000.0 * ex (t, 0.25), 0.8); f.run (r.next(), l, b, h);
                x[i] = (float) (std::tanh (1.6 * std::sin (ph) * ex (t, 0.9)) * 0.9 + l * ex (t, 0.5) * 0.6);
            }
            return finish (x);
        }

        Sig vinyl (double len)
        {
            Sig x = blank (len); Rng r; Reso f; f.set (2500, 0.7);
            for (size_t i = 0; i < x.size(); ++i) { double l, b, h; f.run (r.next(), l, b, h); const double pop = std::abs (r.next()) > 0.9995 ? r.next() * 1.5 : 0.0; x[i] = (float) (0.04 * h + pop + 0.02 * l * 0.3); }
            return finish (x, 0.7);
        }

        Sig windNoise (double len)
        {
            Sig x = blank (len); Rng r; Reso f; double lfo = 0;
            for (size_t i = 0; i < x.size(); ++i) { const double t = (double) i / SR; lfo = 600.0 + 350.0 * std::sin (2 * PI * 0.31 * t) + 200.0 * std::sin (2 * PI * 0.77 * t + 1.0); double l, b, h; f.set (lfo, 2.2); f.run (r.next(), l, b, h); x[i] = (float) (b * (0.6 + 0.4 * std::sin (2 * PI * 0.23 * t))); }
            return finish (x, 0.8);
        }

        Sig clave (double hz, double tau) { Sig x = blank (0.3); for (size_t i = 0; i < x.size(); ++i) { const double t = (double) i / SR; x[i] = (float) (std::sin (2 * PI * hz * t) * ex (t, tau)); } return finish (x); }

        Sig conga (double hz)
        {
            Sig x = blank (0.6); Rng r; double ph = 0;
            for (size_t i = 0; i < x.size(); ++i) { const double t = (double) i / SR; ph += 2 * PI * hz * (1.0 + 0.25 * ex (t, 0.012)) / SR; x[i] = (float) (std::sin (ph) * ex (t, 0.09) + 0.3 * r.next() * ex (t, 0.003)); }
            return finish (x);
        }

        Sig snap()
        {
            Sig x = blank (0.25); Rng r; Reso f; f.set (1800, 4.0); double ph = 0;
            for (size_t i = 0; i < x.size(); ++i) { const double t = (double) i / SR; ph += 2 * PI * 900 * (1.0 + 0.5 * ex (t, 0.01)) / SR; double l, b, h; f.run (r.next(), l, b, h); x[i] = (float) (b * ex (t, 0.012) + 0.5 * std::sin (ph) * ex (t, 0.02)); }
            return finish (x);
        }

        // coloured noise: 0 white, 1 pink (Paul Kellet), 2 brown
        Sig colourNoise (int type, double len)
        {
            Sig x = blank (len); Rng r; double b0 = 0, b1 = 0, b2 = 0, br = 0;
            for (auto& v : x)
            {
                const double w = r.next();
                if (type == 0) v = (float) w;
                else if (type == 1) { b0 = 0.99765 * b0 + w * 0.0990460; b1 = 0.96300 * b1 + w * 0.2965164; b2 = 0.57000 * b2 + w * 1.0526913; v = (float) (b0 + b1 + b2 + w * 0.1848); }
                else { br = (br + 0.02 * w) / 1.02; v = (float) (br * 3.5); }
            }
            return finish (x, 0.8, 0.05);
        }

        Sig rain (double len)
        {
            Sig x = blank (len); Rng r; Reso f; f.set (5200, 0.8); Reso g; g.set (1400, 0.8);
            for (auto& v : x) { double l, b, h, l2, b2, h2; const double w = r.next(); f.run (w, l, b, h); g.run (w, l2, b2, h2); const double drop = std::abs (r.next()) > 0.9985 ? r.next() * 1.2 : 0.0; v = (float) (0.5 * h + 0.3 * b2 + drop); }
            return finish (x, 0.8, 0.05);
        }

        Sig rumble (double len)
        {
            Sig x = blank (len); Rng r; Reso f; double lfo = 0;
            for (size_t i = 0; i < x.size(); ++i) { const double t = (double) i / SR; lfo = 70.0 + 30.0 * std::sin (2 * PI * 0.4 * t) + 15.0 * std::sin (2 * PI * 1.3 * t); double l, b, h; f.set (lfo, 1.6); f.run (r.next(), l, b, h); x[i] = (float) (l * (0.7 + 0.3 * std::sin (2 * PI * 0.17 * t))); }
            return finish (x, 0.85, 0.2);
        }

        Sig siren (double len)
        {
            Sig x = blank (len); double ph = 0;
            for (size_t i = 0; i < x.size(); ++i) { const double t = (double) i / SR; ph += 2 * PI * (900.0 + 350.0 * std::sin (2 * PI * 1.6 * t)) / SR; x[i] = (float) (std::tanh (2.0 * std::sin (ph)) * std::min (1.0, t * 20.0)); }
            return finish (x, 0.8);
        }

        Sig tapeStop (double len)
        {
            Sig x = blank (len); double ph = 0;
            for (size_t i = 0; i < x.size(); ++i) { const double t = (double) i / SR, u = t / len; ph += 2 * PI * 330.0 * std::pow (1.0 - u, 2.0) / SR; x[i] = (float) ((2.0 * std::fmod (ph / (2 * PI), 1.0) - 1.0) * 0.6 + 0.4 * std::sin (ph)); }
            return finish (x, 0.85, 0.05);
        }

        Sig glitch (double len)
        {
            Sig x = blank (len); Rng r; size_t pos = 0;
            while (pos < x.size())
            {
                const size_t seg = (size_t) (SR * (0.01 + 0.04 * std::abs (r.next()))), reps = 1 + (size_t) (3 * std::abs (r.next())); Sig b (seg);
                const double hz = 200.0 + 3000.0 * std::abs (r.next()); const bool noisy = r.next() > 0.3;
                for (size_t i = 0; i < seg; ++i) b[i] = (float) ((noisy ? r.next() : std::sin (2 * PI * hz * (double) i / SR)) * (1.0 - (double) i / (double) seg));
                for (size_t k = 0; k < reps && pos < x.size(); ++k) for (size_t i = 0; i < seg && pos < x.size(); ++i) x[pos++] = b[i];
                pos += (size_t) (SR * 0.02 * std::abs (r.next()));
            }
            return finish (x, 0.85, 0.02);
        }
    }

    std::vector<FactorySample> makeFactorySamples()
    {
        std::vector<FactorySample> o;
        auto add = [&] (const char* folder, const char* name, Sig s) { o.push_back ({ folder, name, std::move (s) }); };
        const double C3 = midiHz (48), C4 = midiHz (60);
        static const double AH[3] = { 800, 1150, 2900 }, OO[3] = { 325, 700, 2530 }, EE[3] = { 400, 1600, 2700 };

        add ("Drums/Kick", "808 Kick",    kick (150, 44, 0.035, 0.45, 1.3, 0.0, 1.2));
        add ("Drums/Kick", "Punch Kick",  kick (220, 52, 0.02, 0.22, 2.2, 0.35, 0.5));
        add ("Drums/Kick", "Deep Kick",   kick (110, 38, 0.06, 0.55, 1.1, 0.0, 1.4));
        add ("Drums/Kick", "Click Kick",  kick (300, 58, 0.012, 0.16, 2.8, 0.8, 0.4));
        add ("Drums/Snare", "Tight Snare", snare (190, 0.7, 0.07, 1800));
        add ("Drums/Snare", "Fat Snare",   snare (150, 0.9, 0.16, 1200, 0.7));
        add ("Drums/Snare", "Snap Snare",  snare (250, 0.8, 0.045, 3000, 0.3));
        add ("Drums/Clap", "Clap 909",  clap (4, 0.12, 1250));
        add ("Drums/Clap", "Clap Room", clap (6, 0.22, 900));
        add ("Drums/Hat", "Closed Hat", hat (0.03, 0.2));
        add ("Drums/Hat", "Open Hat",   hat (0.22, 0.9));
        add ("Drums/Hat", "Pedal Hat",  hat (0.07, 0.35, 0.8));
        add ("Drums/Hat", "Bright Hat", hat (0.045, 0.3, 1.2));
        add ("Drums/Tom", "Tom Low",  tom (82));
        add ("Drums/Tom", "Tom Mid",  tom (120));
        add ("Drums/Tom", "Tom High", tom (175));
        add ("Drums/Percussion", "Rimshot",  rim());
        add ("Drums/Percussion", "Cowbell",  cowbell());
        add ("Drums/Percussion", "Shaker",   shaker (0.28, 0.02));
        add ("Drums/Percussion", "Tambourine", shaker (0.5, 0.004));
        add ("Drums/Percussion", "Crash",    crash (2.2));
        add ("Bass", "Sub Hit",   bassHit (C3 / 2, 0.8, 0.0, 0.0));
        add ("Bass", "Round Bass", bassHit (C3, 0.5, 0.5, 0.0));
        add ("Bass", "FM Bass",   bassHit (C3, 0.35, 0.3, 2.5));
        add ("Bass", "Reese Bass", sawStack (C3, 3, 40, 300, 1400, 0.01, 1.6, 1.4));
        add ("Tonal", "Pluck C4",     pluck (C4, 0.996, 2.0, 7000));
        add ("Tonal", "Harp C4",      pluck (C4, 0.9985, 3.0, 4500));
        add ("Tonal", "Bell C4",      fmVoice (C4, 3.5, 3.0, 1.2, 1.6, 2.6));
        add ("Tonal", "Glass C5",     fmVoice (C4 * 2, 5.04, 1.6, 0.8, 1.1, 2.0));
        add ("Tonal", "Marimba C4",   fmVoice (C4, 4.0, 1.4, 0.06, 0.45, 1.2));
        add ("Tonal", "Kalimba C5",   fmVoice (C4 * 2, 5.4, 1.1, 0.04, 0.7, 1.6));
        add ("Tonal", "Electric Piano C4", fmVoice (C4, 1.0, 1.8, 0.55, 1.5, 2.4, 0.2));
        add ("Tonal", "Organ C4",     fmVoice (C4, 2.0, 0.6, 100.0, 100.0, 2.0));
        add ("Pads", "Saw Pad C3",    sawStack (C3, 5, 24, 500, 3000, 0.5, 3.5));
        add ("Pads", "Warm Strings C3", sawStack (C3, 7, 30, 700, 2400, 0.35, 3.0, 0.7));
        add ("Pads", "Brass Stab C3", sawStack (C3, 3, 10, 400, 4200, 0.03, 1.1, 0.9));
        add ("Pads", "Choir Ah C3",   choir (C3, AH, 3.5));
        add ("Pads", "Choir Oo C3",   choir (C3, OO, 3.5));
        add ("Pads", "Choir Ee C3",   choir (C3, EE, 3.5));
        add ("FX", "Riser",       noiseSweep (3.0, true, 2.5, 200, 9000, true));
        add ("FX", "Downlifter",  noiseSweep (3.0, false, 2.5, 200, 9000, false));
        add ("FX", "Sweep",       noiseSweep (2.0, true, 6.0, 300, 6000, false));
        add ("FX", "Impact",      impact());
        add ("FX", "Laser",       laser (4200, 300, 0.5));
        add ("FX", "Zap",         laser (2600, 120, 0.25));
        add ("FX", "Wind",        windNoise (6.0));
        add ("FX", "Vinyl Crackle", vinyl (5.0));
        const size_t firstSet = o.size();   // 47: the first set; later sets are appended
        (void) firstSet;

        // ---- second set (appended: installations that have the first 47 get these on the next start)
        add ("Drums/Kick", "Boom Kick",  kick (90, 35, 0.08, 0.7, 1.0, 0.0, 1.8));
        add ("Drums/Kick", "Tight Kick", kick (260, 60, 0.015, 0.12, 1.8, 0.2, 0.3));
        add ("Drums/Kick", "Dist Kick",  kick (180, 50, 0.03, 0.3, 4.0, 0.4, 0.6));
        add ("Drums/Snare", "Rim Snare",   snare (220, 0.5, 0.05, 2500, 0.35));
        add ("Drums/Snare", "Brush Snare", snare (180, 0.5, 0.2, 900, 0.6));
        add ("Drums/Snare", "Gated Snare", snare (170, 0.9, 0.1, 1500, 0.25));
        add ("Drums/Snare", "Lo-Fi Snare", snare (140, 0.6, 0.09, 600, 0.4));
        add ("Drums/Clap", "Clap Tight", clap (3, 0.06, 1600));
        add ("Drums/Clap", "Clap Big",   clap (8, 0.3, 800));
        add ("Drums/Hat", "Hat Short",     hat (0.015, 0.12));
        add ("Drums/Hat", "Hat Sizzle",    hat (0.35, 1.4, 1.1));
        add ("Drums/Hat", "Hat Dark",      hat (0.04, 0.25, 0.6));
        add ("Drums/Hat", "Hat Dark Open", hat (0.2, 0.8, 0.6));
        add ("Drums/Tom", "Tom Floor",   tom (65));
        add ("Drums/Tom", "Tom Rack",    tom (140));
        add ("Drums/Tom", "Tom Electro", tom (200));
        add ("Drums/Percussion", "Clave",     clave (2500, 0.03));
        add ("Drums/Percussion", "Woodblock", clave (1100, 0.05));
        add ("Drums/Percussion", "Conga Low",  conga (190));
        add ("Drums/Percussion", "Conga High", conga (300));
        add ("Drums/Percussion", "Bongo",      conga (450));
        add ("Drums/Percussion", "Triangle",   fmVoice (3100, 2.76, 0.6, 1.0, 1.4, 2.0));
        add ("Drums/Percussion", "Finger Snap", snap());
        add ("Drums/Percussion", "Ride",       crash (1.3));
        add ("Bass", "Long Sub",    bassHit (C3 / 2, 1.4, 0.0, 0.0));
        add ("Bass", "808 Bass C2", bassHit (midiHz (36), 1.0, 0.15, 0.0));
        add ("Bass", "Slap Bass",   bassHit (C3, 0.2, 0.6, 4.0));
        add ("Bass", "Pluck Bass",  pluck (C3, 0.994, 1.0, 2500));
        add ("Bass", "Acid Pluck",  sawStack (C3, 1, 0, 200, 2500, 0.002, 0.6, 2.2));
        add ("Tonal", "Pluck C3",   pluck (C3, 0.996, 2.5, 6000));
        add ("Tonal", "Pluck C5",   pluck (C4 * 2, 0.995, 1.5, 8000));
        add ("Tonal", "Harp C5",    pluck (C4 * 2, 0.998, 2.5, 5000));
        add ("Tonal", "Guitar Pluck E2", pluck (82.41, 0.998, 3.0, 3500));
        add ("Tonal", "Bell C3",    fmVoice (C3, 3.5, 3.0, 1.2, 1.8, 3.0));
        add ("Tonal", "Bell C5",    fmVoice (C4 * 2, 3.5, 2.5, 1.0, 1.2, 2.2));
        add ("Tonal", "Church Bell C3", fmVoice (C3, 1.41, 2.5, 2.0, 3.0, 5.0));
        add ("Tonal", "Vibraphone C4",  fmVoice (C4, 4.0, 0.8, 1.5, 3.0, 4.0));
        add ("Tonal", "Music Box C5",   fmVoice (C4 * 2, 3.0, 0.5, 0.3, 1.2, 2.2));
        add ("Tonal", "Xylophone C5",   fmVoice (C4 * 2, 3.9, 1.0, 0.03, 0.3, 0.8));
        add ("Tonal", "EP Tine C3",     fmVoice (C3, 1.0, 2.2, 0.6, 1.8, 3.0, 0.25));
        add ("Tonal", "EP Soft C4",     fmVoice (C4, 1.0, 0.8, 0.8, 1.6, 2.4));
        add ("Tonal", "Clav C4",        fmVoice (C4, 1.0, 3.0, 0.08, 0.6, 1.2, 0.5));
        add ("Tonal", "Organ Drawbar C3", fmVoice (C3, 1.5, 0.9, 100.0, 100.0, 2.0));
        add ("Tonal", "Synth Pluck C4", sawStack (C4, 2, 10, 300, 5000, 0.001, 0.8));
        add ("Tonal", "Saw Lead C4",    sawStack (C4, 3, 12, 2500, 2500, 0.01, 1.5, 0.7));
        add ("Pads", "Soft Pad C4",   sawStack (C4, 6, 18, 800, 1800, 0.6, 3.5, 0.6));
        add ("Pads", "Dark Pad C2",   sawStack (midiHz (36), 5, 20, 250, 900, 0.8, 4.0, 0.8));
        add ("Pads", "Bright Pad C4", sawStack (C4, 7, 28, 1500, 5000, 0.4, 3.0));
        add ("Pads", "Super Saw C3",  sawStack (C3, 9, 60, 1500, 6000, 0.02, 2.0, 0.6));
        add ("Pads", "Choir Ah C4",   choir (C4, AH, 3.5));
        add ("Pads", "Choir Oo C4",   choir (C4, OO, 3.5));
        add ("Pads", "Male Choir Ah C2", choir (midiHz (36), AH, 4.0));
        add ("FX/Noise", "White Noise", colourNoise (0, 3.0));
        add ("FX/Noise", "Pink Noise",  colourNoise (1, 3.0));
        add ("FX/Noise", "Brown Noise", colourNoise (2, 3.0));
        add ("FX/Noise", "Rain",        rain (6.0));
        add ("FX/Noise", "Rumble",      rumble (5.0));
        add ("FX", "Riser Short",  noiseSweep (1.0, true, 2.5, 300, 8000, true));
        add ("FX", "Riser Long",   noiseSweep (6.0, true, 3.0, 150, 9000, true));
        add ("FX", "Downlifter Short", noiseSweep (1.2, false, 2.5, 300, 8000, false));
        add ("FX", "Sweep Down",   noiseSweep (2.0, false, 6.0, 300, 6000, false));
        add ("FX", "Sweep Narrow", noiseSweep (2.5, true, 12.0, 200, 7000, false));
        add ("FX", "Whoosh",       noiseSweep (1.2, true, 1.5, 400, 8000, false));
        add ("FX", "Boom",         bassHit (45.0, 1.8, 0.3, 0.0));
        add ("FX", "Laser Down",   laser (6000, 500, 0.8));
        add ("FX", "Siren",        siren (3.0));
        add ("FX", "Tape Stop",    tapeStop (1.5));
        add ("FX", "Glitch",       glitch (1.5));
        return o;
    }

    int installFactorySamples (const juce::File& root)
    {
        auto dir = root.getChildFile ("Samples").getChildFile ("Factory");
        auto marker = dir.getChildFile (".factory-2"), oldMarker = dir.getChildFile (".factory-1");
        // the marker says how many samples of the list were installed: later versions append samples and install only those (what you deleted stays deleted)
        size_t covered = marker.existsAsFile() ? (size_t) marker.loadFileAsString().upToFirstOccurrenceOf ("\n", false, false).getIntValue() : (oldMarker.existsAsFile() ? 47u : 0u);
        auto all = makeFactorySamples();
        if (covered >= all.size()) return 0;
        if (! dir.createDirectory()) return 0;
        int n = 0;
        for (size_t i = covered; i < all.size(); ++i)
        {
            auto d = dir.getChildFile (all[i].folder);
            auto f = d.getChildFile (all[i].name + ".wav");
            if (d.createDirectory() && ! f.existsAsFile() && writeWav (f, all[i].samples)) ++n;
        }
        root.getChildFile ("Samples").getChildFile ("User").createDirectory();   // the place for your own files
        marker.replaceWithText (juce::String ((int) all.size()) + "\nnumber of factory samples installed; delete this file to install them again\n");
        return n;
    }

    int installFactoryPresets (const juce::File& root)
    {
        auto dir = root.getChildFile ("Presets").getChildFile ("Factory");
        auto marker = dir.getChildFile (".factory-1");
        const int total = (int) std::size (kFactoryPresets);
        // the marker holds the number of list entries that were installed; the first version wrote no number (= the first 13 presets)
        const int covered = marker.existsAsFile() ? (marker.loadFileAsString().trim().getIntValue() > 0 ? marker.loadFileAsString().upToFirstOccurrenceOf ("\n", false, false).getIntValue() : 13) : 0;
        if (covered >= total || ! dir.createDirectory()) return 0;
        int n = 0;
        for (int i = covered; i < total; ++i)
        {
            auto& p = kFactoryPresets[i];
            auto d = dir.getChildFile (p.folder);
            auto f = d.getChildFile (juce::String (p.name) + ".njopreset");
            if (d.createDirectory() && ! f.existsAsFile() && f.replaceWithText (p.json)) ++n;
        }
        marker.replaceWithText (juce::String (total) + "\nnumber of factory presets installed; delete this file to install them again\n");
        return n;
    }

    int installFactorySoundFonts (const juce::File& root)
    {
#ifdef NJO_NO_SFDATA
        (void) root; return 0;
#else
        auto dir = root.getChildFile ("SoundFonts").getChildFile ("Factory");
        auto marker = dir.getChildFile (".factory-1");
        const int total = sfdata::kFontCount;
        const int covered = marker.existsAsFile() ? marker.loadFileAsString().upToFirstOccurrenceOf ("\n", false, false).getIntValue() : 0;
        if (covered >= total || ! dir.createDirectory()) return 0;
        int n = 0;
        for (int i = covered; i < total; ++i)
        {
            auto& f = sfdata::kFonts[i];
            auto d = dir.getChildFile (f.folder);
            auto file = d.getChildFile (juce::String (f.name) + ".sf2");
            if (d.createDirectory() && ! file.existsAsFile() && file.replaceWithData (f.data, f.size)) ++n;
        }
        root.getChildFile ("SoundFonts").getChildFile ("User").createDirectory();
        dir.getChildFile ("GeneralUser-GS-License.txt").replaceWithText ("The factory SoundFonts are single presets cut from GeneralUser GS by S. Christian Collins (https://www.schristiancollins.com/generaluser).\nSee licenses/GeneralUser-GS.txt in the source repository for the licence.\n");
        marker.replaceWithText (juce::String (total) + "\nnumber of factory SoundFonts installed; delete this file to install them again\n");
        return n;
#endif
    }

    int installFactoryRecordings (const juce::File& root)
    {
#ifdef NJO_NO_SFDATA
        (void) root; return 0;
#else
        auto dir = root.getChildFile ("Samples").getChildFile ("Factory").getChildFile ("Recorded");
        auto marker = dir.getChildFile (".factory-1");
        const int total = recdata::kRecCount;
        const int covered = marker.existsAsFile() ? marker.loadFileAsString().upToFirstOccurrenceOf ("\n", false, false).getIntValue() : 0;
        if (covered >= total || ! dir.createDirectory()) return 0;
        int n = 0;
        for (int i = covered; i < total; ++i)
        {
            auto& r = recdata::kRecs[i];
            auto d = dir.getChildFile (r.folder);
            auto file = d.getChildFile (juce::String (r.name) + ".wav");
            if (d.createDirectory() && ! file.existsAsFile() && file.replaceWithData (r.data, r.size)) ++n;
        }
        dir.getChildFile ("README.txt").replaceWithText ("CC0 / public domain one shots selected from the stargate-sample-pack (https://github.com/stargatedaw/stargate-sample-pack):\nFugue State Audio, Karoryfer Samples, Versilian Studios (VCSL, VSCO-2-CE), microlag, freesound.org CC0 uploads and Stargate DAW.\nTrimmed, converted to mono 16 bit 44.1 kHz and normalised.\n");
        marker.replaceWithText (juce::String (total) + "\nnumber of recorded factory samples installed; delete this file to install them again\n");
        return n;
#endif
    }
}
