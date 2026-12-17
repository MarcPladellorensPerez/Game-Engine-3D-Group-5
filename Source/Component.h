#pragma once
#include <string>
#include <rapidjson/fwd.h>

using JsonAllocator = rapidjson::MemoryPoolAllocator<rapidjson::CrtAllocator>;

class GameObject;

enum class ComponentType {
    TRANSFORM = 0,
    MESH,
    TEXTURE,
    CAMERA
};

class Component {
public:
    Component(GameObject* owner, ComponentType type)
        : owner(owner), type(type), active(true) {}
    virtual ~Component() {}

    virtual void Update() {}
    virtual void CleanUp() {}

    // Scene serialization: each component writes and reads its own data
    virtual void Save(rapidjson::Value& obj, JsonAllocator& alloc) const {}
    virtual void Load(const rapidjson::Value& obj) {}

    GameObject* GetOwner() const { return owner; }
    ComponentType GetType() const { return type; }
    bool IsActive() const { return active; }
    void SetActive(bool act) { active = act; }

protected:
    GameObject* owner = nullptr;
    ComponentType type = ComponentType::TRANSFORM;
    bool active = true;
};
