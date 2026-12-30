#include "audio/vorbis_decoder.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <utility>

namespace beamng {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr std::size_t kPageHeader = 27;
constexpr int kNoEntry = -1;

struct DecodingError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

void require(bool condition, const char* problem)
{
    if (!condition)
        throw DecodingError(problem);
}

struct PacketEnd : std::exception {};

class BitReader {
public:
    explicit BitReader(const std::string& packet) : packet_(packet) {}

    std::uint32_t read(int count)
    {
        std::uint32_t value = 0;
        for (int i = 0; i < count; ++i)
            value |= static_cast<std::uint32_t>(bit()) << i;
        return value;
    }

    int integer(int count) { return static_cast<int>(read(count)); }
    bool flag() { return bit() != 0; }

    int bit()
    {
        const std::size_t byte = position_ >> 3;
        if (byte >= packet_.size())
            throw PacketEnd{};
        const int value = (static_cast<unsigned char>(packet_[byte]) >> (position_ & 7)) & 1;
        ++position_;
        return value;
    }

private:
    const std::string& packet_;
    std::size_t position_ = 0;
};

int bitLength(std::uint32_t value)
{
    int length = 0;
    for (; value != 0; value >>= 1)
        ++length;
    return length;
}

struct Stream {
    std::vector<std::string> packets;
    std::int64_t frames = 0;
};

Stream splitPages(const std::string& file)
{
    Stream stream;
    std::string packet;
    std::size_t at = 0;
    while (at + kPageHeader <= file.size() && file.compare(at, 4, "OggS") == 0) {
        std::int64_t position = 0;
        std::memcpy(&position, file.data() + at + 6, sizeof position);
        const auto segments = static_cast<unsigned char>(file[at + 26]);
        std::size_t data = at + kPageHeader + segments;
        require(data <= file.size(), "broken page");
        for (std::size_t i = 0; i < segments; ++i) {
            const auto size = static_cast<unsigned char>(file[at + kPageHeader + i]);
            require(data + size <= file.size(), "broken page");
            packet.append(file, data, size);
            data += size;
            if (size < 255)
                stream.packets.push_back(std::exchange(packet, {}));
        }
        if (position >= 0)
            stream.frames = position;
        at = data;
    }
    return stream;
}

float unpackFloat(std::uint32_t bits)
{
    const auto mantissa = static_cast<double>(bits & 0x1fffffu);
    const int exponent = static_cast<int>((bits & 0x7fe00000u) >> 21) - 788;
    return static_cast<float>(std::ldexp((bits & 0x80000000u) != 0 ? -mantissa : mantissa, exponent));
}

class Codebook {
public:
    explicit Codebook(BitReader& bits)
    {
        require(bits.read(24) == 0x564342u, "broken codebook");
        dimensions_ = bits.integer(16);
        const int entries = bits.integer(24);
        std::vector<int> lengths(static_cast<std::size_t>(entries), 0);
        if (bits.flag()) {
            int length = bits.integer(5) + 1;
            for (int entry = 0; entry < entries; ++length) {
                const int count = bits.integer(bitLength(static_cast<std::uint32_t>(entries - entry)));
                require(entry + count <= entries, "broken codebook");
                std::fill_n(lengths.begin() + entry, count, length);
                entry += count;
            }
        } else {
            const bool sparse = bits.flag();
            for (int& length : lengths) {
                if (!sparse || bits.flag())
                    length = bits.integer(5) + 1;
            }
        }
        buildTree(lengths);
        readVectors(bits, entries);
    }

    int dimensions() const { return dimensions_; }
    const float* vector(int entry) const { return vectors_.data() + entry * dimensions_; }
    bool hasVectors() const { return !vectors_.empty(); }

