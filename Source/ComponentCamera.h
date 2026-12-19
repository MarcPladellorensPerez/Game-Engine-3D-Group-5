#pragma once
#include "Component.h"
#include "Frustum.h"
#include <glm/glm.hpp>

class ComponentCamera : public Component {
public:
    static constexpr ComponentType StaticType = ComponentType::CAMERA;

    ComponentCamera(GameObject* owner);
    virtual ~ComponentCamera();

    glm::mat4 GetViewMatrix() const;
    glm::mat4 GetProjectionMatrix() const;
    glm::mat4 GetViewProjectionMatrix() const;

    void SetViewMatrix(const glm::mat4& view);

    float GetVerticalFOV() const { return verticalFOV; }
    float GetHorizontalFOV() const;
    void SetVerticalFOV(float fovDeg);
    void SetHorizontalFOV(float fovDeg);

    float GetNearPlane() const { return nearPlane; }
    float GetFarPlane() const { return farPlane; }
    void SetNearPlane(float nearP);
    void SetFarPlane(float farP);
    void SetPlanes(float nearP, float farP);

    float GetAspectRatio() const { return aspectRatio; }
    void SetAspectRatio(float aspect);

    const glm::vec4& GetBackgroundColor() const { return backgroundColor; }
    void SetBackgroundColor(const glm::vec4& color) { backgroundColor = color; }

    bool IsMainCamera() const { return isMainCamera; }
    void SetMainCamera(bool mainCam) { isMainCamera = mainCam; }

    bool IsFrustumCullingEnabled() const { return frustumCulling; }
    void SetFrustumCullingEnabled(bool enabled) { frustumCulling = enabled; }

    const Frustum& GetFrustum() const;

    void Save(rapidjson::Value& obj, JsonAllocator& alloc) const override;
    void Load(const rapidjson::Value& obj) override;

private:
    float verticalFOV = 60.0f;
    float nearPlane = 0.1f;
    float farPlane = 500.0f;
    float aspectRatio = 16.0f / 9.0f;
    glm::vec4 backgroundColor{0.15f, 0.15f, 0.15f, 1.0f};
    bool isMainCamera = false;
    bool frustumCulling = true;

    glm::mat4 manualViewMatrix{1.0f};
    mutable glm::mat4 projectionMatrix{1.0f};
    mutable bool projectionDirty = true;
    mutable Frustum frustum;
};
