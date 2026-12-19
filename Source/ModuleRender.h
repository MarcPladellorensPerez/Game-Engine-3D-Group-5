#pragma once
#include "Module.h"
#include "Octree.h"
#include <SDL3/SDL.h>
#include <glad/glad.h>
#include <glm/glm.hpp>
#include <string>
#include <vector>
#include <unordered_set>

class Shader;
class GameObject;
class ComponentMesh;
class Frustum;
class ComponentCamera;

class ModuleRender : public Module
{
public:
    ModuleRender();
    virtual ~ModuleRender();

    bool Init() override;
    UpdateStatus PreUpdate() override;
    UpdateStatus Update() override;
    UpdateStatus PostUpdate() override;
    bool CleanUp() override;

    void DrawGameObject(const GameObject* go, unsigned int shaderProgram, unsigned int checkerTexID, bool globalShowChecker, const Frustum* cullingFrustum = nullptr, const std::unordered_set<const GameObject*>* octreeVisibleSet = nullptr, bool isSelectedSubtree = false);
    void DrawSelectionOutline(const GameObject* go, unsigned int shaderProgram);
    ComponentCamera* FindMainGameCamera() const;

    void InvalidateOctree() { octreeDirty = true; }
    void RebuildOctree();
    const Octree& GetOctree() const { return octree; }

    GameObject* PickGameObject(const Ray& worldRay);

    // Scene Framebuffer for ImGui Viewport
    bool CreateSceneFBO(int width, int height);
    void DestroySceneFBO();
    void BindSceneFBO();
    void UnbindSceneFBO();

    GLuint GetSceneTextureID() const { return sceneColorTexture; }
    int GetSceneWidth() const { return sceneWidth; }
    int GetSceneHeight() const { return sceneHeight; }

public:
    SDL_GLContext GetContext() const { return context; }
    Shader* GetDefaultShader() const { return defaultShader; }
    unsigned int GetCheckerTextureID() const { return checkerTextureID; }

    float clearColor[4] = { 0.15f, 0.15f, 0.15f, 1.0f };
    bool wireframe = false;
    bool depthTest = true;
    bool cullFace = false;
    bool vsync = true;
    bool showCheckerTexture = false;
    bool useLighting = true;
    bool drawAABB = false;
    bool drawOBB = false;
    bool enableFrustumCulling = true;
    bool drawCameraFrustums = true;
    bool useOctree = true;
    bool drawOctree = false;
    bool drawPickingRay = false;
    bool enableSelectionHighlight = true;
    glm::vec3 outlineColor{1.0f, 0.5f, 0.0f};
    float outlineWidth = 0.03f;
    int renderedObjectsCount = 0;
    int culledObjectsCount = 0;
    int frustumTestsCount = 0;
    size_t staticObjectsCount = 0;
    size_t dynamicObjectsCount = 0;

    // 3D Grid
    bool showGrid = true;
    bool showGridAxes = true;
    float gridSize = 64.0f;
    float gridStep = 1.0f;

    void CreateGridBuffers();
    void DrawGrid();
    void DestroyGridBuffers();

    // Debug lines (single draw call at end of frame)
    void AddDebugLine(const glm::vec3& a, const glm::vec3& b, const glm::vec3& color);
    void AddDebugBox(const glm::vec3 corners[8], const glm::vec3& color);
    void RenderDebugLines();
    void DestroyDebugLineBuffers();

private:
    void CreateCheckerTexture();
    void DrawMesh(const ComponentMesh* mesh) const;
    void DrawMeshNormals(const ComponentMesh* mesh, unsigned int shaderProgram) const;

private:
    SDL_GLContext context = nullptr;
    GLuint checkerTextureID = 0;
    Shader* defaultShader = nullptr;
    Octree octree;
    bool octreeDirty = true;
    Ray lastPickingRay;
    bool hasLastPickingRay = false;
    float lastPickingRayLength = 100.0f;

    // Scene Framebuffer Object
    GLuint sceneFBO = 0;
    GLuint sceneColorTexture = 0;
    GLuint sceneDepthRBO = 0;
    int sceneWidth = 1280;
    int sceneHeight = 720;

    // Grid buffers
    unsigned int gridVAO = 0;
    unsigned int gridVBO = 0;
    size_t gridVertexCount = 0;

    unsigned int gridAxisVAO = 0;
    unsigned int gridAxisVBO = 0;
    size_t gridAxisVertexCount = 0;

    struct DebugVertex {
        glm::vec3 pos;
        glm::vec3 color;
    };
    unsigned int debugLineVAO = 0;
    unsigned int debugLineVBO = 0;
    size_t debugLineCapacity = 0;
    std::vector<DebugVertex> debugLineVertices;
};
