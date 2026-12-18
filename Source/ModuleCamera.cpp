#include "ModuleCamera.h"
#include "Application.h"
#include "ModuleWindow.h"
#include "ModuleScene.h"
#include "ModuleEditor.h"
#include "GameObject.h"
#include "ComponentTransform.h"
#include "ComponentMesh.h"
#include "ComponentCamera.h"
#include <SDL3/SDL.h>
#include <glm/gtc/matrix_transform.hpp>
#include <imgui.h>
#include <cmath>

static bool ComputeHierarchyBounds(const GameObject* go, glm::vec3& outMin, glm::vec3& outMax)
{
    if (!go) return false;

    bool hasBounds = false;
    const ComponentTransform* transform = go->GetComponent<ComponentTransform>();
    const ComponentMesh* mesh = go->GetComponent<ComponentMesh>();

    if (transform && mesh && mesh->GetVertexCount() > 0)
    {
        const glm::mat4 global = transform->GetGlobalMatrix();
        const glm::vec3 lMin = mesh->GetAABBMin();
        const glm::vec3 lMax = mesh->GetAABBMax();

        for (int i = 0; i < 8; ++i)
        {
            const glm::vec3 corner(
                (i & 1) ? lMax.x : lMin.x,
                (i & 2) ? lMax.y : lMin.y,
                (i & 4) ? lMax.z : lMin.z
            );
            const glm::vec3 worldCorner = glm::vec3(global * glm::vec4(corner, 1.0f));
            if (!hasBounds)
            {
                outMin = worldCorner;
                outMax = worldCorner;
                hasBounds = true;
            }
            else
            {
                outMin = glm::min(outMin, worldCorner);
                outMax = glm::max(outMax, worldCorner);
            }
        }
    }

    for (const GameObject* child : go->GetChildren())
    {
        glm::vec3 childMin(0.0f), childMax(0.0f);
        if (ComputeHierarchyBounds(child, childMin, childMax))
        {
            if (!hasBounds)
            {
                outMin = childMin;
                outMax = childMax;
                hasBounds = true;
            }
            else
            {
                outMin = glm::min(outMin, childMin);
                outMax = glm::max(outMax, childMax);
            }
        }
    }

    return hasBounds;
}
 
ModuleCamera::ModuleCamera()
    : editorCamera(std::make_unique<ComponentCamera>(nullptr))
{
    Reset();
}

ModuleCamera::~ModuleCamera()
{
}

bool ModuleCamera::Init()
{
    LOG("Init ModuleCamera");
    Reset();
    return true;
}

void ModuleCamera::Reset()
{
    Position = glm::vec3(0.0f, 18.0f, 55.0f);
    Reference = glm::vec3(0.0f, 3.0f, 0.0f);

    editorCamera->SetVerticalFOV(45.0f);
    editorCamera->SetPlanes(0.1f, 500.0f);
    editorCamera->SetBackgroundColor(glm::vec4(0.15f, 0.15f, 0.15f, 1.0f));
    speed = 8.0f;
    sprintMultiplier = 2.5f;
    sensitivity = 0.15f;
    zoomSpeed = 1.5f;
    panSpeed = 6.0f;

    LookAt(Reference);

    if (App && App->window && App->window->GetHeight() > 0)
    {
        editorCamera->SetAspectRatio(static_cast<float>(App->window->GetWidth()) / static_cast<float>(App->window->GetHeight()));
    }
    else
    {
        editorCamera->SetAspectRatio(1280.0f / 720.0f);
    }

    CalculateProjectionMatrix();
}

void ModuleCamera::LookAt(const glm::vec3& target)
{
    Reference = target;
    glm::vec3 dir = Reference - Position;
    if (glm::length(dir) < 0.0001f)
    {
        dir = glm::vec3(0.0f, 0.0f, -1.0f);
    }
    Front = glm::normalize(dir);
    RecalculateAnglesFromVectors();
    glm::vec3 upGuide = (glm::abs(glm::dot(Front, glm::vec3(0.0f, 1.0f, 0.0f))) > 0.999f)
                        ? glm::vec3(0.0f, 0.0f, 1.0f)
                        : glm::vec3(0.0f, 1.0f, 0.0f);
    Right = glm::normalize(glm::cross(Front, upGuide));
    Up = glm::normalize(glm::cross(Right, Front));
    CalculateViewMatrix();
}

void ModuleCamera::Focus(const glm::vec3& target, float distance)
{
    Reference = target;
    glm::vec3 dir = Position - Reference;
    if (glm::length(dir) < 0.0001f)
    {
        dir = glm::vec3(0.6f, 0.4f, 0.8f);
    }
    Position = Reference + glm::normalize(dir) * distance;
    LookAt(Reference);
}