    int decode(BitReader& bits) const
    {
        int node = 0;
        do {
            node = nodes_[static_cast<std::size_t>(node)][static_cast<std::size_t>(bits.bit())];
            require(node != 0, "broken code");
        } while (node > 0);
        return -node - 1;
    }

private:
    void buildTree(const std::vector<int>& lengths)
    {
        nodes_.assign(1, {0, 0});
        std::array<std::uint32_t, 33> available{};
        bool first = true;
        for (std::size_t entry = 0; entry < lengths.size(); ++entry) {
            const int length = lengths[entry];
            if (length == 0)
                continue;
            std::uint32_t code = 0;
            if (std::exchange(first, false)) {
                for (int i = 1; i <= length; ++i)
                    available[static_cast<std::size_t>(i)] = 1u << (32 - i);
            } else {
                int depth = length;
                while (depth > 0 && available[static_cast<std::size_t>(depth)] == 0)
                    --depth;
                require(depth > 0, "broken codebook");
                code = std::exchange(available[static_cast<std::size_t>(depth)], 0u);
                for (int i = length; i > depth; --i)
                    available[static_cast<std::size_t>(i)] = code + (1u << (32 - i));
            }
            addCode(code, length, static_cast<int>(entry));
        }
    }

    void addCode(std::uint32_t code, int length, int entry)
    {
        std::size_t node = 0;
        for (int i = 0; i < length; ++i) {
            const std::size_t branch = (code >> (31 - i)) & 1u;
            if (i + 1 == length) {
                nodes_[node][branch] = -entry - 1;
                return;
            }
            if (nodes_[node][branch] == 0) {
                nodes_[node][branch] = static_cast<int>(nodes_.size());
                nodes_.push_back({0, 0});
            }
            node = static_cast<std::size_t>(nodes_[node][branch]);
        }
    }

    void readVectors(BitReader& bits, int entries)
    {
        const int lookup = bits.integer(4);
        require(lookup <= 2, "unknown codebook");
        if (lookup == 0)
            return;
        const float minimum = unpackFloat(bits.read(32));
        const float step = unpackFloat(bits.read(32));
        const int valueBits = bits.integer(4) + 1;
        const bool sequential = bits.flag();
        int count = entries * dimensions_;
        if (lookup == 1) {
            count = 0;
            while (std::pow(static_cast<double>(count + 1), dimensions_) <= static_cast<double>(entries))
                ++count;
        }
        std::vector<float> values;
        for (int i = 0; i < count; ++i)
            values.push_back(static_cast<float>(bits.read(valueBits)));
        for (int entry = 0; entry < entries; ++entry) {
            float last = 0.0f;
            int divisor = 1;
            for (int i = 0; i < dimensions_; ++i) {
                const int offset = lookup == 1 ? entry / divisor % count : entry * dimensions_ + i;
                const float value = values[static_cast<std::size_t>(offset)] * step + minimum + last;
                vectors_.push_back(value);
                if (sequential)
                    last = value;
                divisor = std::min(divisor * std::max(count, 1), entries);
            }
        }
    }

    int dimensions_ = 0;
    std::vector<std::array<int, 2>> nodes_;
    std::vector<float> vectors_;
};

struct FloorClass {
    int dimensions = 0;
    int subclassBits = 0;
    int masterBook = 0;
    std::array<int, 8> books{};
};

class Floor {
public:
    explicit Floor(BitReader& bits)
    {
        require(bits.read(16) == 1, "unsupported floor");
        partitions_.resize(bits.read(5));
        int classCount = 0;
        for (int& partition : partitions_) {
            partition = bits.integer(4);
            classCount = std::max(classCount, partition + 1);
        }
        for (int i = 0; i < classCount; ++i) {
            FloorClass group;
            group.dimensions = bits.integer(3) + 1;
            group.subclassBits = bits.integer(2);
            if (group.subclassBits > 0)
                group.masterBook = bits.integer(8);
            for (int book = 0; book < (1 << group.subclassBits); ++book)
                group.books[static_cast<std::size_t>(book)] = bits.integer(8) - 1;
            classes_.push_back(group);
        }
        multiplier_ = bits.integer(2) + 1;
        const int rangeBits = bits.integer(4);
        places_ = {0, 1 << rangeBits};
        for (const int partition : partitions_) {
            for (int i = 0; i < classes_[static_cast<std::size_t>(partition)].dimensions; ++i)
                places_.push_back(bits.integer(rangeBits));
        }
        order_.resize(places_.size());
        for (std::size_t i = 0; i < order_.size(); ++i)
            order_[i] = i;
        std::sort(order_.begin(), order_.end(), [&](std::size_t a, std::size_t b) { return places_[a] < places_[b]; });
    }

