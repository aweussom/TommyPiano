// SPDX-License-Identifier: GPL-3.0-or-later
// sampled_engine.cpp - plays salamander.pack and upright.pack (tools/make_*.py): fully sampled pianos, behind the shell's SoundEngine
//
// The pack is mapped, not read: one copy in memory for every instance on the machine. Every page is touched while the engine is
// built, on the loader thread, so the audio thread finds it there. A note is two neighbouring strengths, in phase, blended.
// A version 2 pack (tools/pack_vorbis.py) holds Ogg Vorbis instead: it is decoded into memory when it is opened.
#include <sound_engine.h>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <immintrin.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <map>
#include <mutex>
#include <thread>
#include <vector>

namespace tw::engines
{
bool decodeVorbis (const uint8_t* data, size_t bytes, int16_t* out, size_t frames); // product/Vorbis.cpp

namespace
{
    constexpr int kRate = 48000, kLow = 21, kHigh = 108, kLayers = 16; // kLayers: the most a pack has
    constexpr int kFirstUndamped = 89; // F6 and up have no dampers
    constexpr int kLastBlended = 83;   // from C6 the strengths of a note do not stay in phase (correlation 0.2-0.5 after a second)

    enum Kind : uint8_t { Note, Resonance, KeyNoise, PedalDown, PedalUp };

    struct Entry // as tools/make_salamander.py writes it
    {
        uint8_t kind, root, layer, low, high, take, unused[2]; // take: 1 for a second recording of the same, played in turn
        float tune, centre, level, aim, scale;
        uint32_t offsetLow, offsetHigh, frames; // the offset is 64 bits, unaligned
        uint8_t rest[24]; // version 2: the stream's length in bytes in the first four
        uint64_t offset() const { return (uint64_t (offsetHigh) << 32) | offsetLow; }
    };
    static_assert (sizeof (Entry) == 64);

    class Pack
    {
    public:
        // the one mapping of a pack in this process; null with the reason in error
        static std::shared_ptr<const Pack> open (const std::string& name, std::string* error)
        {
            static std::mutex mutex;
            static std::map<std::string, std::weak_ptr<const Pack>> all;
            const std::lock_guard lock (mutex);
            auto& shared = all[name];
            if (auto p = shared.lock())
                return p;
            auto p = std::make_shared<Pack>();
            if (!p->map (name))
            {
                if (error != nullptr)
                    *error = name + " is missing from the plug-in's folder";
                return nullptr;
            }
            shared = p;
            return p;
        }
        ~Pack()
        {
            if (data_ != nullptr)
                UnmapViewOfFile (data_);
            if (mapping_ != nullptr)
                CloseHandle (mapping_);
            if (file_ != INVALID_HANDLE_VALUE)
                CloseHandle (file_);
        }

        const int16_t* frames (const Entry& e) const
        {
            if (decoded_.empty())
                return reinterpret_cast<const int16_t*> (data_ + e.offset());
            return decoded_[size_t (&e - entries_)].data() + 2 * kPad;
        }

        int layers = 0; // strengths
        std::array<std::array<const Entry*, kLayers>, 128> note {}, second {}; // second: the other take, if the pack has one
        bool twoTakes = false;
        std::array<std::array<const Entry*, 3>, 128> resonance {};
        std::array<const Entry*, 128> keyNoise {};
        std::array<const Entry*, 2> down {}, up {};

