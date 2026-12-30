#include "physics/spatial_tree.h"

#include <algorithm>
#include <numeric>

namespace beamng {

namespace {

constexpr int kLeafSize = 4;
constexpr int kStackSize = 64;

float axisCenter(const Bounds& bounds, int axis)
{
    switch (axis) {
    case 0:
        return bounds.minimum.x + bounds.maximum.x;
    case 1:
        return bounds.minimum.y + bounds.maximum.y;
    default:
        return bounds.minimum.z + bounds.maximum.z;
    }
}

int widestAxis(const Bounds& bounds)
{
    const Vector3 size = bounds.maximum - bounds.minimum;
    if (size.x >= size.y && size.x >= size.z)
        return 0;
    return size.y >= size.z ? 1 : 2;
}

}

void Bounds::include(const Bounds& other)
{
    minimum = {std::min(minimum.x, other.minimum.x), std::min(minimum.y, other.minimum.y), std::min(minimum.z, other.minimum.z)};
    maximum = {std::max(maximum.x, other.maximum.x), std::max(maximum.y, other.maximum.y), std::max(maximum.z, other.maximum.z)};
}

bool Bounds::overlaps(const Bounds& other) const
{
    return minimum.x <= other.maximum.x && maximum.x >= other.minimum.x
        && minimum.y <= other.maximum.y && maximum.y >= other.minimum.y
        && minimum.z <= other.maximum.z && maximum.z >= other.minimum.z;
}

void SpatialTree::build(const std::vector<Bounds>& items)
{
    bounds_ = items;
    branches_.clear();
    order_.resize(items.size());
    std::iota(order_.begin(), order_.end(), 0);
    if (!items.empty())
        split(items, 0, static_cast<int>(items.size()));
}

int SpatialTree::split(const std::vector<Bounds>& items, int first, int count)
{
    const int index = static_cast<int>(branches_.size());
    branches_.emplace_back();

    Branch branch;
    branch.first = first;
    branch.count = count;
    branch.bounds = items[order_[first]];
    for (int i = first + 1; i < first + count; ++i)
        branch.bounds.include(items[order_[i]]);

    if (count > kLeafSize) {
        const int axis = widestAxis(branch.bounds);
        const int half = count / 2;
        const auto begin = order_.begin() + first;
        std::nth_element(begin, begin + half, begin + count, [&](int a, int b) {
            return axisCenter(items[a], axis) < axisCenter(items[b], axis);
        });
        branch.left = split(items, first, half);
        branch.right = split(items, first + half, count - half);
    }
    branches_[index] = branch;
    return index;
}

void SpatialTree::query(const Bounds& area, std::vector<int>& found) const
{
    found.clear();
    if (branches_.empty())
        return;

    int stack[kStackSize];
    int depth = 0;
    stack[depth++] = 0;
    while (depth > 0) {
        const Branch& branch = branches_[stack[--depth]];
        if (!branch.bounds.overlaps(area))
            continue;
        if (branch.left >= 0) {
            stack[depth++] = branch.right;
            stack[depth++] = branch.left;
            continue;
        }
        for (int i = branch.first; i < branch.first + branch.count; ++i) {
            if (bounds_[order_[i]].overlaps(area))
                found.push_back(order_[i]);
        }
    }
    std::sort(found.begin(), found.end());
}

}