    bool decode(BitReader& bits, const std::vector<Codebook>& books, std::vector<float>& curve, int size) const
    {
        constexpr std::array<int, 4> kRanges{256, 128, 86, 64};
        if (!bits.flag())
            return false;
        const int range = kRanges[static_cast<std::size_t>(multiplier_ - 1)];
        std::vector<int> heights{bits.integer(bitLength(static_cast<std::uint32_t>(range - 1))), bits.integer(bitLength(static_cast<std::uint32_t>(range - 1)))};
        for (const int partition : partitions_) {
            const FloorClass& group = classes_[static_cast<std::size_t>(partition)];
            int selector = group.subclassBits > 0 ? books[static_cast<std::size_t>(group.masterBook)].decode(bits) : 0;
            for (int i = 0; i < group.dimensions; ++i) {
                const int book = group.books[static_cast<std::size_t>(selector & ((1 << group.subclassBits) - 1))];
                selector >>= group.subclassBits;
                heights.push_back(book >= 0 ? books[static_cast<std::size_t>(book)].decode(bits) : 0);
            }
        }
        draw(heights, range, curve, size);
        return true;
    }

private:
    static int pointAt(int x0, int y0, int x1, int y1, int x)
    {
        const int offset = std::abs(y1 - y0) * (x - x0) / (x1 - x0);
        return y1 < y0 ? y0 - offset : y0 + offset;
    }

    void draw(std::vector<int>& heights, int range, std::vector<float>& curve, int size) const
    {
        std::vector<bool> used(heights.size(), true);
        for (std::size_t i = 2; i < heights.size(); ++i) {
            std::size_t low = 0;
            std::size_t high = 1;
            for (std::size_t j = 0; j < i; ++j) {
                if (places_[j] < places_[i] && places_[j] > places_[low])
                    low = j;
                if (places_[j] > places_[i] && places_[j] < places_[high])
                    high = j;
            }
            const int predicted = pointAt(places_[low], heights[low], places_[high], heights[high], places_[i]);
            const int value = heights[i];
            const int above = range - predicted;
            const int room = std::min(above, predicted) * 2;
            if (value == 0) {
                used[i] = false;
                heights[i] = predicted;
                continue;
            }
            used[low] = true;
            used[high] = true;
            if (value >= room)
                heights[i] = above > predicted ? value : predicted - value + above - 1;
            else
                heights[i] = value % 2 != 0 ? predicted - (value + 1) / 2 : predicted + value / 2;
        }
        curve.assign(static_cast<std::size_t>(size), 0.0f);
        int fromX = 0;
        int fromY = heights[order_[0]] * multiplier_;
        for (std::size_t i = 1; i < order_.size(); ++i) {
            const std::size_t point = order_[i];
            if (!used[point])
                continue;
            const int toX = places_[point];
            const int toY = heights[point] * multiplier_;
            drawLine(curve, size, fromX, fromY, toX, toY);
            fromX = toX;
            fromY = toY;
        }
        drawLine(curve, size, fromX, fromY, std::max(size, fromX + 1), fromY);
    }

    static void drawLine(std::vector<float>& curve, int size, int x0, int y0, int x1, int y1)
    {
        for (int x = x0; x < std::min(x1, size); ++x)
            curve[static_cast<std::size_t>(x)] = loudness(pointAt(x0, y0, x1, y1, x));
    }

    static float loudness(int step)
    {
        constexpr double kDecibelsPerStep = 0.546875;
        return static_cast<float>(std::pow(10.0, (std::clamp(step, 0, 255) - 255) * kDecibelsPerStep / 20.0));
    }

    std::vector<int> partitions_;
    std::vector<FloorClass> classes_;
    std::vector<int> places_;
    std::vector<std::size_t> order_;
    int multiplier_ = 1;
};

class Residue {
public:
    explicit Residue(BitReader& bits)
    {
        kind_ = bits.integer(16);
        require(kind_ <= 2, "unknown residue");
        begin_ = bits.integer(24);
        end_ = bits.integer(24);
        partitionSize_ = bits.integer(24) + 1;
        const int classifications = bits.integer(6) + 1;
        classBook_ = bits.integer(8);
        std::vector<int> cascades;
        for (int i = 0; i < classifications; ++i) {
            const int low = bits.integer(3);
            cascades.push_back(low | (bits.flag() ? bits.integer(5) << 3 : 0));
        }
        for (const int cascade : cascades) {
            std::array<int, 8> books{};
            for (int pass = 0; pass < 8; ++pass)
                books[static_cast<std::size_t>(pass)] = (cascade >> pass & 1) != 0 ? bits.integer(8) : kNoEntry;
            books_.push_back(books);
        }
    }