void ModuleCamera::FocusOnModel()
{
    glm::vec3 target(0.0f, 2.0f, 0.0f);
    float distance = 14.0f;

    if (App && App->scene)
    {
        GameObject* targetGO = App->scene->GetSelectedGameObject();
        if (!targetGO && !App->scene->GetGameObjects().empty())
        {
            targetGO = App->scene->GetGameObjects().front();
        }

        if (targetGO)
        {
            glm::vec3 minB(0.0f), maxB(0.0f);
            if (ComputeHierarchyBounds(targetGO, minB, maxB))
            {
                target = (minB + maxB) * 0.5f;
                const float radius = glm::max(glm::length((maxB - minB) * 0.5f), 0.5f);
                const float halfVFov = glm::radians(GetFOV()) * 0.5f;
                const float halfHFov = glm::radians(GetHorizontalFOV()) * 0.5f;
                const float halfMinFov = glm::max(glm::min(halfVFov, halfHFov), 0.05f);
                distance = (radius / std::sin(halfMinFov)) * 1.15f;
                distance = glm::clamp(distance, 1.5f, GetFarPlane() * 0.8f);
            }
            else if (const ComponentTransform* transform = targetGO->GetComponent<ComponentTransform>())
            {
                target = glm::vec3(transform->GetGlobalMatrix()[3]);
                distance = 6.0f;
            }
        }
    }

    Focus(target, distance);
    LOG("Camera focused on model at (%.1f, %.1f, %.1f), dist=%.1f", target.x, target.y, target.z, distance);
}

glm::mat4 ModuleCamera::GetViewMatrix() const
{
    return editorCamera->GetViewMatrix();
}

glm::mat4 ModuleCamera::GetProjectionMatrix() const
{
    return editorCamera->GetProjectionMatrix();
}

void ModuleCamera::CalculateViewMatrix()
{
    editorCamera->SetViewMatrix(glm::lookAt(Position, Position + Front, Up));
}

void ModuleCamera::CalculateProjectionMatrix()
{
    editorCamera->GetProjectionMatrix();
}

void ModuleCamera::RecalculateAnglesFromVectors()
{
    pitch = glm::degrees(asin(glm::clamp(Front.y, -0.999f, 0.999f)));
    yaw = glm::degrees(atan2(Front.z, Front.x));
}

void ModuleCamera::RecalculateVectorsFromAngles()
{
    glm::vec3 newFront;
    newFront.x = cos(glm::radians(yaw)) * cos(glm::radians(pitch));
    newFront.y = sin(glm::radians(pitch));
    newFront.z = sin(glm::radians(yaw)) * cos(glm::radians(pitch));
    Front = glm::normalize(newFront);
    Right = glm::normalize(glm::cross(Front, glm::vec3(0.0f, 1.0f, 0.0f)));
    Up = glm::normalize(glm::cross(Right, Front));
}

void ModuleCamera::SetPosition(const glm::vec3& pos)
{
    Position = pos;
    CalculateViewMatrix();
}

void ModuleCamera::SetReference(const glm::vec3& ref)
{
    Reference = ref;
    LookAt(Reference);
}

void ModuleCamera::SetFOV(float fovDeg)
{
    editorCamera->SetVerticalFOV(fovDeg);
}

void ModuleCamera::SetPlanes(float nearP, float farP)
{
    editorCamera->SetPlanes(nearP, farP);
}

void ModuleCamera::SetAspectRatio(float aspect)
{
    editorCamera->SetAspectRatio(aspect);
}

void ModuleCamera::SetBackgroundColor(const glm::vec4& color)
{
    editorCamera->SetBackgroundColor(color);
}

float ModuleCamera::GetFOV() const
{
    return editorCamera->GetVerticalFOV();
}

float ModuleCamera::GetHorizontalFOV() const
{
    return editorCamera->GetHorizontalFOV();
}

float ModuleCamera::GetNearPlane() const
{
    return editorCamera->GetNearPlane();
}

float ModuleCamera::GetFarPlane() const
{
    return editorCamera->GetFarPlane();
}

float ModuleCamera::GetAspectRatio() const
{
    return editorCamera->GetAspectRatio();
}

const glm::vec4& ModuleCamera::GetBackgroundColor() const
{
    return editorCamera->GetBackgroundColor();
}

