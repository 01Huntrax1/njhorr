#include "NjoFactory.h"
#include "NjoFactoryPresets.h"
#include <cmath>
#include <complex>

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
        return out;
    }

    // folder of a factory wavetable inside Wavetables/Factory
    juce::String factoryTableFolder (const juce::String& name)
    {
        if (name == "PWM" || name == "Hard Sync" || name == "FM Sine" || name == "Resonant Saw") return "Modulated";
        if (name == "Harmonics" || name == "Odd Harmonics" || name == "Organ" || name == "Vowels") return "Harmonic";
        return "Basic";
    }

    int installFactoryWavetables (const juce::File& root)
    {
        auto dir = root.getChildFile ("Wavetables").getChildFile ("Factory");
        auto marker = dir.getChildFile (".factory-2"), oldMarker = dir.getChildFile (".factory-1");
        if (marker.existsAsFile()) return 0;
        if (! dir.createDirectory()) return 0;
        const bool upgrade = oldMarker.existsAsFile();   // version 1 wrote the files flat into Factory: they move into the folders, deleted ones stay deleted
        int n = 0;
        for (auto& t : makeFactoryWavetables())
        {
            auto d = dir.getChildFile (factoryTableFolder (t.name));
            auto f = d.getChildFile (t.name + ".wav"), old = dir.getChildFile (t.name + ".wav");
            if (! d.createDirectory() || f.existsAsFile()) continue;
            if (old.existsAsFile()) old.moveFileTo (f);
            else if (! upgrade && writeWav (f, t.samples)) ++n;
        }
        root.getChildFile ("Wavetables").getChildFile ("User").createDirectory();   // the place for your own files
        marker.replaceWithText ("factory wavetables installed; delete this file to install them again\n");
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
        return o;
    }

    int installFactorySamples (const juce::File& root)
    {
        auto dir = root.getChildFile ("Samples").getChildFile ("Factory");
        auto marker = dir.getChildFile (".factory-1");
        if (marker.existsAsFile()) return 0;
        if (! dir.createDirectory()) return 0;
        int n = 0;
        for (auto& s : makeFactorySamples())
        {
            auto d = dir.getChildFile (s.folder);
            auto f = d.getChildFile (s.name + ".wav");
            if (d.createDirectory() && ! f.existsAsFile() && writeWav (f, s.samples)) ++n;
        }
        root.getChildFile ("Samples").getChildFile ("User").createDirectory();   // the place for your own files
        marker.replaceWithText ("factory samples installed; delete this file to install them again\n");
        return n;
    }

    int installFactoryPresets (const juce::File& root)
    {
        auto dir = root.getChildFile ("Presets").getChildFile ("Factory");
        auto marker = dir.getChildFile (".factory-1");
        if (marker.existsAsFile()) return 0;
        if (! dir.createDirectory()) return 0;
        int n = 0;
        for (auto& p : kFactoryPresets)
        {
            auto d = dir.getChildFile (p.folder);
            auto f = d.getChildFile (juce::String (p.name) + ".njopreset");
            if (d.createDirectory() && ! f.existsAsFile() && f.replaceWithText (p.json)) ++n;
        }
        marker.replaceWithText ("factory presets installed; delete this file to install them again\n");
        return n;
    }
}