    void decode(BitReader& bits, const std::vector<Codebook>& books, std::vector<std::vector<float>*> channels, const std::vector<bool>& silent, int size) const
    {
        if (std::all_of(silent.begin(), silent.end(), [](bool value) { return value; }))
            return;
        if (kind_ != 2) {
            decodeChannels(bits, books, channels, silent, size);
            return;
        }
        const std::size_t count = channels.size();
        std::vector<float> joined(static_cast<std::size_t>(size) * count, 0.0f);
        decodeChannels(bits, books, {&joined}, {false}, size * static_cast<int>(count));
        for (std::size_t i = 0; i < joined.size(); ++i)
            (*channels[i % count])[i / count] = joined[i];
    }

private:
    void decodeChannels(BitReader& bits, const std::vector<Codebook>& books, const std::vector<std::vector<float>*>& channels, const std::vector<bool>& silent,
                        int size) const
    {
        const int begin = std::min(begin_, size);
        const int partitions = (std::min(end_, size) - begin) / partitionSize_;
        const Codebook& classBook = books[static_cast<std::size_t>(classBook_)];
        const int perCode = classBook.dimensions();
        const auto kinds = static_cast<int>(books_.size());
        std::vector<std::vector<int>> classes(channels.size(), std::vector<int>(static_cast<std::size_t>(partitions + perCode), 0));
        try {
            for (std::size_t pass = 0; pass < 8; ++pass) {
                for (int partition = 0; partition < partitions; ++partition) {
                    if (pass == 0 && partition % perCode == 0)
                        readClasses(bits, classBook, classes, silent, partition, kinds);
                    for (std::size_t channel = 0; channel < channels.size(); ++channel) {
                        const int book = books_[static_cast<std::size_t>(classes[channel][static_cast<std::size_t>(partition)])][pass];
                        if (!silent[channel] && book != kNoEntry)
                            addPartition(bits, books[static_cast<std::size_t>(book)], *channels[channel], begin + partition * partitionSize_);
                    }
                }
            }
        } catch (const PacketEnd&) {
        }
    }

    static void readClasses(BitReader& bits, const Codebook& book, std::vector<std::vector<int>>& classes, const std::vector<bool>& silent, int partition, int kinds)
    {
        for (std::size_t channel = 0; channel < classes.size(); ++channel) {
            if (silent[channel])
                continue;
            int code = book.decode(bits);
            for (int i = book.dimensions() - 1; i >= 0; --i) {
                classes[channel][static_cast<std::size_t>(partition + i)] = code % kinds;
                code /= kinds;
            }
        }
    }

    void addPartition(BitReader& bits, const Codebook& book, std::vector<float>& values, int offset) const
    {
        require(book.hasVectors(), "broken residue");
        const int dimensions = book.dimensions();
        const int stride = kind_ == 0 ? partitionSize_ / dimensions : 1;
        const int vectors = partitionSize_ / dimensions;
        for (int i = 0; i < vectors; ++i) {
            const float* vector = book.vector(book.decode(bits));
            const int start = kind_ == 0 ? i : i * dimensions;
            for (int j = 0; j < dimensions; ++j)
                values[static_cast<std::size_t>(offset + start + j * stride)] += vector[j];
        }
    }