void ModuleCamera::ApplyZoom(float zoomAmount)
{
    const float minDistance = 0.5f;
    const float dist = glm::length(Reference - Position);

    if (zoomAmount > 0.0f)
    {
        const float maxStep = glm::max(0.0f, dist - minDistance);
        const float step = glm::min(zoomAmount, maxStep);
        Position += Front * step;
    }
    else
    {
        Position += Front * zoomAmount;
    }

    CalculateViewMatrix();
}

UpdateStatus ModuleCamera::Update()
{
    static uint64_t lastCounter = 0;
    uint64_t nowCounter = SDL_GetPerformanceCounter();
    uint64_t freq = SDL_GetPerformanceFrequency();
    float deltaTime = 0.016f;
    if (lastCounter != 0)
    {
        deltaTime = static_cast<float>(nowCounter - lastCounter) / static_cast<float>(freq);
        deltaTime = glm::clamp(deltaTime, 0.0001f, 0.1f);
    }
    lastCounter = nowCounter;

    if (App && App->window && (!App->editor || !App->editor->IsSceneWindowOpen()))
    {
        int w = App->window->GetWidth();
        int h = App->window->GetHeight();
        if (w > 0 && h > 0)
        {
            float currentAspect = static_cast<float>(w) / static_cast<float>(h);
            editorCamera->SetAspectRatio(currentAspect);
        }
    }

    const bool* keyboard = SDL_GetKeyboardState(nullptr);
    float mouseX = 0.0f, mouseY = 0.0f;
    SDL_MouseButtonFlags mouseButtons = SDL_GetRelativeMouseState(&mouseX, &mouseY);
    ImGuiIO& io = ImGui::GetIO();

    bool altHeld = (keyboard[SDL_SCANCODE_LALT] || keyboard[SDL_SCANCODE_RALT]);
    bool shiftHeld = (keyboard[SDL_SCANCODE_LSHIFT] || keyboard[SDL_SCANCODE_RSHIFT]);
    bool rmbPressed = (mouseButtons & SDL_BUTTON_RMASK) != 0;
    bool lmbPressed = (mouseButtons & SDL_BUTTON_LMASK) != 0;
    bool mmbPressed = (mouseButtons & SDL_BUTTON_MMASK) != 0;

    bool sceneHovered = (App && App->editor) ? App->editor->IsSceneWindowHovered() : false;

    if (!isFreeLooking && !isOrbiting && !isPanning)
    {
        if (io.WantCaptureMouse && !sceneHovered)
        {
            rmbPressed = false;
            lmbPressed = false;
            mmbPressed = false;
        }
    }

    bool wasOrbiting = isOrbiting;
    bool wasNavigating = IsNavigating();

    if (altHeld && lmbPressed)
    {
        isOrbiting = true;
        isFreeLooking = false;
        isPanning = false;
        isZooming = false;
    }
    else if (mmbPressed || (altHeld && mmbPressed))
    {
        isPanning = true;
        isOrbiting = false;
        isFreeLooking = false;
        isZooming = false;
    }
    else if (rmbPressed && !altHeld)
    {
        isFreeLooking = true;
        isOrbiting = false;
        isPanning = false;
        isZooming = false;
    }
    else if (altHeld && rmbPressed)
    {
        isZooming = true;
        isFreeLooking = false;
        isOrbiting = false;
        isPanning = false;
    }
    else
    {
        isFreeLooking = false;
        isOrbiting = false;
        isPanning = false;
        isZooming = false;
    }

    bool needRelativeMouse = IsNavigating();
    if (needRelativeMouse != relativeMouseActive)
    {
        if (App && App->window && App->window->GetWindow())
        {
            SDL_SetWindowRelativeMouseMode(App->window->GetWindow(), needRelativeMouse);
            relativeMouseActive = needRelativeMouse;
        }
    }

    // Discard relative delta on the transition frame to avoid initial cursor jump
    if (!wasNavigating && needRelativeMouse)
    {
        mouseX = 0.0f;
        mouseY = 0.0f;
    }

    // Lock orbit pivot to the selected object's center when starting an orbit
    if (!wasOrbiting && isOrbiting && App && App->scene)
    {
        if (GameObject* sel = App->scene->GetSelectedGameObject())
        {
            glm::vec3 minB(0.0f), maxB(0.0f);
            if (ComputeHierarchyBounds(sel, minB, maxB))
            {
                Reference = (minB + maxB) * 0.5f;
            }
            else if (const ComponentTransform* tr = sel->GetComponent<ComponentTransform>())
            {
                Reference = glm::vec3(tr->GetGlobalMatrix()[3]);
            }
        }
    }

    if (isFreeLooking)
    {
        yaw += mouseX * sensitivity * (invertX ? -1.0f : 1.0f);
        pitch -= mouseY * sensitivity * (invertY ? -1.0f : 1.0f);
        pitch = glm::clamp(pitch, -85.0f, 85.0f);

        RecalculateVectorsFromAngles();

        float currentSpeed = speed;
        if (shiftHeld)
        {
            currentSpeed *= sprintMultiplier;
        }

        if (keyboard[SDL_SCANCODE_W]) Position += Front * currentSpeed * deltaTime;
        if (keyboard[SDL_SCANCODE_S]) Position -= Front * currentSpeed * deltaTime;
        if (keyboard[SDL_SCANCODE_A]) Position -= Right * currentSpeed * deltaTime;
        if (keyboard[SDL_SCANCODE_D]) Position += Right * currentSpeed * deltaTime;
        if (keyboard[SDL_SCANCODE_Q]) Position -= glm::vec3(0.0f, 1.0f, 0.0f) * currentSpeed * deltaTime;
        if (keyboard[SDL_SCANCODE_E]) Position += glm::vec3(0.0f, 1.0f, 0.0f) * currentSpeed * deltaTime;

        const float refDist = glm::max(glm::length(Reference - Position), 1.0f);
        Reference = Position + Front * refDist;
        CalculateViewMatrix();
    }
    else if (isOrbiting)
    {
        const float angleX = mouseX * sensitivity * (invertX ? -1.0f : 1.0f);
        const float angleY = -mouseY * sensitivity * (invertY ? -1.0f : 1.0f);

        glm::vec3 offset = Position - Reference;
        float dist = glm::length(offset);
        if (dist < 0.01f)
        {
            dist = 1.0f;
            offset = glm::vec3(0.0f, 0.0f, 1.0f);
        }

        const float currentPitch = glm::degrees(asin(glm::clamp(offset.y / dist, -0.999f, 0.999f)));
        const float clampedPitch = glm::clamp(currentPitch + angleY, -85.0f, 85.0f);
        const float deltaPitch = clampedPitch - currentPitch;

        glm::mat4 rot(1.0f);
        rot = glm::rotate(rot, -glm::radians(angleX), glm::vec3(0.0f, 1.0f, 0.0f));
        rot = glm::rotate(rot, -glm::radians(deltaPitch), Right);

        offset = glm::vec3(rot * glm::vec4(offset, 0.0f));
        Position = Reference + offset;

        Front = glm::normalize(glm::vec3(rot * glm::vec4(Front, 0.0f)));
        const glm::vec3 upGuide = (glm::abs(glm::dot(Front, glm::vec3(0.0f, 1.0f, 0.0f))) > 0.999f)
                                  ? glm::vec3(0.0f, 0.0f, 1.0f)
                                  : glm::vec3(0.0f, 1.0f, 0.0f);
        Right = glm::normalize(glm::cross(Front, upGuide));
        Up = glm::normalize(glm::cross(Right, Front));

        RecalculateAnglesFromVectors();
        CalculateViewMatrix();
    }
    else if (isPanning)
    {
        const float dist = glm::max(glm::length(Reference - Position), 1.0f);
        const glm::vec3 panDelta = (-Right * mouseX + Up * mouseY) * (panSpeed * 0.0008f * dist);
        Position += panDelta;
        Reference += panDelta;
        CalculateViewMatrix();
    }
    else if (isZooming)
    {
        const float dist = glm::max(glm::length(Reference - Position), 1.0f);
        const float zoomDelta = -mouseY * sensitivity * 0.02f * dist;
        ApplyZoom(zoomDelta);
    }

    if ((!io.WantCaptureMouse || sceneHovered) && io.MouseWheel != 0.0f)
    {
        const float dist = glm::max(glm::length(Reference - Position), 1.0f);
        const float wheelDelta = io.MouseWheel * zoomSpeed * (0.15f * dist);
        ApplyZoom(wheelDelta);
    }

    static bool fKeyPressedLast = false;
    bool fKeyPressed = keyboard[SDL_SCANCODE_F];
    if (fKeyPressed && !fKeyPressedLast && !io.WantTextInput)
    {
        FocusOnModel();
    }
    fKeyPressedLast = fKeyPressed;

    return UPDATE_CONTINUE;
}

bool ModuleCamera::CleanUp()
{
    LOG("CleanUp ModuleCamera");
    if (relativeMouseActive && App && App->window && App->window->GetWindow())
    {
        SDL_SetWindowRelativeMouseMode(App->window->GetWindow(), false);
        relativeMouseActive = false;
    }
    return true;
}
