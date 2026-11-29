// Sample / wavetable memory: decoding (JUCE formats + AU + headerless 16 bit dumps), persistence in the instance's stored state
// (keys njo.mem.osc{o}.{wt|sm} = { name, total, pcm16 (base64 LE int16) }) and streaming into the DSP banks in 256 sample chunks.
#include "NjoMemory.h"
#include "NjoFilterTableSpectrum.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include "NjoSf2.h"
#include <cmath>

namespace njo
{
    namespace
    {
        constexpr double kRate = 48000.0;          // the memories are kept at this rate (the web UI used the AudioContext rate)
        constexpr int kChunksPerTick = 6, kTickMs = 6, kStaggerMs = 150;

        constexpr int kTblFl = 512, kTblMaxFr = 64;   // Wavefilter / Wavedistortion tables: 512 points per frame, up to 64 frames
        bool isTable (SoundMemory::Kind k) { return k == SoundMemory::FilterTable || k == SoundMemory::ShaperTable || k == SoundMemory::EqTable || k == SoundMemory::FtTable; }
        juce::String keyFor (SoundMemory::Kind k, int o)
        {
            static const char* ext[] = { ".wt", ".sm", ".ft", ".sh", ".ir", ".me", ".eq", ".sf", ".et", ".fx" };
            return "njo.mem.osc" + juce::String (o) + ext[(int) k];
        }
        const char* endpointFor (SoundMemory::Kind k) { return k == SoundMemory::SoundFont ? "sfBankLoad" : k == SoundMemory::EqBands ? "eqLoad" : k == SoundMemory::ModeEdit ? "modLoad" : k == SoundMemory::ImpulseResponse ? "irLoad" : isTable (k) ? "tblLoad" : k == SoundMemory::Wavetable ? "wtBankLoad" : "smpBankLoad"; }
        constexpr int kMaxIdx = 48;                  // slots per kind: 6 oscillators, 3 FX racks, 18 resonator mode sets (slot * 3 + set), 48 FX slots (Parametric EQ bands)
        constexpr float kModeScale = 8.0f;           // mode edit multipliers run 0..8, stored as pcm16 of value / 8
        int bankFor (SoundMemory::Kind k, int o) { return k == SoundMemory::ShaperTable ? OSC_N + o : k == SoundMemory::EqTable ? 2 * OSC_N + o : k == SoundMemory::FtTable ? 6 * OSC_N + o : o; }

        // a wavetable file cut into frames (4096 / 2048 samples; shorter files are one frame), every frame reduced to 512 points
        std::vector<float> tableFromMono (const std::vector<float>& mono)
        {
            const int n = (int) mono.size();
            const int fl = n % 4096 == 0 ? 4096 : (n >= 2048 ? 2048 : n);
            const int nF = juce::jmax (1, n / fl), take = juce::jmin (nF, kTblMaxFr);
            std::vector<float> out ((size_t) (take * kTblFl));
            for (int t = 0; t < take; ++t)
            {
                int f = take == 1 ? 0 : (int) std::lround ((double) t * (nF - 1) / (take - 1));
                const int b = f * fl;
                for (int i = 0; i < kTblFl; ++i)
                {
                    double x = (double) i * (fl - 1) / (kTblFl - 1);
                    int i0 = (int) x, i1 = juce::jmin (i0 + 1, fl - 1); float xf = (float) (x - i0);
                    out[(size_t) (t * kTblFl + i)] = mono[(size_t) (b + i0)] + (mono[(size_t) (b + i1)] - mono[(size_t) (b + i0)]) * xf;
                }
            }
            return out;
        }