    int kind_ = 0;
    int begin_ = 0;
    int end_ = 0;
    int partitionSize_ = 1;
    int classBook_ = 0;
    std::vector<std::array<int, 8>> books_;
};

struct Coupling {
    std::size_t magnitude = 0;
    std::size_t angle = 0;
};

struct Submap {
    std::size_t floor = 0;
    std::size_t residue = 0;
};

struct Mapping {
    std::vector<Coupling> couplings;
    std::vector<std::size_t> submapOfChannel;
    std::vector<Submap> submaps;
};

struct Mode {
    bool longBlock = false;
    std::size_t mapping = 0;
};

class InverseTransform {
public:
    explicit InverseTransform(int blockSize) : half_(static_cast<std::size_t>(blockSize) / 2), twiddles_(half_ / 2), turns_(half_ / 2), work_(half_ / 2), turned_(half_)
    {
        for (std::size_t i = 0; i < twiddles_.size(); ++i) {
            twiddles_[i] = std::polar(1.0, -kPi * (static_cast<double>(i) + 0.25) / static_cast<double>(half_));
            turns_[i] = std::polar(1.0, -kPi * static_cast<double>(i) / static_cast<double>(half_));
        }
    }

    void run(const std::vector<float>& spectrum, std::vector<float>& output)
    {
        const std::size_t quarter = half_ / 2;
        for (std::size_t i = 0; i < quarter; ++i)
            work_[i] = std::complex<double>(spectrum[2 * i], spectrum[half_ - 1 - 2 * i]) * twiddles_[i];
        transform();
        for (std::size_t i = 0; i < quarter; ++i) {
            const std::complex<double> value = work_[i] * turns_[i];
            turned_[2 * i] = static_cast<float>(value.real());
            turned_[half_ - 1 - 2 * i] = static_cast<float>(-value.imag());
        }
        output.resize(half_ * 2);
        for (std::size_t i = 0; i < quarter; ++i) {
            output[i] = turned_[i + quarter];
            output[3 * quarter + i] = -turned_[i];
        }
        for (std::size_t i = 0; i < half_; ++i)
            output[quarter + i] = -turned_[half_ - 1 - i];
    }

private:
    void transform()
    {
        const std::size_t size = work_.size();
        for (std::size_t i = 1, j = 0; i < size; ++i) {
            std::size_t bit = size >> 1;
            for (; (j & bit) != 0; bit >>= 1)
                j ^= bit;
            j ^= bit;
            if (i < j)
                std::swap(work_[i], work_[j]);
        }
        for (std::size_t length = 2; length <= size; length *= 2) {
            const std::complex<double> step = std::polar(1.0, -2.0 * kPi / static_cast<double>(length));
            for (std::size_t start = 0; start < size; start += length) {
                std::complex<double> factor = 1.0;
                for (std::size_t i = start; i < start + length / 2; ++i) {
                    const std::complex<double> odd = work_[i + length / 2] * factor;
                    work_[i + length / 2] = work_[i] - odd;
                    work_[i] += odd;
                    factor *= step;
                }
            }
        }
    }

    std::size_t half_;
    std::vector<std::complex<double>> twiddles_;
    std::vector<std::complex<double>> turns_;
    std::vector<std::complex<double>> work_;
    std::vector<float> turned_;
};

class Decoder {
public:
    explicit Decoder(const std::vector<std::string>& packets)
    {
        require(packets.size() > 3, "too few packets");
        readIdentification(packets[0]);
        readSetup(packets[2]);
        overlap_.assign(channels_, {});
        result_.channels = static_cast<int>(channels_);
        for (std::size_t i = 3; i < packets.size(); ++i) {
            try {
                readAudio(packets[i]);
            } catch (const PacketEnd&) {
            }
        }
    }

    SoundData take() { return std::move(result_); }

private:
    static BitReader open(const std::string& packet, char kind)
    {
        require(packet.size() > 7 && packet[0] == kind && packet.compare(1, 6, "vorbis") == 0, "broken header");
        BitReader bits(packet);
        bits.read(32);
        bits.read(24);
        return bits;
    }

    void readIdentification(const std::string& packet)
    {
        BitReader bits = open(packet, 1);
        require(bits.read(32) == 0, "unknown version");
        channels_ = bits.read(8);
        result_.sampleRate = bits.integer(32);
        for (int i = 0; i < 3; ++i)
            bits.read(32);
        blockSizes_ = {1 << bits.integer(4), 0};
        blockSizes_[1] = 1 << bits.integer(4);
        require(channels_ > 0 && result_.sampleRate > 0 && blockSizes_[0] >= 64 && blockSizes_[1] >= blockSizes_[0], "broken header");
        for (const int size : blockSizes_)
            transforms_.emplace_back(size);
    }