    private:
        bool map (const std::string& pack)
        {
            HMODULE module = nullptr;
            GetModuleHandleExW (GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                reinterpret_cast<LPCWSTR> (&Pack::open), &module);
            std::wstring name (32768, L'\0');
            name.resize (GetModuleFileNameW (module, name.data(), DWORD (name.size())));
            const auto folder = std::filesystem::path (name).parent_path();
            for (const auto& path : { folder.parent_path() / "Resources" / pack, folder / pack })
            {
                file_ = CreateFileW (path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
                if (file_ != INVALID_HANDLE_VALUE)
                    break;
            }
            LARGE_INTEGER size {};
            if (file_ == INVALID_HANDLE_VALUE || !GetFileSizeEx (file_, &size) || size.QuadPart < 64)
                return false;
            mapping_ = CreateFileMappingW (file_, nullptr, PAGE_READONLY, 0, 0, nullptr);
            data_ = mapping_ != nullptr ? static_cast<const uint8_t*> (MapViewOfFile (mapping_, FILE_MAP_READ, 0, 0, 0)) : nullptr;
            if (data_ == nullptr)
                return false;
            uint32_t version, count;
            uint64_t expected;
            std::memcpy (&version, data_ + 8, 4);
            std::memcpy (&count, data_ + 12, 4);
            std::memcpy (&expected, data_ + 16, 8);
            if (std::memcmp (data_, "TMYPIANO", 8) != 0 || (version != 1 && version != 2) || count > 1024 || expected != uint64_t (size.QuadPart))
                return false;

            const auto* entries = reinterpret_cast<const Entry*> (data_ + 64);
            entries_ = entries;
            for (uint32_t i = 0; i < count; ++i)
            {
                const auto& e = entries[i];
                uint32_t stream = 0;
                std::memcpy (&stream, e.rest, 4);
                const auto end = e.offset() + (version == 1 ? uint64_t (e.frames) * 4 + 64 : uint64_t (stream));
                if (end > expected || e.high > 127)
                    return false;
                if (e.kind == Note)
                    layers = std::max (layers, std::min (int (e.layer) + 1, kLayers));
                if (e.kind == PedalDown || e.kind == PedalUp)
                    (e.kind == PedalDown ? down : up)[e.layer & 1] = &e;
                else
                    for (int k = e.low; k <= e.high; ++k)
                        if (e.kind == Note)
                            (e.take == 1 ? second : note)[size_t (k)][e.layer % kLayers] = &e;
                        else if (e.kind == Resonance)
                            resonance[size_t (k)][e.layer % 3] = &e;
                        else
                            keyNoise[size_t (k)] = &e;
            }
            for (int k = kLow; k <= kHigh; ++k)
                for (int i = 0; i < std::max (1, layers); ++i)
                {
                    if (note[size_t (k)][size_t (i)] == nullptr)
                        return false;
                    twoTakes = twoTakes || second[size_t (k)][size_t (i)] != nullptr;
                }
            if (twoTakes) // a note without a second take plays its first both times
                for (int k = kLow; k <= kHigh; ++k)
                    for (int i = 0; i < std::max (1, layers); ++i)
                        if (second[size_t (k)][size_t (i)] == nullptr)
                            second[size_t (k)][size_t (i)] = note[size_t (k)][size_t (i)];

            if (version == 2)
                return decode (count);

            WIN32_MEMORY_RANGE_ENTRY range { const_cast<uint8_t*> (data_), size_t (size.QuadPart) };
            PrefetchVirtualMemory (GetCurrentProcess(), 1, &range, 0);
            volatile uint8_t sink = 0;
            for (int64_t at = 0; at < size.QuadPart; at += 4096)
                sink = sink ^ data_[at];
            return true;
        }

        // every recording into memory, with silence before and after it for the interpolator, on all the processors
        bool decode (uint32_t count)
        {
            decoded_.resize (count);
            std::atomic<uint32_t> next { 0 };
            std::atomic<bool> ok { true };
            auto work = [&] {
                for (uint32_t i; ok && (i = next++) < count;)
                {
                    const auto& e = entries_[i];
                    uint32_t stream = 0;
                    std::memcpy (&stream, e.rest, 4);
                    decoded_[i].assign (2 * (size_t (e.frames) + 2 * kPad), 0);
                    if (!decodeVorbis (data_ + e.offset(), stream, decoded_[i].data() + 2 * kPad, e.frames))
                        ok = false;
                }
            };
            std::vector<std::thread> threads;
            for (unsigned t = 1; t < std::max (1u, std::thread::hardware_concurrency()); ++t)
                threads.emplace_back (work);
            work();
            for (auto& t : threads)
                t.join();
            return ok;
        }

        static constexpr int kPad = 16; // as PAD in tools/make_*.py
        const Entry* entries_ = nullptr;
        std::vector<std::vector<int16_t>> decoded_;
        HANDLE file_ = INVALID_HANDLE_VALUE, mapping_ = nullptr;
        const uint8_t* data_ = nullptr;
    };

