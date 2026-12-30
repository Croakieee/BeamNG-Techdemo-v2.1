#include "physics/node_broadphase.h"

#include "physics/spatial_tree.h"

#include <algorithm>
#include <numeric>

namespace beamng {

namespace {

constexpr float kAxisPreference = 1.5f;

}

void NodeBroadphase::clear()
{
    references_.clear();
    positions_.clear();
}

void NodeBroadphase::add(const NodeReference& reference, const Vector3& worldPosition)
{
    references_.push_back(reference);
    positions_.push_back(worldPosition);
}

void NodeBroadphase::chooseAxis()
{
    Bounds all{positions_.front(), positions_.front()};
    for (const Vector3& position : positions_)
        all.include({position, position});
    const Vector3 size = all.maximum - all.minimum;
    const float current = alongX_ ? size.x : size.y;
    const float other = alongX_ ? size.y : size.x;
    if (order_.size() == positions_.size() && other <= current * kAxisPreference)
        return;
    alongX_ = size.x > size.y;
    order_.resize(positions_.size());
    std::iota(order_.begin(), order_.end(), 0);
    std::sort(order_.begin(), order_.end(), [this](int a, int b) {
        return alongX_ ? positions_[a].x < positions_[b].x : positions_[a].y < positions_[b].y;
    });
}

void NodeBroadphase::sortAlongAxis()
{
    const auto key = [this](const Vector3& position) { return alongX_ ? position.x : position.y; };
    sorted_.resize(order_.size());
    for (std::size_t i = 0; i < order_.size(); ++i) {
        const int index = order_[i];
        const Vector3 position = positions_[index];
        std::size_t place = i;
        for (; place > 0 && key(sorted_[place - 1]) > key(position); --place) {
            sorted_[place] = sorted_[place - 1];
            order_[place] = order_[place - 1];
        }
        sorted_[place] = position;
        order_[place] = index;
    }
}

void NodeBroadphase::build()
{
    if (positions_.empty()) {
        order_.clear();
        sorted_.clear();
        return;
    }
    chooseAxis();
    sortAlongAxis();
}

void NodeBroadphase::query(const Vector3& a, const Vector3& b, const Vector3& c, float margin,
                           std::vector<NodeReference>& found) const
{
    thread_local std::vector<int> indices;
    Bounds area{a, a};
    area.include({b, b});
    area.include({c, c});
    const Vector3 border{margin, margin, margin};
    area.minimum -= border;
    area.maximum += border;

    const float start = alongX_ ? area.minimum.x : area.minimum.y;
    const float end = alongX_ ? area.maximum.x : area.maximum.y;
    auto entry = std::partition_point(sorted_.begin(), sorted_.end(), [&](const Vector3& position) {
        return (alongX_ ? position.x : position.y) < start;
    });
    const auto last = std::partition_point(entry, sorted_.end(), [&](const Vector3& position) {
        return (alongX_ ? position.x : position.y) <= end;
    });
    if (indices.size() < sorted_.size())
        indices.resize(sorted_.size());
    std::size_t count = 0;
    auto index = order_.begin() + (entry - sorted_.begin());
    for (; entry != last; ++entry, ++index) {
        const int inside = static_cast<int>(entry->x >= area.minimum.x) & static_cast<int>(entry->x <= area.maximum.x)
                         & static_cast<int>(entry->y >= area.minimum.y) & static_cast<int>(entry->y <= area.maximum.y)
                         & static_cast<int>(entry->z >= area.minimum.z) & static_cast<int>(entry->z <= area.maximum.z);
        indices[count] = *index;
        count += static_cast<std::size_t>(inside);
    }

    const auto foundEnd = indices.begin() + static_cast<std::ptrdiff_t>(count);
    std::sort(indices.begin(), foundEnd);
    found.clear();
    for (auto it = indices.begin(); it != foundEnd; ++it)
        found.push_back(references_[static_cast<std::size_t>(*it)]);
}

}
