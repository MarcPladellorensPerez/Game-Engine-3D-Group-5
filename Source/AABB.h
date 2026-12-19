#pragma once
#include <glm/glm.hpp>
#include <cfloat>

struct AABB {
    glm::vec3 min{FLT_MAX};
    glm::vec3 max{-FLT_MAX};

    AABB() = default;
    AABB(const glm::vec3& minP, const glm::vec3& maxP) : min(minP), max(maxP) {}

    void SetNegativeInfinity();
    bool IsValid() const;

    void Enclose(const glm::vec3& point);
    void Enclose(const AABB& other);

    bool Contains(const AABB& other) const;
    bool Intersects(const AABB& other) const;

    void GetCorners(glm::vec3 out[8]) const;
    AABB Transformed(const glm::mat4& matrix) const;

    glm::vec3 Center() const;
    glm::vec3 Size() const;
};

struct Ray {
    glm::vec3 origin{0.0f};
    glm::vec3 direction{0.0f, 0.0f, -1.0f};

    Ray() = default;
    Ray(const glm::vec3& orig, const glm::vec3& dir) : origin(orig), direction(dir) {}

    bool Intersects(const AABB& aabb, float& outDistance) const;
    bool IntersectsTriangle(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, float& outDistance) const;
};
