#include "ModuleCamera.h"
#include "Application.h"
#include "ModuleWindow.h"
#include "ModuleScene.h"
#include "ModuleEditor.h"
#include "GameObject.h"
#include "ComponentTransform.h"
#include "ComponentCamera.h"
#include <SDL3/SDL.h>
#include <glm/gtc/matrix_transform.hpp>
#include <imgui.h>
 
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
    if (App && App->scene)
    {
        GameObject* targetGO = App->scene->GetSelectedGameObject();
        if (!targetGO && !App->scene->GetGameObjects().empty())
        {
            targetGO = App->scene->GetGameObjects().front();
        }

        if (targetGO)
        {
            ComponentTransform* transform = targetGO->GetComponent<ComponentTransform>();
            if (transform)
            {
                glm::vec3 worldPos = glm::vec3(transform->GetGlobalMatrix()[3]);
                target = worldPos + glm::vec3(0.0f, 2.0f, 0.0f);
            }
        }
    }
    Focus(target, 14.0f);
    LOG("Camera focused on model at (%.1f, %.1f, %.1f)", target.x, target.y, target.z);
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

    if (altHeld && lmbPressed)
    {
        isOrbiting = true;
        isFreeLooking = false;
        isPanning = false;
    }
    else if (mmbPressed || (altHeld && mmbPressed))
    {
        isPanning = true;
        isOrbiting = false;
        isFreeLooking = false;
    }
    else if (rmbPressed && !altHeld)
    {
        isFreeLooking = true;
        isOrbiting = false;
        isPanning = false;
    }
    else if (altHeld && rmbPressed)
    {
        float zoomDelta = mouseY * sensitivity * 0.5f;
        Position += Front * zoomDelta;
        CalculateViewMatrix();
        isFreeLooking = false;
        isOrbiting = false;
        isPanning = false;
    }
    else
    {
        isFreeLooking = false;
        isOrbiting = false;
        isPanning = false;
    }

    bool needRelativeMouse = (isFreeLooking || isOrbiting || isPanning);
    if (needRelativeMouse != relativeMouseActive)
    {
        if (App && App->window && App->window->GetWindow())
        {
            SDL_SetWindowRelativeMouseMode(App->window->GetWindow(), needRelativeMouse);
            relativeMouseActive = needRelativeMouse;
        }
    }

    if (isFreeLooking)
    {
        yaw += mouseX * sensitivity * (invertX ? -1.0f : 1.0f);
        pitch -= mouseY * sensitivity * (invertY ? -1.0f : 1.0f);
        pitch = glm::clamp(pitch, -89.0f, 89.0f);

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

        Reference = Position + Front * 10.0f;
        CalculateViewMatrix();
    }
    else if (isOrbiting)
    {
        float angleX = mouseX * sensitivity * (invertX ? -1.0f : 1.0f);
        float angleY = -mouseY * sensitivity * (invertY ? -1.0f : 1.0f);

        glm::vec3 offset = Position - Reference;
        float dist = glm::length(offset);
        if (dist < 0.01f)
        {
            dist = 1.0f;
            offset = glm::vec3(0.0f, 0.0f, 1.0f);
        }

        // Spherical coordinates around Reference: yaw (azimuth) and pitch (elevation)
        float currentYaw = glm::degrees(atan2(offset.z, offset.x));
        float currentPitch = glm::degrees(asin(glm::clamp(offset.y / dist, -0.999f, 0.999f)));

        currentYaw += angleX;
        currentPitch += angleY;
        currentPitch = glm::clamp(currentPitch, -89.0f, 89.0f);

        // Compute new position maintaining distance
        glm::vec3 newOffset;
        newOffset.x = dist * cos(glm::radians(currentPitch)) * cos(glm::radians(currentYaw));
        newOffset.y = dist * sin(glm::radians(currentPitch));
        newOffset.z = dist * cos(glm::radians(currentPitch)) * sin(glm::radians(currentYaw));

        Position = Reference + newOffset;
        Front = glm::normalize(Reference - Position);
        Right = glm::normalize(glm::cross(Front, glm::vec3(0.0f, 1.0f, 0.0f)));
        Up = glm::normalize(glm::cross(Right, Front));
        RecalculateAnglesFromVectors();
        CalculateViewMatrix();
    }
    else if (isPanning)
    {
        glm::vec3 panDelta = (-Right * mouseX + Up * mouseY) * (panSpeed * 0.005f);
        Position += panDelta;
        Reference += panDelta;
        CalculateViewMatrix();
    }

    if ((!io.WantCaptureMouse || sceneHovered) && io.MouseWheel != 0.0f)
    {
        float wheelDelta = io.MouseWheel * zoomSpeed;
        glm::vec3 toRef = Reference - Position;
        float dist = glm::length(toRef);

        if (wheelDelta > 0.0f) 
        {
            if (dist > 1.0f)
            {
                float step = glm::min(wheelDelta, dist - 0.5f);
                Position += Front * step;
            }
            else
            {
                Position += Front * wheelDelta;
            }
        }
        else 
        {
            Position += Front * wheelDelta;
        }
        CalculateViewMatrix();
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
