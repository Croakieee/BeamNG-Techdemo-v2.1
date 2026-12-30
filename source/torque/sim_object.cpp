#include "torque/sim_object.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sstream>

namespace beamng::torque {

std::string lowerCase(std::string text)
{
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

bool sameText(const std::string& a, const std::string& b)
{
    return a.size() == b.size() && lowerCase(a) == lowerCase(b);
}

double toNumber(const std::string& text)
{
    if (sameText(text, "true"))
        return 1.0;
    return std::strtod(text.c_str(), nullptr);
}

bool toBool(const std::string& text)
{
    return toNumber(text) != 0.0;
}

std::string fromNumber(double value)
{
    char text[64];
    if (std::fabs(value) < 1.0e15 && value == std::floor(value))
        std::snprintf(text, sizeof text, "%.0f", value);
    else
        std::snprintf(text, sizeof text, "%.9g", value);
    return text;
}

std::string fromVector(const Vector3& v)
{
    return fromNumber(static_cast<double>(v.x)) + " " + fromNumber(static_cast<double>(v.y)) + " " + fromNumber(static_cast<double>(v.z));
}

std::vector<std::string> splitWords(const std::string& text)
{
    std::istringstream stream(text);
    std::vector<std::string> words;
    std::string word;
    while (stream >> word)
        words.push_back(word);
    return words;
}

std::vector<float> toFloats(const std::string& text)
{
    std::vector<float> values;
    for (const std::string& word : splitWords(text))
        values.push_back(static_cast<float>(toNumber(word)));
    return values;
}

bool SimObject::has(const std::string& field) const
{
    return fields_.count(lowerCase(field)) != 0;
}

std::string SimObject::get(const std::string& field, const std::string& fallback) const
{
    const auto found = fields_.find(lowerCase(field));
    return found == fields_.end() ? fallback : found->second;
}

float SimObject::number(const std::string& field, float fallback) const
{
    const std::string value = get(field);
    return value.empty() ? fallback : static_cast<float>(toNumber(value));
}

bool SimObject::flag(const std::string& field, bool fallback) const
{
    const std::string value = get(field);
    return value.empty() ? fallback : toBool(value);
}

Vector3 SimObject::vector(const std::string& field, Vector3 fallback) const
{
    const std::vector<float> values = floats(field);
    return values.size() < 3 ? fallback : Vector3{values[0], values[1], values[2]};
}

std::vector<float> SimObject::floats(const std::string& field) const
{
    return toFloats(get(field));
}

void SimObject::set(const std::string& field, const std::string& value)
{
    const std::string key = lowerCase(field);
    fields_.erase(key);
    fields_.emplace(key, value);
}

void SimObject::append(const std::string& field, const std::string& value)
{
    fields_.emplace(lowerCase(field), value);
}

std::vector<std::string> SimObject::all(const std::string& field) const
{
    std::vector<std::string> values;
    const auto range = fields_.equal_range(lowerCase(field));
    for (auto entry = range.first; entry != range.second; ++entry)
        values.push_back(entry->second);
    return values;
}

std::shared_ptr<SimObject> SimObject::childNamed(const std::string& internalName) const
{
    for (const std::shared_ptr<SimObject>& child : children) {
        if (sameText(child->get("internalName"), internalName))
            return child;
        if (const std::shared_ptr<SimObject> nested = child->childNamed(internalName))
            return nested;
    }
    return nullptr;
}

void SimObject::inherit(const SimObject& parent)
{
    fields_ = parent.fields_;
}

}
