#pragma once
#include "Module.h"
#include <glm/glm.hpp>
#include <memory>

class ComponentCamera;

class ModuleCamera : public Module
{
public:
    ModuleCamera();
    virtual ~ModuleCamera();

    bool Init() override;
    UpdateStatus Update() override;
    bool CleanUp() override;

    glm::mat4 GetViewMatrix() const;
    glm::mat4 GetProjectionMatrix() const;

    ComponentCamera& GetEditorCamera() { return *editorCamera; }
    const ComponentCamera& GetEditorCamera() const { return *editorCamera; }

    void LookAt(const glm::vec3& target);
    void Focus(const glm::vec3& target, float distance = 14.0f);
    void FocusOnModel();
    void Reset();

    void SetPosition(const glm::vec3& pos);
    void SetReference(const glm::vec3& ref);
    void SetFOV(float fovDeg);
    void SetPlanes(float nearP, float farP);
    void SetAspectRatio(float aspect);
    void SetBackgroundColor(const glm::vec4& color);

    float GetFOV() const;
    float GetHorizontalFOV() const;
    float GetNearPlane() const;
    float GetFarPlane() const;
    float GetYaw() const { return yaw; }
    float GetPitch() const { return pitch; }
    float GetAspectRatio() const;
    const glm::vec4& GetBackgroundColor() const;

    bool IsFreeLooking() const { return isFreeLooking; }
    bool IsOrbiting() const { return isOrbiting; }
    bool IsPanning() const { return isPanning; }
    bool IsZooming() const { return isZooming; }
    bool IsNavigating() const { return isFreeLooking || isOrbiting || isPanning || isZooming; }

    void CalculateViewMatrix();
    void CalculateProjectionMatrix();

public:
    glm::vec3 Position = glm::vec3(8.0f, 6.0f, 12.0f);
    glm::vec3 Reference = glm::vec3(0.0f, 2.0f, 0.0f);
    glm::vec3 Front = glm::vec3(0.0f, 0.0f, -1.0f);
    glm::vec3 Up = glm::vec3(0.0f, 1.0f, 0.0f);
    glm::vec3 Right = glm::vec3(1.0f, 0.0f, 0.0f);

    float speed = 8.0f;
    float sprintMultiplier = 2.5f;
    float sensitivity = 0.15f;
    float zoomSpeed = 1.5f;
    float panSpeed = 6.0f;
    bool invertX = false;
    bool invertY = false;

private:
    void RecalculateVectorsFromAngles();
    void RecalculateAnglesFromVectors();
    void ApplyZoom(float zoomAmount);

    std::unique_ptr<ComponentCamera> editorCamera;

    float yaw = -90.0f;
    float pitch = 0.0f;

    bool isFreeLooking = false;
    bool isOrbiting = false;
    bool isPanning = false;
    bool isZooming = false;
    bool relativeMouseActive = false;
};