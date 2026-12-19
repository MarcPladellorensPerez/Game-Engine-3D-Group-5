#include "Octree.h"
#include "GameObject.h"
#include "Frustum.h"
#include <algorithm>

Octree::Octree(const AABB& limits, int depth, int maxBucketSize, int maxDepth)
    : box(limits), depth(depth), maxBucketSize(maxBucketSize), maxDepth(maxDepth)
{
}

Octree::~Octree()
{
    Clear();
}

void Octree::Create(const AABB& limits, int bucketSize, int depthLimit)
{
    Clear();
    box = limits;
    depth = 0;
    maxBucketSize = bucketSize;
    maxDepth = depthLimit;
}

void Octree::Clear()
{
    objects.clear();
    for (Octree*& child : children)
    {
        if (child)
        {
            delete child;
            child = nullptr;
        }
    }
}

void Octree::Subdivide()
{
    if (!IsLeaf()) return;

    const glm::vec3 c = box.Center();
    const glm::vec3& mn = box.min;
    const glm::vec3& mx = box.max;

    const AABB octants[8] = {
        AABB(glm::vec3(mn.x, mn.y, mn.z), glm::vec3(c.x,  c.y,  c.z)),
        AABB(glm::vec3(c.x,  mn.y, mn.z), glm::vec3(mx.x, c.y,  c.z)),
        AABB(glm::vec3(mn.x, c.y,  mn.z), glm::vec3(c.x,  mx.y, c.z)),
        AABB(glm::vec3(c.x,  c.y,  mn.z), glm::vec3(mx.x, mx.y, c.z)),
        AABB(glm::vec3(mn.x, mn.y, c.z),  glm::vec3(c.x,  c.y,  mx.z)),
        AABB(glm::vec3(c.x,  mn.y, c.z),  glm::vec3(mx.x, c.y,  mx.z)),
        AABB(glm::vec3(mn.x, c.y,  c.z),  glm::vec3(c.x,  mx.y, mx.z)),
        AABB(glm::vec3(c.x,  c.y,  c.z),  glm::vec3(mx.x, mx.y, mx.z))
    };

    for (int i = 0; i < 8; ++i)
    {
        children[i] = new Octree(octants[i], depth + 1, maxBucketSize, maxDepth);
    }

    // Redistribute objects that fit completely inside a single child octant
    std::vector<GameObject*> remaining;
    remaining.reserve(objects.size());

    for (GameObject* go : objects)
    {
        if (!go) continue;
        const AABB& objBox = go->GetGlobalAABB();
        bool moved = false;

        for (Octree* child : children)
        {
            if (child->box.Contains(objBox))
            {
                child->Insert(go);
                moved = true;
                break;
            }
        }

        if (!moved)
        {
            remaining.push_back(go);
        }
    }

    objects.swap(remaining);
}

bool Octree::Insert(GameObject* go)
{
    if (!go) return false;

    const AABB& objBox = go->GetGlobalAABB();
    if (!objBox.IsValid()) return false;

    if (depth == 0 && !box.IsValid())
    {
        box = objBox;
    }

    if (IsLeaf())
    {
        if (static_cast<int>(objects.size()) < maxBucketSize || depth >= maxDepth)
        {
            objects.push_back(go);
            return true;
        }
        Subdivide();
    }

    for (Octree* child : children)
    {
        if (child && child->box.Contains(objBox))
        {
            return child->Insert(go);
        }
    }

    objects.push_back(go);
    return true;
}

bool Octree::Remove(GameObject* go)
{
    if (!go) return false;

    auto it = std::find(objects.begin(), objects.end(), go);
    if (it != objects.end())
    {
        objects.erase(it);
        return true;
    }

    if (!IsLeaf())
    {
        for (Octree* child : children)
        {
            if (child && child->Remove(go))
            {
                return true;
            }
        }
    }

    return false;
}

void Octree::CollectAllObjects(std::vector<GameObject*>& outObjects) const
{
    for (GameObject* go : objects)
    {
        outObjects.push_back(go);
    }
    if (!IsLeaf())
    {
        for (const Octree* child : children)
        {
            if (child) child->CollectAllObjects(outObjects);
        }
    }
}

void Octree::Intersect(std::vector<GameObject*>& outObjects, const Frustum& frustum, int* outTestCount) const
{
    if (!box.IsValid()) return;

    if (outTestCount) ++(*outTestCount);
    const FrustumTestResult res = frustum.ContainsAABB(box);

    if (res == FrustumTestResult::OUTSIDE)
    {
        return;
    }

    if (res == FrustumTestResult::INSIDE)
    {
        CollectAllObjects(outObjects);
        return;
    }

    for (GameObject* go : objects)
    {
        outObjects.push_back(go);
    }

    if (!IsLeaf())
    {
        for (const Octree* child : children)
        {
            if (child) child->Intersect(outObjects, frustum, outTestCount);
        }
    }
}

void Octree::Intersect(std::vector<GameObject*>& outObjects, const Ray& ray, int* outTestCount) const
{
    if (!box.IsValid()) return;

    if (outTestCount) ++(*outTestCount);
    float dist = 0.0f;
    if (!ray.Intersects(box, dist))
    {
        return;
    }

    for (GameObject* go : objects)
    {
        outObjects.push_back(go);
    }

    if (!IsLeaf())
    {
        for (const Octree* child : children)
        {
            if (child) child->Intersect(outObjects, ray, outTestCount);
        }
    }
}

void Octree::CollectNodeBoxes(std::vector<AABB>& outBoxes) const
{
    if (!box.IsValid()) return;
    outBoxes.push_back(box);

    if (!IsLeaf())
    {
        for (const Octree* child : children)
        {
            if (child) child->CollectNodeBoxes(outBoxes);
        }
    }
}