        juce::var encodeMem (const SoundMemory::Slot& s, float scale = 1.0f, bool f32 = false)
        {
            if (f32)     // the SoundFont bank keeps exact integers (zone table) next to audio: stored as float32
            {
                juce::MemoryBlock mb (s.data.size() * 4);
                auto* p = (juce::uint8*) mb.getData();
                for (size_t i = 0; i < s.data.size(); ++i) { juce::uint32 u; std::memcpy (&u, &s.data[i], 4); for (int b = 0; b < 4; ++b) p[i * 4 + (size_t) b] = (juce::uint8) ((u >> (8 * b)) & 255); }
                auto* o = new juce::DynamicObject();
                o->setProperty ("name", s.name); o->setProperty ("total", (int) s.data.size());
                o->setProperty ("f32", juce::Base64::toBase64 (mb.getData(), mb.getSize()));
                o->setProperty ("src", s.srcPath); o->setProperty ("preset", s.preset);
                if (s.libId.isNotEmpty()) o->setProperty ("lib", s.libId);
                return juce::var (o);
            }
            juce::MemoryBlock mb (s.data.size() * 2);
            auto* p = (juce::uint8*) mb.getData();
            for (size_t i = 0; i < s.data.size(); ++i)
            {
                int v = juce::roundToInt (juce::jlimit (-1.0f, 1.0f, s.data[i] / scale) * 32767.0f);
                p[i * 2] = (juce::uint8) (v & 255); p[i * 2 + 1] = (juce::uint8) ((v >> 8) & 255);
            }
            auto* o = new juce::DynamicObject();
            o->setProperty ("name", s.name);
            o->setProperty ("total", (int) s.data.size());
            o->setProperty ("pcm16", juce::Base64::toBase64 (mb.getData(), mb.getSize()));
            if (! s.dataR.empty() && s.dataR.size() == s.data.size())    // stereo sample: the right channel next to the left one
            {
                juce::MemoryBlock mr (s.dataR.size() * 2);
                auto* q = (juce::uint8*) mr.getData();
                for (size_t i = 0; i < s.dataR.size(); ++i)
                {
                    int v = juce::roundToInt (juce::jlimit (-1.0f, 1.0f, s.dataR[i]) * 32767.0f);
                    q[i * 2] = (juce::uint8) (v & 255); q[i * 2 + 1] = (juce::uint8) ((v >> 8) & 255);
                }
                o->setProperty ("pcm16R", juce::Base64::toBase64 (mr.getData(), mr.getSize()));
            }
            if (s.libId.isNotEmpty()) o->setProperty ("lib", s.libId);
            return juce::var (o);
        }

        bool decodeMem (const juce::var& v, const juce::String& fallbackName, SoundMemory::Slot& out, float scale = 1.0f)
        {
            if (! v.isObject()) return false;
            if (v.hasProperty ("f32"))
            {
                juce::MemoryOutputStream mo;
                if (! juce::Base64::convertFromBase64 (mo, v.getProperty ("f32", {}).toString())) return false;
                int n = juce::jmin ((int) v.getProperty ("total", 0), (int) (mo.getDataSize() >> 2));
                if (n <= 0) return false;
                auto* p = (const juce::uint8*) mo.getData();
                out.data.resize ((size_t) n);
                for (int i = 0; i < n; ++i) { juce::uint32 u = 0; for (int b = 0; b < 4; ++b) u |= (juce::uint32) p[i * 4 + b] << (8 * b); std::memcpy (&out.data[(size_t) i], &u, 4); }
                out.name = v.getProperty ("name", {}).toString().isNotEmpty() ? v.getProperty ("name", {}).toString() : fallbackName;
                out.libId = v.getProperty ("lib", {}).toString(); out.srcPath = v.getProperty ("src", {}).toString(); out.preset = (int) v.getProperty ("preset", 0);
                return true;
            }
            auto pcm = v.getProperty ("pcm16", {}).toString();
            int total = (int) v.getProperty ("total", 0);
            if (pcm.isEmpty() || total <= 0) return false;
            juce::MemoryOutputStream mo;
            if (! juce::Base64::convertFromBase64 (mo, pcm)) return false;
            int n = juce::jmin (total, (int) (mo.getDataSize() >> 1));
            if (n <= 0) return false;
            auto* p = (const juce::uint8*) mo.getData();
            out.data.resize ((size_t) n);
            for (int i = 0; i < n; ++i)
            {
                int s = p[i * 2] | (p[i * 2 + 1] << 8);
                if (s & 0x8000) s -= 0x10000;
                out.data[(size_t) i] = (float) s / 32767.0f * scale;
            }
            out.dataR.clear();
            if (v.hasProperty ("pcm16R"))
            {
                juce::MemoryOutputStream mr;
                if (juce::Base64::convertFromBase64 (mr, v.getProperty ("pcm16R", {}).toString()) && (int) (mr.getDataSize() >> 1) >= n)
                {
                    auto* q = (const juce::uint8*) mr.getData();
                    out.dataR.resize ((size_t) n);
                    for (int i = 0; i < n; ++i) { int sv = q[i * 2] | (q[i * 2 + 1] << 8); if (sv & 0x8000) sv -= 0x10000; out.dataR[(size_t) i] = (float) sv / 32767.0f; }
                }
            }
            auto nm = v.getProperty ("name", {}).toString();
            out.name = nm.isNotEmpty() ? nm : fallbackName;
            out.libId = v.getProperty ("lib", {}).toString();
            return true;
        }

