#include "ComponentCamera.h"
#include "GameObject.h"
#include "ComponentTransform.h"
#include <glm/gtc/matrix_transform.hpp>
#include <rapidjson/document.h>
#include <cmath>

ComponentCamera::ComponentCamera(GameObject* owner)
    : Component(owner, ComponentType::CAMERA)
{
}

ComponentCamera::~ComponentCamera()
{
}

glm::mat4 ComponentCamera::GetViewMatrix() const
{
    if (!owner)
    {
        return manualViewMatrix;
    }

    const ComponentTransform* transform = owner->GetComponent<ComponentTransform>();
    if (!transform)
    {
        return glm::mat4(1.0f);
    }

    const glm::mat4 global = transform->GetGlobalMatrix();
    const glm::vec3 pos = glm::vec3(global[3]);

    const glm::vec3 zAxis = glm::vec3(global[2]);
    const glm::vec3 yAxis = glm::vec3(global[1]);

    const glm::vec3 forward = (glm::length(zAxis) > 0.0001f) ? glm::normalize(zAxis) : glm::vec3(0.0f, 0.0f, 1.0f);
    const glm::vec3 up = (glm::length(yAxis) > 0.0001f) ? glm::normalize(yAxis) : glm::vec3(0.0f, 1.0f, 0.0f);

    return glm::lookAt(pos, pos + forward, up);
}

glm::mat4 ComponentCamera::GetProjectionMatrix() const
{
    if (projectionDirty)
    {
        projectionMatrix = glm::perspective(glm::radians(verticalFOV), aspectRatio, nearPlane, farPlane);
        projectionDirty = false;
    }
    return projectionMatrix;
}

glm::mat4 ComponentCamera::GetViewProjectionMatrix() const
{
    return GetProjectionMatrix() * GetViewMatrix();
}

const Frustum& ComponentCamera::GetFrustum() const
{
    frustum.Update(GetViewProjectionMatrix());
    return frustum;
}

void ComponentCamera::SetViewMatrix(const glm::mat4& view)
{
    manualViewMatrix = view;
}

float ComponentCamera::GetHorizontalFOV() const
{
    const float halfV = glm::radians(verticalFOV) * 0.5f;
    return 2.0f * glm::degrees(std::atan(aspectRatio * std::tan(halfV)));
}

void ComponentCamera::SetVerticalFOV(float fovDeg)
{
    const float clamped = glm::clamp(fovDeg, 5.0f, 160.0f);
    if (glm::abs(clamped - verticalFOV) > 0.0001f)
    {
        verticalFOV = clamped;
        projectionDirty = true;
    }
}

void ComponentCamera::SetHorizontalFOV(float fovDeg)
{
    const float clampedH = glm::clamp(fovDeg, 5.0f, 170.0f);
    const float halfH = glm::radians(clampedH) * 0.5f;
    const float vRad = 2.0f * std::atan(std::tan(halfH) / glm::max(aspectRatio, 0.0001f));
    SetVerticalFOV(glm::degrees(vRad));
}

void ComponentCamera::SetNearPlane(float nearP)
{
    SetPlanes(nearP, farPlane);
}

void ComponentCamera::SetFarPlane(float farP)
{
    SetPlanes(nearPlane, farP);
}

void ComponentCamera::SetPlanes(float nearP, float farP)
{
    const float newNear = glm::max(nearP, 0.01f);
    const float newFar = glm::max(farP, newNear + 0.1f);
    if (glm::abs(newNear - nearPlane) > 0.0001f || glm::abs(newFar - farPlane) > 0.0001f)
    {
        nearPlane = newNear;
        farPlane = newFar;
        projectionDirty = true;
    }
}

void ComponentCamera::SetAspectRatio(float aspect)
{
    if (aspect > 0.0001f && glm::abs(aspect - aspectRatio) > 0.0001f)
    {
        aspectRatio = aspect;
        projectionDirty = true;
    }
}

void ComponentCamera::Save(rapidjson::Value& obj, JsonAllocator& alloc) const
{
    obj.AddMember("verticalFOV", verticalFOV, alloc);
    obj.AddMember("nearPlane", nearPlane, alloc);
    obj.AddMember("farPlane", farPlane, alloc);
    obj.AddMember("aspectRatio", aspectRatio, alloc);
    obj.AddMember("isMainCamera", isMainCamera, alloc);
    obj.AddMember("frustumCulling", frustumCulling, alloc);

    rapidjson::Value bgArr(rapidjson::kArrayType);
    bgArr.PushBack(backgroundColor.r, alloc);
    bgArr.PushBack(backgroundColor.g, alloc);
    bgArr.PushBack(backgroundColor.b, alloc);
    bgArr.PushBack(backgroundColor.a, alloc);
    obj.AddMember("backgroundColor", bgArr, alloc);
}

void ComponentCamera::Load(const rapidjson::Value& obj)
{
    if (obj.HasMember("verticalFOV") && obj["verticalFOV"].IsNumber())
        verticalFOV = glm::clamp(obj["verticalFOV"].GetFloat(), 5.0f, 160.0f);

    if (obj.HasMember("nearPlane") && obj["nearPlane"].IsNumber())
        nearPlane = glm::max(obj["nearPlane"].GetFloat(), 0.01f);

    if (obj.HasMember("farPlane") && obj["farPlane"].IsNumber())
        farPlane = glm::max(obj["farPlane"].GetFloat(), nearPlane + 0.1f);

    if (obj.HasMember("aspectRatio") && obj["aspectRatio"].IsNumber())
    {
        const float aspect = obj["aspectRatio"].GetFloat();
        if (aspect > 0.0001f) aspectRatio = aspect;
    }

    if (obj.HasMember("isMainCamera") && obj["isMainCamera"].IsBool())
        isMainCamera = obj["isMainCamera"].GetBool();

    if (obj.HasMember("frustumCulling") && obj["frustumCulling"].IsBool())
        frustumCulling = obj["frustumCulling"].GetBool();

    if (obj.HasMember("backgroundColor") && obj["backgroundColor"].IsArray() && obj["backgroundColor"].Size() == 4)
    {
        const auto& bg = obj["backgroundColor"];
        backgroundColor = glm::vec4(bg[0].GetFloat(), bg[1].GetFloat(), bg[2].GetFloat(), bg[3].GetFloat());
    }

    projectionDirty = true;
}