    void readSetup(const std::string& packet)
    {
        BitReader bits = open(packet, 5);
        for (std::uint32_t i = 0, count = bits.read(8) + 1; i < count; ++i)
            books_.emplace_back(bits);
        for (std::uint32_t i = 0, count = bits.read(6) + 1; i < count; ++i)
            require(bits.read(16) == 0, "broken header");
        for (std::uint32_t i = 0, count = bits.read(6) + 1; i < count; ++i)
            floors_.emplace_back(bits);
        for (std::uint32_t i = 0, count = bits.read(6) + 1; i < count; ++i)
            residues_.emplace_back(bits);
        for (std::uint32_t i = 0, count = bits.read(6) + 1; i < count; ++i)
            mappings_.push_back(readMapping(bits));
        for (std::uint32_t i = 0, count = bits.read(6) + 1; i < count; ++i) {
            Mode mode;
            mode.longBlock = bits.flag();
            require(bits.read(32) == 0, "broken mode");
            mode.mapping = bits.read(8);
            modes_.push_back(mode);
        }
    }

    Mapping readMapping(BitReader& bits) const
    {
        Mapping mapping;
        require(bits.read(16) == 0, "unknown mapping");
        mapping.submaps.resize(bits.flag() ? bits.read(4) + 1 : 1);
        if (bits.flag()) {
            const int size = bitLength(channels_ - 1);
            mapping.couplings.resize(bits.read(8) + 1);
            for (Coupling& coupling : mapping.couplings) {
                coupling.magnitude = bits.read(size);
                coupling.angle = bits.read(size);
                require(coupling.magnitude < channels_ && coupling.angle < channels_, "broken mapping");
            }
        }
        require(bits.read(2) == 0, "broken mapping");
        mapping.submapOfChannel.assign(channels_, 0);
        if (mapping.submaps.size() > 1) {
            for (std::size_t& submap : mapping.submapOfChannel)
                submap = bits.read(4);
        }
        for (Submap& submap : mapping.submaps) {
            bits.read(8);
            submap.floor = bits.read(8);
            submap.residue = bits.read(8);
            require(submap.floor < floors_.size() && submap.residue < residues_.size(), "broken mapping");
        }
        return mapping;
    }

    void readAudio(const std::string& packet)
    {
        BitReader bits(packet);
        if (bits.flag())
            return;
        const Mode& mode = modes_.at(bits.read(bitLength(static_cast<std::uint32_t>(modes_.size() - 1))));
        const bool previousLong = mode.longBlock && bits.flag();
        const bool nextLong = mode.longBlock && bits.flag();
        const Mapping& mapping = mappings_.at(mode.mapping);
        const int size = blockSizes_[mode.longBlock ? 1 : 0];
        const auto half = static_cast<std::size_t>(size / 2);

        std::vector<std::vector<float>> curves(channels_);
        std::vector<bool> silent(channels_);
        for (std::size_t channel = 0; channel < channels_; ++channel)
            silent[channel] = !floors_[mapping.submaps[mapping.submapOfChannel[channel]].floor].decode(bits, books_, curves[channel], size / 2);
        const std::vector<bool> withoutCurve = silent;
        for (const Coupling& coupling : mapping.couplings) {
            if (!silent[coupling.magnitude] || !silent[coupling.angle])
                silent[coupling.magnitude] = silent[coupling.angle] = false;
        }
        std::vector<std::vector<float>> spectra(channels_, std::vector<float>(half, 0.0f));
        for (std::size_t submap = 0; submap < mapping.submaps.size(); ++submap) {
            std::vector<std::vector<float>*> chosen;
            std::vector<bool> chosenSilent;
            for (std::size_t channel = 0; channel < channels_; ++channel) {
                if (mapping.submapOfChannel[channel] != submap)
                    continue;
                chosen.push_back(&spectra[channel]);
                chosenSilent.push_back(silent[channel]);
            }
            if (!chosen.empty())
                residues_[mapping.submaps[submap].residue].decode(bits, books_, chosen, chosenSilent, size / 2);
        }
        for (auto coupling = mapping.couplings.rbegin(); coupling != mapping.couplings.rend(); ++coupling)
            separate(spectra[coupling->magnitude], spectra[coupling->angle]);
        std::vector<std::vector<float>> blocks(channels_);
        for (std::size_t channel = 0; channel < channels_; ++channel) {
            for (std::size_t i = 0; i < half; ++i)
                spectra[channel][i] *= withoutCurve[channel] ? 0.0f : curves[channel][i];
            transforms_[mode.longBlock ? 1 : 0].run(spectra[channel], blocks[channel]);
            applyWindow(blocks[channel], mode.longBlock, previousLong, nextLong);
        }
        append(blocks, half);
    }

