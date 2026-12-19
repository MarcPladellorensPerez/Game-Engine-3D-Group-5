#include "Frustum.h"

void FrustumPlane::Normalize()
{
    const float len = glm::length(normal);
    if (len > 0.00001f)
    {
        normal /= len;
        d /= len;
    }
}

float FrustumPlane::DistanceToPoint(const glm::vec3& point) const
{
    return glm::dot(normal, point) + d;
}

void Frustum::Update(const glm::mat4& viewProj)
{
    // Left
    planes[0].normal.x = viewProj[0][3] + viewProj[0][0];
    planes[0].normal.y = viewProj[1][3] + viewProj[1][0];
    planes[0].normal.z = viewProj[2][3] + viewProj[2][0];
    planes[0].d        = viewProj[3][3] + viewProj[3][0];

    // Right
    planes[1].normal.x = viewProj[0][3] - viewProj[0][0];
    planes[1].normal.y = viewProj[1][3] - viewProj[1][0];
    planes[1].normal.z = viewProj[2][3] - viewProj[2][0];
    planes[1].d        = viewProj[3][3] - viewProj[3][0];

    // Bottom
    planes[2].normal.x = viewProj[0][3] + viewProj[0][1];
    planes[2].normal.y = viewProj[1][3] + viewProj[1][1];
    planes[2].normal.z = viewProj[2][3] + viewProj[2][1];
    planes[2].d        = viewProj[3][3] + viewProj[3][1];

    // Top
    planes[3].normal.x = viewProj[0][3] - viewProj[0][1];
    planes[3].normal.y = viewProj[1][3] - viewProj[1][1];
    planes[3].normal.z = viewProj[2][3] - viewProj[2][1];
    planes[3].d        = viewProj[3][3] - viewProj[3][1];

    // Near
    planes[4].normal.x = viewProj[0][3] + viewProj[0][2];
    planes[4].normal.y = viewProj[1][3] + viewProj[1][2];
    planes[4].normal.z = viewProj[2][3] + viewProj[2][2];
    planes[4].d        = viewProj[3][3] + viewProj[3][2];

    // Far
    planes[5].normal.x = viewProj[0][3] - viewProj[0][2];
    planes[5].normal.y = viewProj[1][3] - viewProj[1][2];
    planes[5].normal.z = viewProj[2][3] - viewProj[2][2];
    planes[5].d        = viewProj[3][3] - viewProj[3][2];

    for (auto& plane : planes)
    {
        plane.Normalize();
    }

    invViewProj = glm::inverse(viewProj);
}

FrustumTestResult Frustum::ContainsAABB(const AABB& aabb) const
{
    if (!aabb.IsValid()) return FrustumTestResult::OUTSIDE;

    glm::vec3 corners[8];
    aabb.GetCorners(corners);

    int totalIn = 0;
    for (int p = 0; p < 6; ++p)
    {
        int inCount = 8;
        int ptIn = 1;

        for (int i = 0; i < 8; ++i)
        {
            if (planes[p].DistanceToPoint(corners[i]) < 0.0f)
            {
                ptIn = 0;
                --inCount;
            }
        }

        if (inCount == 0)
        {
            return FrustumTestResult::OUTSIDE;
        }
        totalIn += ptIn;
    }

    return (totalIn == 6) ? FrustumTestResult::INSIDE : FrustumTestResult::INTERSECT;
}

void Frustum::GetCorners(glm::vec3 out[8]) const
{
    static const glm::vec3 ndcCorners[8] = {
        { -1.0f, -1.0f, -1.0f },
        {  1.0f, -1.0f, -1.0f },
        {  1.0f,  1.0f, -1.0f },
        { -1.0f,  1.0f, -1.0f },
        { -1.0f, -1.0f,  1.0f },
        {  1.0f, -1.0f,  1.0f },
        {  1.0f,  1.0f,  1.0f },
        { -1.0f,  1.0f,  1.0f }
    };

    for (int i = 0; i < 8; ++i)
    {
        const glm::vec4 worldPt = invViewProj * glm::vec4(ndcCorners[i], 1.0f);
        out[i] = (glm::abs(worldPt.w) > 0.00001f) ? (glm::vec3(worldPt) / worldPt.w) : glm::vec3(worldPt);
    }
}
