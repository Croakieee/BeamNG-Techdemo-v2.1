#pragma once

#include "engine/beam_engine.h"
#include "torque/sim_object.h"

#include <set>
#include <string>

namespace beamng {

class Trigger {
public:
    explicit Trigger(const torque::SimObject& object);

    void update(BeamEngine& engine, float frameTime);
    const std::string& name() const { return name_; }

private:
    enum class Shape { Sphere, Box };
    enum class Mode { Contains, Overlaps };

    bool holds(const Bounds& bounds) const;
    bool holdsInSphere(const Bounds& bounds) const;
    bool holdsInBox(const Bounds& bounds) const;
    void report(BeamEngine& engine, const Vehicle& vehicle, const char* event) const;

    int id_ = 0;
    std::string name_;
    std::string function_;
    Shape shape_ = Shape::Sphere;
    Mode mode_ = Mode::Contains;
    Vector3 position_;
    Vector3 scale_;
    Matrix3 rotation_;
    float force_ = 0.0f;
    float tickPeriod_ = 0.1f;
    float untilTick_ = 0.0f;
    bool ticking_ = false;
    std::set<int> inside_;
};

}
