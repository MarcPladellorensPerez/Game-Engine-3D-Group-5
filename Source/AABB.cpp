#include "AABB.h"

void AABB::SetNegativeInfinity()
{
    min = glm::vec3(FLT_MAX);
    max = glm::vec3(-FLT_MAX);
}

bool AABB::IsValid() const
{
    return min.x <= max.x && min.y <= max.y && min.z <= max.z;
}

void AABB::Enclose(const glm::vec3& point)
{
    min = glm::min(min, point);
    max = glm::max(max, point);
}

void AABB::Enclose(const AABB& other)
{
    if (!other.IsValid()) return;
    min = glm::min(min, other.min);
    max = glm::max(max, other.max);
}

bool AABB::Contains(const AABB& other) const
{
    if (!IsValid() || !other.IsValid()) return false;
    return other.min.x >= min.x && other.max.x <= max.x &&
           other.min.y >= min.y && other.max.y <= max.y &&
           other.min.z >= min.z && other.max.z <= max.z;
}

bool AABB::Intersects(const AABB& other) const
{
    if (!IsValid() || !other.IsValid()) return false;
    return min.x <= other.max.x && max.x >= other.min.x &&
           min.y <= other.max.y && max.y >= other.min.y &&
           min.z <= other.max.z && max.z >= other.min.z;
}

void AABB::GetCorners(glm::vec3 out[8]) const
{
    out[0] = glm::vec3(min.x, min.y, min.z);
    out[1] = glm::vec3(max.x, min.y, min.z);
    out[2] = glm::vec3(max.x, max.y, min.z);
    out[3] = glm::vec3(min.x, max.y, min.z);
    out[4] = glm::vec3(min.x, min.y, max.z);
    out[5] = glm::vec3(max.x, min.y, max.z);
    out[6] = glm::vec3(max.x, max.y, max.z);
    out[7] = glm::vec3(min.x, max.y, max.z);
}

AABB AABB::Transformed(const glm::mat4& matrix) const
{
    if (!IsValid()) return AABB();

    glm::vec3 corners[8];
    GetCorners(corners);

    AABB result;
    for (int i = 0; i < 8; ++i)
    {
        const glm::vec3 transformed = glm::vec3(matrix * glm::vec4(corners[i], 1.0f));
        result.Enclose(transformed);
    }
    return result;
}

glm::vec3 AABB::Center() const
{
    return (min + max) * 0.5f;
}

glm::vec3 AABB::Size() const
{
    return IsValid() ? (max - min) : glm::vec3(0.0f);
}

bool Ray::Intersects(const AABB& aabb, float& outDistance) const
{
    if (!aabb.IsValid()) return false;

    float tMin = 0.0f;
    float tMax = FLT_MAX;

    for (int i = 0; i < 3; ++i)
    {
        if (glm::abs(direction[i]) < 1e-8f)
        {
            if (origin[i] < aabb.min[i] || origin[i] > aabb.max[i])
            {
                return false;
            }
        }
        else
        {
            const float invD = 1.0f / direction[i];
            float t0 = (aabb.min[i] - origin[i]) * invD;
            float t1 = (aabb.max[i] - origin[i]) * invD;
            if (invD < 0.0f)
            {
                const float tmp = t0;
                t0 = t1;
                t1 = tmp;
            }
            tMin = glm::max(tMin, t0);
            tMax = glm::min(tMax, t1);
            if (tMax < tMin)
            {
                return false;
            }
        }
    }

    outDistance = tMin;
    return true;
}

bool Ray::IntersectsTriangle(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, float& outDistance) const
{
    const float eps = 1e-6f;
    const glm::vec3 e1 = b - a;
    const glm::vec3 e2 = c - a;
    const glm::vec3 pvec = glm::cross(direction, e2);
    const float det = glm::dot(e1, pvec);

    if (glm::abs(det) < eps) return false;

    const float invDet = 1.0f / det;
    const glm::vec3 tvec = origin - a;
    const float u = glm::dot(tvec, pvec) * invDet;
    if (u < 0.0f || u > 1.0f) return false;

    const glm::vec3 qvec = glm::cross(tvec, e1);
    const float v = glm::dot(direction, qvec) * invDet;
    if (v < 0.0f || u + v > 1.0f) return false;

    const float t = glm::dot(e2, qvec) * invDet;
    if (t > eps)
    {
        outDistance = t;
        return true;
    }

    return false;
}
