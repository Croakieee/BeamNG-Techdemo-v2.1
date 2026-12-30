#include "render/dds_image.h"

#include "platform/file_system.h"

#include <cstdint>
#include <cstring>

namespace beamng {

namespace {

std::uint32_t wordAt(const std::string& data, std::size_t at)
{
    std::uint32_t value = 0;
    std::memcpy(&value, data.data() + at, sizeof value);
    return value;
}

std::string expandTo32(const std::string& source, std::size_t header, std::size_t pixels, std::size_t bytes)
{
    std::string result(pixels * 4, '\xff');
    for (std::size_t i = 0; i < pixels && header + (i + 1) * bytes <= source.size(); ++i)
        std::memcpy(result.data() + i * 4, source.data() + header + i * bytes, std::min<std::size_t>(bytes, 4));
    return result;
}

}

std::optional<DdsImage> readDds(const std::string& path)
{
    constexpr std::size_t kHeader = 128;
    std::optional<std::string> file = files::readFile(path);
    if (!file || file->size() < kHeader || file->compare(0, 4, "DDS ") != 0)
        return std::nullopt;
    DdsImage image;
    image.height = wordAt(*file, 12);
    image.width = wordAt(*file, 16);
    image.levels = std::max<std::uint32_t>(wordAt(*file, 28), 1);
    const std::string code = file->substr(84, 4);
    if (code == "DXT1" || code == "DXT3" || code == "DXT5") {
        image.layout = code == "DXT1" ? PixelLayout::Bc1 : code == "DXT3" ? PixelLayout::Bc2 : PixelLayout::Bc3;
        image.blockSize = 4;
        image.bytesPerBlock = code == "DXT1" ? 8 : 16;
        image.data = file->substr(kHeader);
    } else {
        const std::size_t bytes = wordAt(*file, 88) / 8;
        if (bytes < 3)
            return std::nullopt;
        image.layout = wordAt(*file, 92) == 0xff ? PixelLayout::Rgba : PixelLayout::Bgra;
        std::size_t pixels = 0;
        for (std::size_t level = 0; level < image.levels; ++level)
            pixels += std::max<std::size_t>(image.width >> level, 1) * std::max<std::size_t>(image.height >> level, 1);
        image.data = expandTo32(*file, kHeader, pixels, bytes);
    }
    const std::size_t largest = std::max(image.width, image.height);
    std::size_t possible = 1;
    while ((largest >> possible) > 0)
        ++possible;
    image.levels = std::min(image.levels, possible);
    while (image.levels > 1 && image.offset(image.levels) > image.data.size())
        --image.levels;
    if (image.offset(image.levels) > image.data.size())
        return std::nullopt;
    return image;
}

}
