#pragma once
#include "Component.h"
#include <glm/glm.hpp>

class ComponentTransform : public Component {
public:
    static constexpr ComponentType StaticType = ComponentType::TRANSFORM;

    ComponentTransform(GameObject* owner);
    virtual ~ComponentTransform();

    glm::vec3 position = glm::vec3(0.0f);
    glm::vec3 rotation = glm::vec3(0.0f); // In degrees
    glm::vec3 scale = glm::vec3(1.0f);

    glm::mat4 GetLocalMatrix() const;
    glm::mat4 GetGlobalMatrix() const;

    void SetPosition(const glm::vec3& pos) { position = pos; MarkDirty(); }
    void SetRotation(const glm::vec3& rot) { rotation = rot; MarkDirty(); }
    void SetScale(const glm::vec3& sc) { scale = sc; MarkDirty(); }

    // Decomposes a local matrix into position, rotation (XYZ degrees) and scale
    void SetFromLocalMatrix(const glm::mat4& local);

    void MarkDirty();
    bool IsDirty() const { return dirty; }
    void ClearDirty() const { dirty = false; }

    void Save(rapidjson::Value& obj, JsonAllocator& alloc) const override;
    void Load(const rapidjson::Value& obj) override;

private:
    mutable bool dirty = true;
};
