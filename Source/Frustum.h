#pragma once
#include <glm/glm.hpp>
#include <array>
#include "AABB.h"

enum class FrustumTestResult {
    OUTSIDE = 0,
    INSIDE,
    INTERSECT
};

struct FrustumPlane {
    glm::vec3 normal{0.0f, 1.0f, 0.0f};
    float d = 0.0f;

    void Normalize();
    float DistanceToPoint(const glm::vec3& point) const;
};

class Frustum {
public:
    void Update(const glm::mat4& viewProj);
    FrustumTestResult ContainsAABB(const AABB& aabb) const;
    void GetCorners(glm::vec3 out[8]) const;

    const std::array<FrustumPlane, 6>& GetPlanes() const { return planes; }

private:
    std::array<FrustumPlane, 6> planes{};
    glm::mat4 invViewProj{1.0f};
};
