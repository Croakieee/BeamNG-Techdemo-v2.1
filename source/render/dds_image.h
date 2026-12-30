#pragma once

#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>

namespace beamng {

enum class PixelLayout { Bc1, Bc2, Bc3, Rgba, Bgra };

struct DdsImage {
    std::string data;
    PixelLayout layout = PixelLayout::Rgba;
    std::size_t width = 0;
    std::size_t height = 0;
    std::size_t levels = 1;
    std::size_t blockSize = 1;
    std::size_t bytesPerBlock = 4;

    std::size_t rowBytes(std::size_t level) const
    {
        return ((std::max<std::size_t>(width >> level, 1) + blockSize - 1) / blockSize) * bytesPerBlock;
    }
    std::size_t rows(std::size_t level) const { return (std::max<std::size_t>(height >> level, 1) + blockSize - 1) / blockSize; }
    std::size_t offset(std::size_t level) const
    {
        std::size_t total = 0;
        for (std::size_t i = 0; i < level; ++i)
            total += rowBytes(i) * rows(i);
        return total;
    }
};

std::optional<DdsImage> readDds(const std::string& path);

}