        // Sun / NeXT .au (PCM 8 / 16 / 24 / 32, float, mu-law)
        bool decodeAu (const juce::MemoryBlock& mb, std::vector<std::vector<float>>& ch, double& rate, int maxFrames)
        {
            auto* d = (const juce::uint8*) mb.getData(); size_t n = mb.getSize();
            if (n < 24 || d[0] != '.' || d[1] != 's' || d[2] != 'n' || d[3] != 'd') return false;
            auto be32 = [&] (size_t o) { return (juce::uint32) d[o] << 24 | (juce::uint32) d[o + 1] << 16 | (juce::uint32) d[o + 2] << 8 | d[o + 3]; };
            size_t off = be32 (4); juce::uint32 size = be32 (8), enc = be32 (12); rate = be32 (16); int nch = (int) be32 (20);
            if (nch < 1 || nch > 16 || off > n) return false;
            size_t len = (size == 0xffffffffu) ? n - off : juce::jmin ((size_t) size, n - off);
            int bps = enc == 1 ? 1 : enc == 2 ? 1 : enc == 3 ? 2 : enc == 4 ? 3 : enc == 5 ? 4 : enc == 6 ? 4 : enc == 7 ? 8 : 0;
            if (bps == 0) return false;
            size_t frames = juce::jmin (len / (size_t) (bps * nch), (size_t) maxFrames);
            ch.assign ((size_t) nch, std::vector<float> (frames));
            for (size_t f = 0; f < frames; ++f)
                for (int c = 0; c < nch; ++c)
                {
                    const juce::uint8* p = d + off + (f * (size_t) nch + (size_t) c) * (size_t) bps; float v = 0;
                    switch (enc)
                    {
                        case 1: { int u = ~p[0] & 0xff; int sgn = u & 0x80, ex = (u >> 4) & 7, m = u & 15; int s = ((m << 3) + 0x84) << ex; s -= 0x84; v = (float) (sgn ? -s : s) / 32768.0f; break; }
                        case 2: v = (float) (signed char) p[0] / 128.0f; break;
                        case 3: v = (float) (short) (p[0] << 8 | p[1]) / 32768.0f; break;
                        case 4: { int s = p[0] << 16 | p[1] << 8 | p[2]; if (s & 0x800000) s -= 0x1000000; v = (float) s / 8388608.0f; break; }
                        case 5: v = (float) (int) (p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]) / 2147483648.0f; break;
                        case 6: { juce::uint32 u = (juce::uint32) p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; float x; memcpy (&x, &u, 4); v = x; break; }
                        case 7: { juce::uint64 u = 0; for (int i = 0; i < 8; ++i) u = u << 8 | p[i]; double x; memcpy (&x, &u, 8); v = (float) x; break; }
                    }
                    ch[(size_t) c][f] = v;
                }
            return true;
        }

        struct Decoded { std::vector<float> mono, right; bool ok = false; juce::String name; };   // samples: mono = left channel (or the mono sum), right = right channel of a stereo file (else empty)

        // more than 128 frames: thinned out evenly (first and last frame are kept)
        // a short file whose length is no multiple of a frame size (256 .. 4096) is a single cycle: resampled to one 2048 sample frame (cyclic cubic)
        std::vector<float> singleCycle (std::vector<float> x)
        {
            const int n = (int) x.size();
            if (n < 2 || n > 8192 || (n >= 256 && n % 256 == 0)) return x;
            std::vector<float> out (2048);
            for (int i = 0; i < 2048; ++i)
            {
                const double p = (double) i * (double) n / 2048.0; const int i1 = (int) p; const float t = (float) (p - (double) i1);
                const float y0 = x[(size_t) ((i1 - 1 + n) % n)], y1 = x[(size_t) (i1 % n)], y2 = x[(size_t) ((i1 + 1) % n)], y3 = x[(size_t) ((i1 + 2) % n)];
                out[(size_t) i] = y1 + 0.5f * t * (y2 - y0 + t * (2.0f * y0 - 5.0f * y1 + 4.0f * y2 - y3 + t * (3.0f * (y1 - y2) + y3 - y0)));
            }
            return out;
        }

        std::vector<float> trimWavetable (std::vector<float> x)
        {
            const int n = (int) x.size();
            const int fl = n % 4096 == 0 ? 4096 : (n >= 2048 ? 2048 : 0);
            if (fl == 0) return x;
            const int nF = n / fl;
            if (nF <= MAX_WT_FRAMES) return x;
            std::vector<float> out ((size_t) (MAX_WT_FRAMES * fl));
            for (int t = 0; t < MAX_WT_FRAMES; ++t)
            {
                int src = (int) std::lround ((double) t * (nF - 1) / (MAX_WT_FRAMES - 1));
                std::copy (x.begin() + (size_t) src * (size_t) fl, x.begin() + (size_t) (src + 1) * (size_t) fl, out.begin() + (size_t) t * (size_t) fl);
            }
            return out;
        }

