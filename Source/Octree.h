#pragma once
#include "AABB.h"
#include <vector>
#include <array>

class GameObject;
class Frustum;

class Octree {
public:
    Octree() = default;
    Octree(const AABB& limits, int depth = 0, int maxBucketSize = 4, int maxDepth = 6);
    ~Octree();

    void Create(const AABB& limits, int maxBucketSize = 4, int maxDepth = 6);
    void Clear();

    bool Insert(GameObject* go);
    bool Remove(GameObject* go);

    void Intersect(std::vector<GameObject*>& outObjects, const Frustum& frustum, int* outTestCount = nullptr) const;
    void Intersect(std::vector<GameObject*>& outObjects, const Ray& ray, int* outTestCount = nullptr) const;
    void CollectNodeBoxes(std::vector<AABB>& outBoxes) const;

    const AABB& GetBox() const { return box; }
    bool IsLeaf() const { return children[0] == nullptr; }

private:
    void Subdivide();
    void CollectAllObjects(std::vector<GameObject*>& outObjects) const;

    AABB box;
    int depth = 0;
    int maxBucketSize = 4;
    int maxDepth = 6;

    std::vector<GameObject*> objects;
    std::array<Octree*, 8> children{};
};
