// SPDX-License-Identifier: GPL-3.0-or-later
// Vorbis.cpp - decodes one Ogg Vorbis recording of a packed pack (tools/pack_vorbis.py) for engine/sampled_engine.cpp, with JUCE's
// decoder: the engine's library itself does not compile JUCE.
#include <juce_audio_formats/juce_audio_formats.h>

#include <cstdint>
#include <cstring>
#include <vector>

namespace tw::engines
{
// out: room for frames x 2 values, left and right in turn. False if the stream is not frames long, stereo and whole.
bool decodeVorbis (const uint8_t* data, size_t bytes, int16_t* out, size_t frames)
{
    juce::OggVorbisAudioFormat format;
    std::unique_ptr<juce::AudioFormatReader> reader (format.createReaderFor (new juce::MemoryInputStream (data, bytes, false), true));
    if (reader == nullptr || reader->numChannels != 2 || reader->lengthInSamples != juce::int64 (frames))
        return false;
    constexpr int kBlock = 16384;
    juce::AudioBuffer<float> block (2, kBlock);
    for (size_t at = 0; at < frames; at += kBlock)
    {
        const int n = int (std::min<size_t> (kBlock, frames - at));
        if (!reader->read (&block, 0, n, juce::int64 (at), true, true))
            return false;
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < n; ++i)
                out[2 * (at + size_t (i)) + size_t (c)] = int16_t (juce::jlimit (-32768, 32767, juce::roundToInt (block.getSample (c, i) * 32768.0f)));
    }
    return true;
}

namespace
{
    // a version 2 pack written out as version 1, as tools/make_*.py lay it: 64-byte header, 64 bytes an entry, every recording at
    // a multiple of 64 with 16 silent frames before and after it
    bool unpack (const juce::File& file)
    {
        constexpr int kPad = 16;
        juce::MemoryBlock in;
        if (!file.loadFileAsData (in) || in.getSize() < 64)
            return false;
        const auto* data = static_cast<const uint8_t*> (in.getData());
        uint32_t version, count;
        std::memcpy (&version, data + 8, 4);
        std::memcpy (&count, data + 12, 4);
        if (std::memcmp (data, "TMYPIANO", 8) != 0 || version != 2 || count > 1024 || 64 + 64 * size_t (count) > in.getSize())
            return version == 1; // already unpacked
        std::vector<uint8_t> entries (data + 64, data + 64 + 64 * size_t (count));
        juce::TemporaryFile temporary (file);
        {
            juce::FileOutputStream out (temporary.getFile());
            if (!out.openedOk())
                return false;
            const std::vector<uint8_t> head (64 + 64 * size_t (count), 0);
            out.write (head.data(), head.size());
            for (uint32_t i = 0; i < count; ++i)
            {
                auto* e = entries.data() + 64 * size_t (i);
                uint32_t low, high, frames, stream;
                std::memcpy (&low, e + 28, 4);
                std::memcpy (&high, e + 32, 4);
                std::memcpy (&frames, e + 36, 4);
                std::memcpy (&stream, e + 40, 4);
                const auto offset = (uint64_t (high) << 32) | low;
                if (offset + stream > in.getSize())
                    return false;
                std::vector<int16_t> pcm (2 * (size_t (frames) + 2 * kPad), 0);
                if (!decodeVorbis (data + offset, stream, pcm.data() + 2 * kPad, frames))
                    return false;
                out.writeRepeatedByte (0, size_t ((64 - out.getPosition() % 64) % 64));
                const auto at = uint64_t (out.getPosition()) + kPad * 4;
                low = uint32_t (at);
                high = uint32_t (at >> 32);
                std::memcpy (e + 28, &low, 4);
                std::memcpy (e + 32, &high, 4);
                std::memset (e + 40, 0, 4);
                if (!out.write (pcm.data(), pcm.size() * 2))
                    return false;
            }
            const auto total = uint64_t (out.getPosition());
            const uint32_t one = 1;
            out.setPosition (0);
            out.write ("TMYPIANO", 8);
            out.write (&one, 4);
            out.write (&count, 4);
            out.write (&total, 8);
            out.setPosition (64);
            out.write (entries.data(), entries.size());
            out.flush();
            if (out.getStatus().failed())
                return false;
        }
        in.reset();
        return temporary.overwriteTargetFileWithTemporary();
    }
} // namespace
} // namespace tw::engines

// For an installer: rundll32 "<path>\TommyPiano.vst3",TommyUnpack  writes every packed pack in Resources out in full
extern "C" __declspec(dllexport) void __stdcall TommyUnpack (void*, void*, const char*, int)
{
    const auto resources = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getParentDirectory().getSiblingFile ("Resources");
    for (const auto& pack : resources.findChildFiles (juce::File::findFiles, false, "*.pack"))
        tw::engines::unpack (pack);
}