        // Vital wavetable (.vitaltable, JSON): keyframes of the first "Wave Source" component (2048 float samples each, base64),
        // interpolated linearly over 128 frames (Vital positions run 0..255). Other modifier components are not applied.
        bool decodeVitalTable (const juce::File& file, Decoded& r)
        {
            auto v = juce::JSON::parse (file.loadFileAsString());
            auto* groups = v["groups"].getArray();
            if (groups == nullptr) return false;
            struct Kf { double pos; std::vector<float> w; };
            std::vector<Kf> kfs;
            for (auto& g : *groups)
            {
                auto* comps = g["components"].getArray();
                if (comps == nullptr) continue;
                for (auto& c : *comps)
                {
                    auto* ks = c["keyframes"].getArray();
                    if (! kfs.empty() || c["type"].toString() != "Wave Source" || ks == nullptr) continue;
                    for (auto& k : *ks)
                    {
                        juce::MemoryOutputStream mo;
                        if (! juce::Base64::convertFromBase64 (mo, k["wave_data"].toString())) continue;
                        Kf kf { (double) k["position"], std::vector<float> (2048, 0.0f) };
                        auto* p = (const juce::uint8*) mo.getData();
                        size_t n = juce::jmin ((size_t) 2048, mo.getDataSize() / 4);
                        for (size_t i = 0; i < n; ++i) { juce::uint32 u = (juce::uint32) p[i * 4] | (juce::uint32) p[i * 4 + 1] << 8 | (juce::uint32) p[i * 4 + 2] << 16 | (juce::uint32) p[i * 4 + 3] << 24; float f; memcpy (&f, &u, 4); kf.w[i] = f; }
                        kfs.push_back (std::move (kf));
                    }
                }
            }
            if (kfs.empty()) return false;
            std::stable_sort (kfs.begin(), kfs.end(), [] (const Kf& a, const Kf& b) { return a.pos < b.pos; });
            const int nOut = kfs.size() == 1 ? 1 : MAX_WT_FRAMES;
            std::vector<float> out ((size_t) nOut * 2048);
            for (int t = 0; t < nOut; ++t)
            {
                double p = nOut == 1 ? 0.0 : t * 255.0 / (MAX_WT_FRAMES - 1);
                const Kf* a = &kfs.front(); const Kf* b = &kfs.back();
                for (auto& k : kfs) if (k.pos <= p) a = &k;
                for (auto it = kfs.rbegin(); it != kfs.rend(); ++it) if (it->pos >= p) b = &*it;
                float f = b->pos > a->pos ? (float) ((p - a->pos) / (b->pos - a->pos)) : 0.0f;
                for (int i = 0; i < 2048; ++i) out[(size_t) t * 2048 + (size_t) i] = a->w[(size_t) i] + (b->w[(size_t) i] - a->w[(size_t) i]) * f;
            }
            float peak = 0; for (float x : out) peak = juce::jmax (peak, std::abs (x));
            float g = peak > 0.0001f ? 0.9f / peak : 1.0f;
            for (auto& x : out) x *= g;
            r.mono = std::move (out); r.ok = true; r.name = v["name"].toString();
            return true;
        }

        Decoded decodeAny (const juce::File& file, bool wavetable)
        {
            Decoded r;
            auto startsWithBrace = [&]
            {
                juce::FileInputStream in (file); char c = 0;
                return in.openedOk() && in.read (&c, 1) == 1 && c == '{';
            };
            if (wavetable && (file.hasFileExtension ("vitaltable") || startsWithBrace()))
                if (decodeVitalTable (file, r)) return r;
            const int maxIn = (wavetable ? MAX_WT : MAX_SMP) * 4;
            std::vector<std::vector<float>> ch; double rate = 0;

            juce::AudioFormatManager fm; fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (file));
            if (rd != nullptr && rd->numChannels > 0 && rd->lengthInSamples > 0)
            {
                int frames = (int) juce::jmin ((juce::int64) maxIn, rd->lengthInSamples);
                int nch = (int) juce::jmin ((unsigned) 16, rd->numChannels);
                juce::AudioBuffer<float> buf (nch, frames);
                if (rd->read (&buf, 0, frames, 0, true, nch > 1))
                {
                    for (int c = 0; c < nch; ++c) ch.emplace_back (buf.getReadPointer (c), buf.getReadPointer (c) + frames);
                    rate = rd->sampleRate;
                }
            }
            if (ch.empty())
            {
                juce::MemoryBlock mb; file.loadFileAsData (mb);
                if (mb.getSize() > 0 && decodeAu (mb, ch, rate, maxIn)) {}
                else
                {
                    ch.clear();
                    auto ext = file.getFileExtension().toLowerCase();
                    if (ext.isNotEmpty() && juce::StringArray { ".raw", ".pcm", ".sam", ".smp", ".dat", ".bin", ".sd", ".s16" }.contains (ext) && mb.getSize() >= 2)
                    {
                        auto* p = (const juce::uint8*) mb.getData();
                        size_t n = juce::jmin ((size_t) maxIn, mb.getSize() / 2);
                        std::vector<float> m (n);
                        for (size_t i = 0; i < n; ++i) m[i] = (float) (short) (p[i * 2] | p[i * 2 + 1] << 8) / 32768.0f;
                        ch.push_back (std::move (m)); rate = kRate;
                    }
                }
            }
            if (ch.empty() || ch[0].empty()) return r;