    // 16-tap windowed sinc, 256 steps between two frames and the way to the next step; every weight twice, for left and right
    constexpr int kTaps = 16, kSteps = 256;
    struct alignas (32) Kernel
    {
        float weight[kSteps][2 * kTaps], slope[kSteps][2 * kTaps];
        Kernel()
        {
            auto row = [] (double fraction, double* w) {
                double sum = 0;
                for (int t = 0; t < kTaps; ++t)
                {
                    const double x = t - (kTaps / 2 - 1) - fraction, a = x / (kTaps / 2), pi = 3.14159265358979323846;
                    const double window = std::abs (a) < 1 ? 0.42 + 0.5 * std::cos (pi * a) + 0.08 * std::cos (2 * pi * a) : 0.0;
                    w[t] = window * (std::abs (x) < 1e-9 ? 1.0 : std::sin (pi * x) / (pi * x));
                    sum += w[t];
                }
                for (int t = 0; t < kTaps; ++t)
                    w[t] /= sum;
            };
            for (int s = 0; s < kSteps; ++s)
            {
                double a[kTaps], b[kTaps];
                row (double (s) / kSteps, a);
                row (double (s + 1) / kSteps, b);
                for (int t = 0; t < 2 * kTaps; ++t)
                {
                    weight[s][t] = float (a[t / 2]);
                    slope[s][t] = float (b[t / 2] - a[t / 2]);
                }
            }
        }
    };
    const Kernel& kernel()
    {
        static const Kernel k;
        return k;
    }

    struct Voice
    {
        const int16_t* data = nullptr; // null: free
        uint64_t at = 0, step = 0, end = 0; // 32.32 frames
        float gain = 0, level = 1;          // level: the damper's work so far
        int16_t key = -1;                   // a note's; -1 for noises
        uint32_t strike = 0;                // both halves of a blended note have the same
        enum : uint8_t { Ringing, Replaced, Stopping } state = Ringing;
    };

    float db (float x) { return std::pow (10.0f, x * 0.05f); }

    // Sympathetic resonance: the strings whose dampers are up ring with what is played. Every string is up to six damped
    // oscillators at its own partials, driven by the sound of the others. A string that was struck itself has its ring in the
    // recording, so it is not driven while that plays.
    class Strings
    {
    public:
        Strings (float stretch, float amount) : on_ (amount > 0)
        {
            int n = 0;
            for (int k = kLow; k <= kHigh; ++k)
            {
                const float x = float (k - 60) / 48.0f;
                const double f0 = 440.0 * std::exp2 ((k - 69) / 12.0 + (12.0 * x + 20.0 * x * x * x + stretch * (k - 60) / 12.0) / 1200.0);
                const double stiff = 1.0e-4 * std::exp2 (std::abs (k - 45) / 9.0); // how far the partials lie above whole multiples
                for (int partial = 1; partial <= 6; ++partial)
                {
                    const double f = f0 * partial * std::sqrt (1.0 + stiff * partial * partial);
                    if (f > 7000.0 || n == kMost)
                        break;
                    const double ring = 16.0 * std::exp2 (-(k - kLow) / 24.0) / (1.0 + 0.2 * (partial - 1)); // seconds to -60 dB
                    const double r = std::exp (-6.908 / (ring * kRate)), w = 2.0 * 3.14159265358979323846 * f / kRate;
                    auto& p = packs_[size_t (n / 8)];
                    const int i = n % 8;
                    p.c[i] = float (r * std::cos (w));
                    p.s[i] = float (r * std::sin (w));
                    const float drive = amount * 7.0e-6f / std::sqrt (float (partial));
                    const float side = 0.35f * float (k - 64) / 44.0f;
                    const float a = float ((n * 2654435761u) >> 20) * 0.00153398f, b = float ((n * 1597334677u) >> 20) * 0.00153398f; // any phase
                    p.lx[i] = drive * (1 - side) * std::cos (a);
                    p.ly[i] = drive * (1 - side) * std::sin (a);
                    p.rx[i] = drive * (1 + side) * std::cos (b);
                    p.ry[i] = drive * (1 + side) * std::sin (b);
                    key_[size_t (n++)] = k;
                }
            }
            count_ = n;
        }

        bool ringing() const { return on_ && ringing_; }

