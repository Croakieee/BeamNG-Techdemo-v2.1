#include "audio/sound_file.h"

#include "audio/vorbis_decoder.h"
#include "platform/file_system.h"
#include "platform/log.h"

#include <SDL3/SDL_audio.h>
#include <SDL3/SDL_stdinc.h>

namespace beamng {

namespace {

std::optional<SoundData> decodeWave(const std::string& file)
{
    SDL_AudioSpec format{};
    Uint8* source = nullptr;
    Uint32 size = 0;
    if (!SDL_LoadWAV_IO(SDL_IOFromConstMem(file.data(), file.size()), true, &format, &source, &size))
        return std::nullopt;
    const SDL_AudioSpec wanted{SDL_AUDIO_F32, format.channels, format.freq};
    Uint8* converted = nullptr;
    int convertedSize = 0;
    std::optional<SoundData> sound;
    if (SDL_ConvertAudioSamples(&format, source, static_cast<int>(size), &wanted, &converted, &convertedSize)) {
        const auto* samples = reinterpret_cast<const float*>(converted);
        sound = SoundData{format.channels, format.freq, {samples, samples + static_cast<std::size_t>(convertedSize) / sizeof(float)}};
    }
    SDL_free(converted);
    SDL_free(source);
    return sound;
}

}

std::shared_ptr<const SoundData> loadSound(const std::string& path)
{
    std::optional<SoundData> sound;
    if (const std::optional<std::string> file = files::readFile(path))
        sound = file->compare(0, 4, "OggS") == 0 ? decodeVorbis(*file) : decodeWave(*file);
    if (sound && sound->frames() > 0)
        return std::make_shared<SoundData>(std::move(*sound));
    log::warning("unable to read sound " + path);
    return nullptr;
}

}