            size_t frames = ch[0].size();
            const bool stereo = ! wavetable && ch.size() == 2 && ch[1].size() == frames;   // a two channel sample keeps both channels (sampler source); the other sources hear the sum
            std::vector<float> mono, right;
            if (stereo) { mono = ch[0]; right = ch[1]; }
            else { mono.assign (frames, 0.0f); for (auto& c : ch) for (size_t i = 0; i < frames; ++i) mono[i] += c[i] / (float) ch.size(); }

            // samples are converted to the host rate; wavetables are not (their frames are single cycles of N samples)
            if (! wavetable && rate > 0 && std::abs (rate - kRate) > 0.5)
            {
                double ratio = rate / kRate;
                int outN = juce::jmax (1, (int) std::floor ((double) frames / ratio));
                for (auto* v : { &mono, &right })
                {
                    if (v->empty()) continue;
                    std::vector<float> out ((size_t) outN);
                    juce::LagrangeInterpolator li;
                    li.process (ratio, v->data(), out.data(), outN);
                    v->swap (out);
                }
            }
            if (wavetable) mono = singleCycle (std::move (mono));   // one cycle of any length becomes a one-frame table
            if (wavetable) mono = trimWavetable (std::move (mono));
            const int cap = wavetable ? MAX_WT : MAX_SMP;
            if ((int) mono.size() > cap) mono.resize ((size_t) cap);
            if (! right.empty()) right.resize (mono.size());
            float peak = 0; for (float v : mono) peak = juce::jmax (peak, std::abs (v)); for (float v : right) peak = juce::jmax (peak, std::abs (v));
            float g = peak > 0.0001f ? 0.9f / peak : 1.0f;
            for (auto& v : mono) v *= g;
            for (auto& v : right) v *= g;
            r.mono = std::move (mono); r.right = std::move (right); r.ok = ! r.mono.empty();
            return r;
        }
    }

    struct SoundMemory::Impl : private juce::Timer
    {
        struct Stream { Kind kind; int osc; std::shared_ptr<std::vector<float>> data; size_t offset = 0; juce::int64 startAt = 0; unsigned long long sig = 0; int bankAdd = 0; };   // bankAdd 8: the right channel of a stereo sample (sent after the left one)

        Impl (SoundMemory& o, Backend& b) : owner (o), be (b) {}
        ~Impl() override { stopTimer(); }

        SoundMemory& owner; Backend& be;
        std::unique_ptr<Slot> slots[10][kMaxIdx];      // for the impulse responses the index is the FX rack (0..2)
        unsigned long long dspSig[10][kMaxIdx] = {};     // content signature of what the DSP bank holds (0 = nothing / unknown); outlives the editor window
        unsigned long long dspGen = 0;
        bool streaming (Kind k, int o) const { for (auto& s : streams) if (s.kind == k && s.osc == o) return true; return false; }
        std::vector<Stream> streams;

        static unsigned long long sigOf (const Slot& s)
        {
            if (s.sig != 0) return s.sig;
            unsigned long long h = 1469598103934665603ull ^ (unsigned long long) s.data.size();
            for (float v : s.data) { unsigned int b; std::memcpy (&b, &v, 4); h ^= b; h *= 1099511628211ull; }
            for (float v : s.dataR) { unsigned int b; std::memcpy (&b, &v, 4); h ^= b + 0x9e3779b9u; h *= 1099511628211ull; }
            return s.sig = (h != 0 ? h : 1);
        }
        void cancel (Kind k, int o)
        {
            streams.erase (std::remove_if (streams.begin(), streams.end(), [&] (const Stream& s) { return s.kind == k && s.osc == o; }), streams.end());
        }
        void startStream (Kind k, int o, int delayMs)
        {
            cancel (k, o);
            auto& sl = slots[k][o];
            if (! sl) return;
            dspSig[k][o] = 0;     // the bank is overwritten from the start: until the last chunk arrived it holds nothing usable
            Stream s { k, o, std::make_shared<std::vector<float>> (sl->data), 0, juce::Time::getMillisecondCounter() + (juce::int64) delayMs, sigOf (*sl) };
            streams.push_back (std::move (s));
            if (! sl->dataR.empty()) streams.push_back (Stream { k, o, std::make_shared<std::vector<float>> (sl->dataR), 0, juce::Time::getMillisecondCounter() + (juce::int64) delayMs, sigOf (*sl), 8 });
            if (! isTimerRunning()) startTimer (kTickMs);
        }
        void sendChunk (Kind k, int o, const std::vector<float>& d, size_t offset, size_t total, int bankAdd = 0)
        {
            auto* ev = new juce::DynamicObject();
            int count = (int) juce::jmin ((size_t) CHUNK, total - offset);
            juce::Array<juce::var> arr; arr.ensureStorageAllocated (CHUNK);
            for (int i = 0; i < CHUNK; ++i) arr.add (i < count ? (double) d[offset + (size_t) i] : 0.0);
            ev->setProperty ("bank", bankFor (k, o) + bankAdd); ev->setProperty ("offset", (int) offset); ev->setProperty ("count", count);
            ev->setProperty ("total", (int) total); ev->setProperty ("data", juce::var (arr));
            be.sendEvent (endpointFor (k), juce::var (ev));
        }
        void timerCallback() override
        {
            auto now = (juce::int64) juce::Time::getMillisecondCounter();
            for (auto& s : streams)
            {
                if (s.startAt > now) continue;
                if (s.bankAdd != 0)   // the right channel waits until the left one is complete (the DSP checks the lengths)
                {
                    bool leftBusy = false;
                    for (auto& q : streams) if (q.kind == s.kind && q.osc == s.osc && q.bankAdd == 0 && q.offset < q.data->size()) leftBusy = true;
                    if (leftBusy) continue;
                }
                for (int i = 0; i < kChunksPerTick && s.offset < s.data->size(); ++i)
                { sendChunk (s.kind, s.osc, *s.data, s.offset, s.data->size(), s.bankAdd); s.offset += (size_t) CHUNK; }
            }
            for (auto& s : streams) if (s.offset >= s.data->size() && (s.bankAdd != 0 || (slots[s.kind][s.osc] && slots[s.kind][s.osc]->dataR.empty()))) dspSig[s.kind][s.osc] = s.sig;     // complete: the DSP has it
            streams.erase (std::remove_if (streams.begin(), streams.end(), [] (const Stream& s) { return s.offset >= s.data->size(); }), streams.end());
            if (streams.empty()) stopTimer();
        }
        void persist (Kind k, int o)
        {
            auto& sl = slots[k][o];
            be.setStored (keyFor (k, o), sl ? encodeMem (*sl, k == ModeEdit ? kModeScale : 1.0f, k == SoundFont || k == EqBands) : juce::var());
        }
    };

    void SoundMemory::status (const juce::String& t) { if (onStatus) onStatus (t); }

    SoundMemory::SoundMemory (Backend& b) : impl (new Impl (*this, b))
    {
        // the saved copies are available to the displays at once; restore() streams what the DSP is missing
        for (int k = 0; k < 10; ++k)
            for (int o = 0; o < kMaxIdx; ++o)
            {
                auto s = std::make_unique<Slot>();
                if (decodeMem (b.getStored (keyFor ((Kind) k, o)), k == Sample ? "SAMPLE" : k == ImpulseResponse ? "IR" : k == SoundFont ? "SOUNDFONT" : "TABLE", *s, k == ModeEdit ? kModeScale : 1.0f)) impl->slots[k][o] = std::move (s);
            }
    }
    SoundMemory::SoundMemory (Ctx& c) : SoundMemory (c.be) { onStatus = [&c] (const juce::String& t) { c.status (t); }; }
    SoundMemory::~SoundMemory() = default;

    const SoundMemory::Slot* SoundMemory::get (Kind k, int o) const
    {
        if (o < 0 || o >= kMaxIdx) return nullptr;
        return impl->slots[k][o].get();
    }

    void SoundMemory::set (Kind k, int o, const juce::String& name, const juce::String& libId, std::vector<float> data, std::vector<float> dataRight)
    {
        if (o < 0 || o >= kMaxIdx) return;
        if (data.empty()) { clear (k, o); return; }
        const int cap = k == SoundFont ? sf2::kSfHdr + sf2::kSfAudio : k == EqBands ? 240 : k == ModeEdit ? 48 : k == ImpulseResponse ? 96000 : isTable (k) ? kTblMaxFr * kTblFl : k == Wavetable ? MAX_WT : MAX_SMP;
        if ((int) data.size() > cap) data.resize ((size_t) cap);
        auto s = std::make_unique<Slot>();
        s->name = name; s->libId = libId; s->data = std::move (data);
        if (k == Sample && dataRight.size() >= s->data.size()) { dataRight.resize (s->data.size()); s->dataR = std::move (dataRight); }
        impl->slots[k][o] = std::move (s);
        impl->persist (k, o);
        impl->startStream (k, o, 0);
        sendChangeMessage();
    }

    void SoundMemory::relabel (const juce::String& oldPath, const juce::String& newPath)
    {
        for (int k = 0; k < 10; ++k)
            for (int o = 0; o < kMaxIdx; ++o)
            {
                auto& s = impl->slots[k][o];
                if (! s || s->libId.isEmpty()) continue;
                if (s->libId == oldPath) s->libId = newPath;
                else if (s->libId.startsWith (oldPath + "/")) s->libId = newPath + s->libId.substring (oldPath.length());
                else continue;
                impl->persist ((Kind) k, o);
            }
    }

    namespace
    {
        bool buildSoundFont (const juce::File& f, int preset, std::vector<float>& data, juce::String& name, int& usedPreset, juce::String& note, juce::String& err)
        {
            sf2::File sf;
            if (! sf.open (f, err)) return false;
            usedPreset = preset >= 0 && preset < (int) sf.presets().size() ? preset : sf.defaultPreset();
            sf2::Built b;
            if (! sf.build (usedPreset, b, err)) return false;
            data = std::move (b.data); name = b.name; note = b.note;
            return true;
        }
    }

    juce::StringArray SoundMemory::soundFontPresets (int o) const
    {
        juce::StringArray out;
        auto* s = get (SoundFont, o);
        if (s == nullptr || s->srcPath.isEmpty()) return out;
        sf2::File sf; juce::String err;
        if (! sf.open (juce::File (s->srcPath), err)) return out;
        for (auto& p : sf.presets()) out.add (juce::String (p.bank).paddedLeft ('0', 3) + ":" + juce::String (p.program).paddedLeft ('0', 3) + "  " + p.name);
        return out;
    }

    void SoundMemory::selectSoundFontPreset (int o, int preset, std::function<void (bool, const juce::String&)> done)
    {
        auto* s = get (SoundFont, o);
        if (s == nullptr || s->srcPath.isEmpty()) { if (done) done (false, "NO SOUNDFONT"); return; }
        load (SoundFont, o, juce::File (s->srcPath), std::move (done), preset);
    }

    void SoundMemory::load (Kind k, int o, const juce::File& f, std::function<void (bool, const juce::String&)> done, int preset, bool asSpectrum)
    {
        if (k == SoundFont)
        {
            std::vector<float> data; juce::String name, note, err; int used = 0;
            if (! buildSoundFont (f, preset, data, name, used, note, err))
            {
                status (err.isNotEmpty() ? err : "UNSUPPORTED FILE");
                if (done) done (false, err.isNotEmpty() ? err : "UNSUPPORTED FILE");
                return;
            }
            name = name.substring (0, 14).toUpperCase();
            set (k, o, name, {}, std::move (data));
            if (auto& sl = impl->slots[k][o]) { sl->srcPath = f.getFullPathName(); sl->preset = used; impl->persist (k, o); }
            status ("LOADED " + name + (note.isNotEmpty() ? " (" + note + ")" : juce::String()));
            if (done) done (true, "LOADED " + name);
            return;
        }
        auto dec = decodeAny (f, k == Wavetable || isTable (k));
        const bool spectrum = asSpectrum && (k == FilterTable || k == EqTable || k == FtTable);       // Filter Table compatible: every frame is read as a spectrum
        if (dec.ok && spectrum)
        {
            const int n = (int) dec.mono.size();
            dec.mono = fts::tableToCurves (dec.mono, n % 4096 == 0 ? 4096 : (n >= 2048 ? 2048 : n), kTblMaxFr);
            if (k == FilterTable) impl->be.setParam (1050 + 64 * o, fts::kRange);         // the Range the curves are made for
        }
        else if (dec.ok && isTable (k)) dec.mono = tableFromMono (dec.mono);
        if (! dec.ok)
        {
            status ("UNSUPPORTED FILE");
            if (done) done (false, "UNSUPPORTED FILE");
            return;
        }
        auto name = (dec.name.isNotEmpty() ? dec.name : f.getFileNameWithoutExtension()).substring (0, 14).toUpperCase();
        if (name.isEmpty()) name = k == Sample ? "SAMPLE" : k == ImpulseResponse ? "IR" : k == SoundFont ? "SOUNDFONT" : "TABLE";
        set (k, o, name, {}, std::move (dec.mono), std::move (dec.right));
        status ("LOADED " + name + (dec.right.empty() ? juce::String() : " (STEREO)"));
        if (done) done (true, "LOADED " + name);
    }

    void SoundMemory::clear (Kind k, int o)
    {
        if (o < 0 || o >= kMaxIdx) return;
        impl->cancel (k, o);
        impl->slots[k][o].reset();
        auto* ev = new juce::DynamicObject();
        juce::Array<juce::var> arr; for (int i = 0; i < CHUNK; ++i) arr.add (0.0);
        ev->setProperty ("bank", bankFor (k, o)); ev->setProperty ("offset", 0); ev->setProperty ("count", 0); ev->setProperty ("total", 0); ev->setProperty ("data", juce::var (arr));
        impl->be.sendEvent (endpointFor (k), juce::var (ev));
        impl->persist (k, o);
        impl->dspSig[k][o] = 0;
        if (k == ImpulseResponse) status ("IR CLEARED"); else if (! isTable (k) && k != ModeEdit && k != EqBands) status ("OSC " + juce::String (o + 1) + " CLEARED");
        sendChangeMessage();
    }

    void SoundMemory::restore()
    {
        // a reloaded patch starts with empty banks; otherwise the DSP still has what it was sent (closing and opening the window must not touch it)
        auto gen = impl->be.dspGeneration();
        if (gen != impl->dspGen) { std::memset (impl->dspSig, 0, sizeof (impl->dspSig)); impl->dspGen = gen; }
        int n = 0;
        for (int k = 0; k < 10; ++k)
            for (int o = 0; o < kMaxIdx; ++o)
            {
                auto& sl = impl->slots[k][o];
                if (impl->streaming ((Kind) k, o)) continue;
                if (sl)
                {
                    if (impl->dspSig[k][o] != Impl::sigOf (*sl)) impl->startStream ((Kind) k, o, kStaggerMs * n++);
                }
                else if (impl->dspSig[k][o] != 0)
                {
                    auto* ev = new juce::DynamicObject();
                    juce::Array<juce::var> arr; for (int i = 0; i < CHUNK; ++i) arr.add (0.0);
                    ev->setProperty ("bank", bankFor ((Kind) k, o)); ev->setProperty ("offset", 0); ev->setProperty ("count", 0); ev->setProperty ("total", 0); ev->setProperty ("data", juce::var (arr));
                    impl->be.sendEvent (endpointFor ((Kind) k), juce::var (ev));
                    impl->dspSig[k][o] = 0;
                }
            }
    }

    void SoundMemory::reloadFromStored()
    {
        bool changed = false;
        for (int k = 0; k < 10; ++k)
            for (int o = 0; o < kMaxIdx; ++o)
            {
                auto s = std::make_unique<Slot>();
                bool has = decodeMem (impl->be.getStored (keyFor ((Kind) k, o)), k == Sample ? "SAMPLE" : k == ImpulseResponse ? "IR" : k == SoundFont ? "SOUNDFONT" : "TABLE", *s, k == ModeEdit ? kModeScale : 1.0f);
                auto& cur = impl->slots[k][o];
                if (! has) { if (cur) { impl->cancel ((Kind) k, o); cur.reset(); changed = true; } continue; }
                if (cur && cur->name == s->name && cur->libId == s->libId && cur->data.size() == s->data.size() && Impl::sigOf (*cur) == Impl::sigOf (*s)) continue;
                impl->cancel ((Kind) k, o);
                cur = std::move (s); changed = true;
            }
        restore();
        if (changed) sendChangeMessage();
    }

    juce::String SoundMemory::fileWildcard()
    {
        return "*.vitaltable;*.wav;*.wave;*.bwf;*.aif;*.aiff;*.aifc;*.flac;*.ogg;*.oga;*.mp3;*.au;*.snd;*.w64;*.raw;*.pcm;*.sam;*.smp;*.dat;*.bin;*.sd;*.s16";
    }
}