        // drive: 0..1 per key; fall: nepers a second per key, from its damper. in: what is played. Adds to left and right
        template <class Drive, class Fall>
        void process (const float* in, float* left, float* right, int frames, Drive drive, Fall fall)
        {
            if (!on_)
                return;
            float loudest = 0;
            for (int i = 0; i < frames; ++i)
                loudest = std::max (loudest, std::abs (in[i]));
            if (!ringing_ && loudest < 1e-6f)
                return;
            auto energy = _mm256_setzero_ps();
            for (int first = 0; first < count_; first += 8)
            {
                auto& p = packs_[size_t (first / 8)];
                alignas (32) float gain[8] {}, keep[8] {};
                for (int i = 0; i < std::min (8, count_ - first); ++i)
                {
                    const int k = key_[size_t (first + i)];
                    gain[i] = drive (k);
                    keep[i] = std::exp (-fall (k) * float (frames) / kRate);
                }
                const auto g = _mm256_load_ps (gain), c = _mm256_load_ps (p.c), s = _mm256_load_ps (p.s);
                const auto lx = _mm256_load_ps (p.lx), ly = _mm256_load_ps (p.ly), rx = _mm256_load_ps (p.rx), ry = _mm256_load_ps (p.ry);
                auto x = _mm256_mul_ps (_mm256_load_ps (p.x), _mm256_load_ps (keep)), y = _mm256_mul_ps (_mm256_load_ps (p.y), _mm256_load_ps (keep));
                for (int i = 0; i < frames; ++i)
                {
                    const auto next = _mm256_fmadd_ps (g, _mm256_set1_ps (in[i]), _mm256_fmsub_ps (c, x, _mm256_mul_ps (s, y)));
                    y = _mm256_fmadd_ps (s, x, _mm256_mul_ps (c, y));
                    x = next;
                    left[i] += sum (_mm256_fmadd_ps (lx, x, _mm256_mul_ps (ly, y)));
                    right[i] += sum (_mm256_fmadd_ps (rx, x, _mm256_mul_ps (ry, y)));
                }
                _mm256_store_ps (p.x, x);
                _mm256_store_ps (p.y, y);
                energy = _mm256_fmadd_ps (x, x, _mm256_fmadd_ps (y, y, energy));
            }
            ringing_ = sum (energy) > 1e-4f; // times the drive above far below -120 dB
            if (!ringing_)
                for (auto& p : packs_)
                    std::fill_n (p.x, 16, 0.0f);
        }

    private:
        static float sum (__m256 v)
        {
            auto q = _mm_add_ps (_mm256_castps256_ps128 (v), _mm256_extractf128_ps (v, 1));
            q = _mm_add_ps (q, _mm_movehl_ps (q, q));
            return _mm_cvtss_f32 (_mm_add_ss (q, _mm_movehdup_ps (q)));
        }
        static constexpr int kMost = 88 * 6;
        struct alignas (32) Eight
        {
            float x[8] {}, y[8] {}, c[8] {}, s[8] {}, lx[8] {}, ly[8] {}, rx[8] {}, ry[8] {};
        };
        std::array<Eight, kMost / 8> packs_ {};
        std::array<int, kMost> key_ {};
        int count_ = 0;
        bool on_ = false, ringing_ = false;
    };

    class SampledEngine final : public SoundEngine
    {
    public:
        SampledEngine (const Setup& s, std::shared_ptr<const Pack> pack)
            : pack_ (std::move (pack)), strings_ (s.value ("voicing_stretch"), std::max (0.0f, 1.0f + s.value ("voicing_sympathetic") * 0.01f))
        {
            kernel();
            lastBlended_ = s.preset == "cp80" ? kHigh : kLastBlended; // its strengths stay in phase to the top
            trim_ = db (float (s.trimDb));
            maxKeys_ = s.maxVoices > 0 ? s.maxVoices : 128;
            hardness_ = s.value ("voicing_hardness") * 0.25f;
            stretch_ = s.value ("voicing_stretch");
            noise_ = std::max (0.0f, 1.0f + s.value ("voicing_action") * 0.01f);
            resonance_ = std::max (0.0f, 1.0f + s.value ("voicing_resonance") * 0.01f);
            damper_ = std::exp2 (s.value ("voicing_damper") * 0.01f);
        }

        double rateFor (double) const override { return kRate; } // the recordings' own; the shell's resampler does the rest
        void prepare (double) override { voices_.fill ({}); }

