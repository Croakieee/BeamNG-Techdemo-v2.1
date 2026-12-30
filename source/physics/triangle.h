#pragma once

#include "physics/vector3.h"

namespace beamng {

constexpr int kNoPressureGroup = -1;
constexpr int kMaxSearchRange = 41;

enum class TriangleState {
    Active = 0,
    Broken = 1,
    NonCollidable = 2,
};

struct CollisionTriangle {
    int node1 = 0;
    int node2 = 0;
    int node3 = 0;
    Vector3 normal;
    float inverseDoubleArea = 0.0f;
    float dragCoefficient = 0.0f;
    int pressureGroup = kNoPressureGroup;
    int groundModel = 0;
    TriangleState state = TriangleState::Active;
    TriangleState initialState = TriangleState::Active;

    int searchRange = 1;
    int stepsUntilSearch = 0;
};

struct TriangleDescription {
    int node1 = 0;
    int node2 = 0;
    int node3 = 0;
    float dragCoefficient = 0.0f;
    float pressure = -1.0f;
    int pressureGroup = kNoPressureGroup;
    TriangleState state = TriangleState::Active;
    int groundModel = 0;
};

struct PressureGroup {
    float pressure = 0.0f;
    float airPressure = 0.0f;
    float waterPressure = 0.0f;
    float pressureWork = 0.0f;
    float doubleArea = 0.0f;
    float initialDoubleArea = 0.0f;
    float initialPressure = 0.0f;
};

struct TriangleReaction {
    Vector3 force;
    float weight1 = 0.0f;
    float weight2 = 0.0f;
    float weight3 = 0.0f;
    int triangle = 0;
};

struct TriangleHit {
    int triangle = 0;
    int object = 0;
    int node = 0;
    float weight2 = 0.0f;
    float weight3 = 0.0f;
    float distance = 0.0f;
};

}
