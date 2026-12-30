#pragma once

#include "physics/vector3.h"

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace beamng::torque {

std::string lowerCase(std::string text);
bool sameText(const std::string& a, const std::string& b);
double toNumber(const std::string& text);
bool toBool(const std::string& text);
std::string fromNumber(double value);
std::string fromVector(const Vector3& v);
std::vector<std::string> splitWords(const std::string& text);
std::vector<float> toFloats(const std::string& text);

class SimObject {
public:
    SimObject(int id, std::string className, std::string name) : id_(id), className_(std::move(className)), name_(std::move(name)) {}

    int id() const { return id_; }
    const std::string& className() const { return className_; }
    const std::string& name() const { return name_; }
    void rename(const std::string& name) { name_ = name; }

    bool has(const std::string& field) const;
    std::string get(const std::string& field, const std::string& fallback = {}) const;
    float number(const std::string& field, float fallback) const;
    bool flag(const std::string& field, bool fallback) const;
    Vector3 vector(const std::string& field, Vector3 fallback) const;
    std::vector<float> floats(const std::string& field) const;
    void set(const std::string& field, const std::string& value);
    void append(const std::string& field, const std::string& value);
    std::vector<std::string> all(const std::string& field) const;
    void inherit(const SimObject& parent);

    std::shared_ptr<SimObject> childNamed(const std::string& internalName) const;

    std::vector<std::shared_ptr<SimObject>> children;
    std::weak_ptr<SimObject> parent;
    std::string sourceFile;

private:
    int id_;
    std::string className_;
    std::string name_;
    std::multimap<std::string, std::string> fields_;
};

}