        void noteOn (int, int note, int velocity) override
        {
            if (note < kLow || note > kHigh)
                return;
            const auto k = size_t (note);
            // the hammer stops what the string did: the old sound goes in half a second, not at once
            for (auto& v : voices_)
                if (v.data != nullptr && v.key == note && v.state == Voice::Ringing)
                    v.state = Voice::Replaced;
            down_[k] = true;
            struckAt_[k] = now_;
            velocity_[k] = velocity;
            ++strike_;

            float loud = float (velocity), hard = loud + hardness_, soft = 1.0f;
            if (soft_)
            {
                hard -= 12.0f;
                soft = 0.82f;
            }
            const bool other = pack_->twoTakes && (take_[k] = !take_[k]); // the two takes in turn, key by key
            const auto& layers = other ? pack_->second[k] : pack_->note[k];
            const int count = pack_->layers;
            float aim = curve (layers, count, loud, &Entry::aim);
            if (loud < layers[0]->centre) // below the softest recording: on down, 0.4 dB a step
                aim -= 0.4f * (layers[0]->centre - loud);

            int upper = 0;
            while (upper < count && layers[size_t (upper)]->centre < hard)
                ++upper;
            const int a = std::clamp (upper - 1, 0, count - 1), b = std::clamp (upper, 0, count - 1);
            const float span = layers[size_t (b)]->centre - layers[size_t (a)]->centre;
            float w = span > 0 ? (hard - layers[size_t (a)]->centre) / span : 0.0f;
            if (note > lastBlended_)
                w = w < 0.5f ? 0.0f : 1.0f;
            auto half = [&] (int layer, float share) {
                if (share > 0.001f)
                {
                    const auto& e = *layers[size_t (layer)];
                    start (e, note, share * soft * db (aim - e.level), note);
                }
            };
            half (a, 1.0f - w);
            half (b, a == b ? 0.0f : w);
            limit();
        }

        void noteOff (int, int note) override
        {
            if (note < kLow || note > kHigh || !down_[size_t (note)])
                return;
            const auto k = size_t (note);
            down_[k] = false;
            if (const auto* e = pack_->keyNoise[k]; e != nullptr && noise_ > 0)
                start (*e, note, noise_ * db (-37.0f - 2.0f * held (k)) * touch (k, 0.82f), -1);
            if (lift() < 0.5f && !sostenuto_[k])
                damped (k);
        }

        void controller (int cc, int value) override
        {
            if (cc == 64)
            {
                const float before = lift();
                pedal_ = value;
                const float after = lift();
                if (before < 0.5f && after >= 0.5f)
                    pedalNoise (pack_->down, -20.0f);
                else if (before >= 0.5f && after < 0.5f)
                {
                    pedalNoise (pack_->up, -19.0f);
                    for (size_t k = kLow; k < kFirstUndamped; ++k)
                        if (!down_[k] && !sostenuto_[k] && sounding (int (k)))
                            damped (k);
                }
            }
            else if (cc == 66)
            {
                const bool on = value >= 64;
                if (on && !sostenutoOn_)
                    sostenuto_ = down_;
                if (!on)
                    sostenuto_.fill (false);
                sostenutoOn_ = on;
            }
            else if (cc == 67)
                soft_ = value >= 64;
        }

        void allNotesOff() override
        {
            down_.fill (false);
            sostenuto_.fill (false);
            sostenutoOn_ = false;
            pedal_ = 0;
            for (auto& v : voices_) // also the notes without a damper
                if (v.data != nullptr)
                    v.state = v.key >= kFirstUndamped ? Voice::Replaced : v.state;
        }

        void process (float* left, float* right, int frames) override
        {
            std::fill_n (left, frames, 0.0f);
            std::fill_n (right, frames, 0.0f);
            for (int done = 0; done < frames;)
            {
                const int n = std::min (64, frames - done);
                const float open = 1.0f - lift(), pedal = open * open * open;
                std::array<bool, 128> struck {};
                for (auto& v : voices_)
                    if (v.data != nullptr)
                    {
                        if (v.key >= 0)
                            struck[size_t (v.key)] = true;
                        render (v, left + done, right + done, n, pedal);
                    }
                float played[64];
                for (int i = 0; i < n; ++i)
                    played[i] = left[done + i] + right[done + i];
                auto free = [&] (int k) { return k >= kFirstUndamped || down_[size_t (k)] || sostenuto_[size_t (k)]; };
                strings_.process (played, left + done, right + done, n,
                    [&] (int k) { return struck[size_t (k)] ? 0.0f : free (k) ? 1.0f : 1.0f - open; },
                    [&] (int k) { return free (k) ? 0.0f : pedal * fall (k); });
                done += n;
                now_ += uint64_t (n);
            }
        }

