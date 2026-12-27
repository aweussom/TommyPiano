// SPDX-License-Identifier: GPL-3.0-or-later
// Vorbis.cpp - decodes one Ogg Vorbis recording of a packed pack (tools/pack_vorbis.py) for engine/sampled_engine.cpp, with JUCE's
// decoder: the engine's library itself does not compile JUCE.
#include <juce_audio_formats/juce_audio_formats.h>

#include <cstdint>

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
} // namespace tw::engines
