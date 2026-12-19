#include "ComponentTransform.h"
#include "GameObject.h"
#include <glm/gtc/matrix_transform.hpp>
#define GLM_ENABLE_EXPERIMENTAL
#include <glm/gtx/matrix_decompose.hpp>
#include <glm/gtx/euler_angles.hpp>
#include <rapidjson/document.h>

namespace
{
    void WriteVec3(rapidjson::Value& obj, const char* key, const glm::vec3& v, JsonAllocator& alloc)
    {
        rapidjson::Value arr(rapidjson::kArrayType);
        arr.PushBack(v.x, alloc).PushBack(v.y, alloc).PushBack(v.z, alloc);
        obj.AddMember(rapidjson::StringRef(key), arr, alloc);
    }

    void ReadVec3(const rapidjson::Value& obj, const char* key, glm::vec3& out)
    {
        if (!obj.HasMember(key)) return;
        const rapidjson::Value& arr = obj[key];
        if (!arr.IsArray() || arr.Size() != 3) return;
        out = glm::vec3(arr[0].GetFloat(), arr[1].GetFloat(), arr[2].GetFloat());
    }
}

ComponentTransform::ComponentTransform(GameObject* owner)
    : Component(owner, ComponentType::TRANSFORM),
      position(0.0f, 0.0f, 0.0f),
      rotation(0.0f, 0.0f, 0.0f),
      scale(1.0f, 1.0f, 1.0f)
{
}

ComponentTransform::~ComponentTransform()
{
}

glm::mat4 ComponentTransform::GetLocalMatrix() const
{
    glm::mat4 local = glm::mat4(1.0f);
    local = glm::translate(local, position);
    local = glm::rotate(local, glm::radians(rotation.x), glm::vec3(1.0f, 0.0f, 0.0f));
    local = glm::rotate(local, glm::radians(rotation.y), glm::vec3(0.0f, 1.0f, 0.0f));
    local = glm::rotate(local, glm::radians(rotation.z), glm::vec3(0.0f, 0.0f, 1.0f));
    local = glm::scale(local, scale);
    return local;
}

glm::mat4 ComponentTransform::GetGlobalMatrix() const
{
    glm::mat4 local = GetLocalMatrix();
    if (owner && owner->GetParent())
    {
        ComponentTransform* parentTransform = owner->GetParent()->GetComponent<ComponentTransform>();
        if (parentTransform)
        {
            return parentTransform->GetGlobalMatrix() * local;
        }
    }
    return local;
}

void ComponentTransform::SetFromLocalMatrix(const glm::mat4& local)
{
    glm::vec3 skew;
    glm::vec4 perspective;
    glm::quat orientation;
    if (!glm::decompose(local, scale, orientation, position, skew, perspective)) return;

    // GetLocalMatrix applies Rx * Ry * Rz, the same order extractEulerAngleXYZ expects
    float x = 0.0f, y = 0.0f, z = 0.0f;
    glm::extractEulerAngleXYZ(glm::mat4_cast(orientation), x, y, z);
    rotation = glm::degrees(glm::vec3(x, y, z));
    MarkDirty();
}

void ComponentTransform::Save(rapidjson::Value& obj, JsonAllocator& alloc) const
{
    WriteVec3(obj, "position", position, alloc);
    WriteVec3(obj, "rotation", rotation, alloc);
    WriteVec3(obj, "scale", scale, alloc);
}

void ComponentTransform::Load(const rapidjson::Value& obj)
{
    ReadVec3(obj, "position", position);
    ReadVec3(obj, "rotation", rotation);
    ReadVec3(obj, "scale", scale);
    MarkDirty();
}

void ComponentTransform::MarkDirty()
{
    dirty = true;
    if (owner)
    {
        owner->MarkBoundsDirty();
        for (GameObject* child : owner->GetChildren())
        {
            if (child)
            {
                if (ComponentTransform* childTrans = child->GetComponent<ComponentTransform>())
                {
                    childTrans->MarkDirty();
                }
            }
        }
    }
}