        int activeKeys() const override
        {
            int n = 0;
            for (int k = kLow; k <= kHigh; ++k)
                n += sounding (k);
            return n;
        }
        int lowestKey() const override { return kLow; }
        int highestKey() const override { return kHigh; }

    private:
        using Layers = std::array<const Entry*, kLayers>;

        static float curve (const Layers& layers, int count, float velocity, float Entry::*what)
        {
            if (velocity <= layers[0]->centre)
                return layers[0]->*what;
            for (size_t i = 1; i < size_t (count); ++i)
                if (velocity <= layers[i]->centre)
                {
                    const float t = (velocity - layers[i - 1]->centre) / (layers[i]->centre - layers[i - 1]->centre);
                    return layers[i - 1]->*what + t * (layers[i]->*what - layers[i - 1]->*what);
                }
            return layers[size_t (count - 1)]->*what;
        }

        // 0: the dampers lie on the strings, 1: clear of them; half pedal between
        float lift() const { return std::clamp ((float (pedal_) - 24.0f) / 48.0f, 0.0f, 1.0f); }
        float held (size_t k) const { return float (double (now_ - struckAt_[k]) / kRate); }
        float touch (size_t k, float track) const { return db (track * 40.0f * std::log10 (float (std::max (1, velocity_[k])) / 127.0f)); }

        // nepers a second under a damper that lies on the string
        float fall (int key) const { return 6.9f / (damper_ * (0.65f - 0.4f * float (key - kLow) / float (kFirstUndamped - kLow))); }

        bool sounding (int key) const
        {
            for (const auto& v : voices_)
                if (v.data != nullptr && v.key == key)
                    return true;
            return false;
        }

        // the damper falls on a string: the ring it leaves in the others, weaker the longer the note has died away
        void damped (size_t k)
        {
            if (resonance_ <= 0)
                return;
            const int velocity = velocity_[k];
            const float decay = k < 29 ? 6.0f : k < 38 ? 7.0f : k < 50 ? 8.0f : 9.0f;
            auto play = [&] (size_t layer, float volume, float rate) {
                if (const auto* e = pack_->resonance[k][layer]; e != nullptr)
                    start (*e, int (k), resonance_ * db (volume - rate * held (k)) * touch (k, 0.92f), -1);
            };
            if (velocity >= 45)
                play (2, -4.0f, decay);
            else
                play (0, 0.0f, 7.0f);
        }

        void pedalNoise (const std::array<const Entry*, 2>& which, float volume)
        {
            turn_ ^= 1;
            if (const auto* e = which[turn_]; e != nullptr && noise_ > 0)
                start (*e, 0, noise_ * db (volume), -1);
        }

        void start (const Entry& e, int note, float gain, int key)
        {
            Voice* free = nullptr;
            for (auto& v : voices_)
                if (v.data == nullptr)
                {
                    free = &v;
                    break;
                }
            if (free == nullptr || gain * trim_ < 1e-6f)
                return; // limit() keeps room, so only a flood of noises ends here
            const double cents = e.kind == Note || e.kind == Resonance ? 100.0 * (note - e.root) + e.tune + stretch_ * (note - 60) / 12.0 : 0.0;
            *free = {};
            free->data = pack_->frames (e);
            free->step = uint64_t (std::exp2 (cents / 1200.0) * 4294967296.0);
            free->end = uint64_t (e.frames) << 32;
            free->gain = gain * e.scale * trim_;
            free->key = int16_t (key);
            free->strike = strike_;
        }

