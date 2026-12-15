#include "ComponentTransform.h"
#include "GameObject.h"
#include <glm/gtc/matrix_transform.hpp>
#define GLM_ENABLE_EXPERIMENTAL
#include <glm/gtx/matrix_decompose.hpp>
#include <glm/gtx/euler_angles.hpp>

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
}