    static void separate(std::vector<float>& magnitudes, std::vector<float>& angles)
    {
        for (std::size_t i = 0; i < magnitudes.size(); ++i) {
            const float magnitude = magnitudes[i];
            const float angle = angles[i];
            if (magnitude > 0.0f) {
                magnitudes[i] = angle > 0.0f ? magnitude : magnitude + angle;
                angles[i] = angle > 0.0f ? magnitude - angle : magnitude;
            } else {
                magnitudes[i] = angle > 0.0f ? magnitude : magnitude - angle;
                angles[i] = angle > 0.0f ? magnitude + angle : magnitude;
            }
        }
    }

    void applyWindow(std::vector<float>& block, bool longBlock, bool previousLong, bool nextLong) const
    {
        const auto slope = [](std::size_t position, std::size_t length) {
            const double inner = std::sin((static_cast<double>(position) + 0.5) / static_cast<double>(length) * kPi / 2.0);
            return static_cast<float>(std::sin(kPi / 2.0 * inner * inner));
        };
        const std::size_t half = block.size() / 2;
        const std::size_t rising = static_cast<std::size_t>(blockSizes_[longBlock && previousLong ? 1 : 0]) / 2;
        const std::size_t falling = static_cast<std::size_t>(blockSizes_[longBlock && nextLong ? 1 : 0]) / 2;
        const std::size_t riseStart = (half - rising) / 2;
        const std::size_t fallStart = half + (half - falling) / 2;
        for (std::size_t i = 0; i < half; ++i)
            block[i] *= i < riseStart ? 0.0f : i < riseStart + rising ? slope(i - riseStart, rising) : 1.0f;
        for (std::size_t i = half; i < block.size(); ++i)
            block[i] *= i < fallStart ? 1.0f : i < fallStart + falling ? slope(fallStart + falling - 1 - i, falling) : 0.0f;
    }

    void append(const std::vector<std::vector<float>>& blocks, std::size_t half)
    {
        const std::size_t previous = overlap_[0].size();
        if (previous > 0) {
            const std::size_t count = (previous + half) / 2;
            const std::size_t skipped = previous > half ? 0 : (half - previous) / 2;
            const std::size_t delay = previous > half ? (previous - half) / 2 : 0;
            for (std::size_t i = 0; i < count; ++i) {
                for (std::size_t channel = 0; channel < channels_; ++channel) {
                    const float before = i < previous ? overlap_[channel][i] : 0.0f;
                    const float after = i >= delay ? blocks[channel][i - delay + skipped] : 0.0f;
                    result_.samples.push_back(before + after);
                }
            }
        }
        for (std::size_t channel = 0; channel < channels_; ++channel)
            overlap_[channel].assign(blocks[channel].begin() + static_cast<std::ptrdiff_t>(half), blocks[channel].end());
    }

    SoundData result_;
    std::size_t channels_ = 0;
    std::array<int, 2> blockSizes_{};
    std::vector<InverseTransform> transforms_;
    std::vector<Codebook> books_;
    std::vector<Floor> floors_;
    std::vector<Residue> residues_;
    std::vector<Mapping> mappings_;
    std::vector<Mode> modes_;
    std::vector<std::vector<float>> overlap_;
};

}

std::optional<SoundData> decodeVorbis(const std::string& file)
{
    try {
        const Stream stream = splitPages(file);
        SoundData sound = Decoder(stream.packets).take();
        const auto wanted = static_cast<std::size_t>(std::max<std::int64_t>(stream.frames, 0)) * static_cast<std::size_t>(sound.channels);
        if (wanted > 0 && wanted < sound.samples.size())
            sound.samples.resize(wanted);
        return sound;
    } catch (const std::exception&) {
        return std::nullopt;
    }
}

}