        // over the limit of keys or of voices the quietest strike goes, in 30 ms
        void limit()
        {
            for (;;)
            {
                int used = 0, keys = 0;
                uint32_t quietest = 0;
                float least = 1e9f;
                std::array<bool, 128> seen {};
                for (const auto& v : voices_)
                {
                    if (v.data == nullptr || v.state == Voice::Stopping)
                        continue;
                    ++used;
                    if (v.key < 0)
                        continue;
                    keys += !seen[size_t (v.key)];
                    seen[size_t (v.key)] = true;
                    // the recording has died away by itself too: about 8 dB a second in the middle
                    const float now = v.gain * v.level * std::exp2 (-1.3f * float (v.at >> 32) / kRate);
                    if (v.strike != strike_ && now < least)
                    {
                        least = now;
                        quietest = v.strike;
                    }
                }
                if ((used <= int (voices_.size()) - 48 && keys <= maxKeys_) || quietest == 0)
                    return;
                for (auto& v : voices_)
                    if (v.data != nullptr && v.key >= 0 && v.strike == quietest)
                        v.state = Voice::Stopping;
            }
        }

        void render (Voice& v, float* left, float* right, int n, float pedal)
        {
            // how fast the level falls: nepers a second
            float rate = 0.0f;
            if (v.state == Voice::Stopping)
                rate = 230.0f;
            else if (v.key >= 0)
            {
                const auto k = size_t (v.key);
                if (v.state == Voice::Replaced)
                    rate = 14.0f;
                if (!down_[k] && !sostenuto_[k] && v.key < kFirstUndamped)
                    rate += pedal * fall (v.key);
            }
            const float next = rate > 0 ? v.level * std::exp (-rate * float (n) / kRate) : v.level;
            float gain = v.gain * v.level;
            const float change = (v.gain * next - gain) / float (n);
            v.level = next;

            const auto& kern = kernel();
            const int count = v.at >= v.end ? 0 : int (std::min<uint64_t> (uint64_t (n), (v.end - v.at + v.step - 1) / v.step));
            for (int i = 0; i < count; ++i, gain += change, v.at += v.step)
            {
                const auto fraction = uint32_t (v.at);
                const auto s = fraction >> 24;
                const auto part = _mm256_set1_ps (float (fraction & 0xffffff) * (1.0f / 16777216.0f));
                const int16_t* x = v.data + 2 * (int64_t (v.at >> 32) - (kTaps / 2 - 1));
                auto sum = _mm256_setzero_ps();
                for (int t = 0; t < 2 * kTaps; t += 8)
                {
                    const auto in = _mm256_cvtepi32_ps (_mm256_cvtepi16_epi32 (_mm_loadu_si128 (reinterpret_cast<const __m128i*> (x + t))));
                    const auto w = _mm256_fmadd_ps (part, _mm256_load_ps (kern.slope[s] + t), _mm256_load_ps (kern.weight[s] + t));
                    sum = _mm256_fmadd_ps (in, w, sum);
                }
                auto q = _mm_add_ps (_mm256_castps256_ps128 (sum), _mm256_extractf128_ps (sum, 1)); // l r l r
                q = _mm_mul_ps (_mm_add_ps (q, _mm_movehl_ps (q, q)), _mm_set1_ps (gain));
                left[i] += _mm_cvtss_f32 (q);
                right[i] += _mm_cvtss_f32 (_mm_movehdup_ps (q));
            }
            if (v.at >= v.end || v.level < 1e-5f)
                v.data = nullptr;
        }

        std::shared_ptr<const Pack> pack_;
        Strings strings_;
        std::array<Voice, 256> voices_ {};
        std::array<bool, 128> down_ {}, sostenuto_ {};
        std::array<int, 128> velocity_ {};
        std::array<bool, 128> take_ {};
        std::array<uint64_t, 128> struckAt_ {};
        uint64_t now_ = 0;
        uint32_t strike_ = 0;
        size_t turn_ = 0;
        int pedal_ = 0, maxKeys_ = 128, lastBlended_ = kLastBlended;
        bool soft_ = false, sostenutoOn_ = false;
        float trim_ = 1, hardness_ = 0, stretch_ = 0, noise_ = 1, resonance_ = 1, damper_ = 1;
    };
} // namespace

std::unique_ptr<SoundEngine> createSampledEngine (const Setup& setup, std::string* error)
{
    auto pack = Pack::open (setup.preset == "upright_full" ? "upright.pack"
                            : setup.preset == "upright_dark" ? "upright2.pack"
                            : setup.preset == "cp80"         ? "cp80.pack"
                                                             : "salamander.pack",
        error);
    if (pack == nullptr)
        return nullptr;
    return std::make_unique<SampledEngine> (setup, std::move (pack));
}
} // namespace tw::engines
