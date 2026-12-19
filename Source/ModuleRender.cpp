#include "ModuleRender.h"
#include "Application.h"
#include "ModuleWindow.h"
#include "ModuleCamera.h"
#include "ModuleScene.h"
#include "Shader.h"
#include "ComponentTransform.h"
#include "ComponentMesh.h"
#include "ComponentTexture.h"
#include "ComponentCamera.h"
#include "Frustum.h"
#include <glm/gtc/matrix_transform.hpp>
#include <functional>
#include <algorithm>
#include <cfloat>

// Fallback shader sources
static const char* fallbackVertexShader = R"(#version 460 core
layout (location = 0) in vec3 aPos;
layout (location = 1) in vec3 aNormal;
layout (location = 2) in vec2 aTexCoords;
layout (location = 3) in vec3 aColor;

out vec3 FragPos;
out vec3 Normal;
out vec2 TexCoords;
out vec3 VertexColor;

uniform mat4 model = mat4(1.0);
uniform mat4 view = mat4(1.0);
uniform mat4 projection = mat4(1.0);
uniform float outlineWidth = 0.0;

void main()
{
    FragPos = vec3(model * vec4(aPos, 1.0));
    Normal = mat3(transpose(inverse(model))) * aNormal;
    if (outlineWidth > 0.0)
    {
        vec3 n = (length(Normal) > 0.0001) ? normalize(Normal) : vec3(0.0);
        FragPos += n * outlineWidth;
    }
    TexCoords = aTexCoords;
    VertexColor = aColor;

    gl_Position = projection * view * vec4(FragPos, 1.0);
}
)";

static const char* fallbackFragmentShader = R"(#version 460 core
out vec4 FragColor;

in vec3 FragPos;
in vec3 Normal;
in vec2 TexCoords;
in vec3 VertexColor;

uniform sampler2D texture_diffuse1;
uniform bool useTexture = false;
uniform bool useLighting = true;
uniform bool useVertexColor = false;
uniform vec3 objectColor = vec3(0.8, 0.8, 0.8);
uniform vec3 lightDir = normalize(vec3(0.5, 1.0, 0.3));

void main()
{
    vec4 baseColor = useTexture
        ? texture(texture_diffuse1, TexCoords)
        : (useVertexColor ? vec4(VertexColor, 1.0) : vec4(objectColor, 1.0));

    if (useLighting)
    {
        vec3 norm = normalize(Normal);
        float diff = max(dot(norm, lightDir), 0.0);
        vec3 ambient = 0.4 * vec3(1.0);
        vec3 diffuse = diff * vec3(0.8);
        vec3 result = (ambient + diffuse) * baseColor.rgb;
        FragColor = vec4(result, baseColor.a);
    }
    else
    {
        FragColor = baseColor;
    }
}
)";

#include "GameObject.h"

void ModuleRender::DrawGameObject(const GameObject* go, unsigned int shaderProgram, unsigned int checkerTexID, bool globalShowChecker, const Frustum* cullingFrustum, const std::unordered_set<const GameObject*>* octreeVisibleSet, bool isSelectedSubtree)
{
    if (!go || !go->IsActive()) return;

    const GameObject* selectedGO = (App && App->scene) ? App->scene->GetSelectedGameObject() : nullptr;
    const bool selectedHere = isSelectedSubtree || (go == selectedGO);
    const ComponentTransform* transform = go->GetComponent<ComponentTransform>();
    const ComponentMesh* mesh = go->GetComponent<ComponentMesh>();
    const ComponentTexture* texture = go->GetComponent<ComponentTexture>();

    if (transform && mesh && mesh->GetVertexCount() > 0)
    {
        bool visible = true;
        if (cullingFrustum && go->GetGlobalAABB().IsValid())
        {
            if (go->IsStatic() && octreeVisibleSet != nullptr)
            {
                if (octreeVisibleSet->find(go) == octreeVisibleSet->end())
                {
                    visible = false;
                    ++culledObjectsCount;
                }
                else
                {
                    ++frustumTestsCount;
                    if (cullingFrustum->ContainsAABB(go->GetGlobalAABB()) == FrustumTestResult::OUTSIDE)
                    {
                        visible = false;
                        ++culledObjectsCount;
                    }
                }
            }
            else
            {
                ++frustumTestsCount;
                if (cullingFrustum->ContainsAABB(go->GetGlobalAABB()) == FrustumTestResult::OUTSIDE)
                {
                    visible = false;
                    ++culledObjectsCount;
                }
            }
        }

        if (visible)
        {
            ++renderedObjectsCount;

            glm::mat4 modelMatrix = transform->GetGlobalMatrix();
            glUniformMatrix4fv(glGetUniformLocation(shaderProgram, "model"), 1, GL_FALSE, &modelMatrix[0][0]);
            glUniform1f(glGetUniformLocation(shaderProgram, "outlineWidth"), 0.0f);

            bool useTexture = false;
            bool useChecker = globalShowChecker || (texture && texture->showChecker);

            if (useChecker && checkerTexID != 0)
            {
                glActiveTexture(GL_TEXTURE0);
                glBindTexture(GL_TEXTURE_2D, checkerTexID);
                glUniform1i(glGetUniformLocation(shaderProgram, "texture_diffuse1"), 0);
                useTexture = true;
            }
            else if (texture && texture->GetTextureID() != 0)
            {
                glActiveTexture(GL_TEXTURE0);
                glBindTexture(GL_TEXTURE_2D, texture->GetTextureID());
                glUniform1i(glGetUniformLocation(shaderProgram, "texture_diffuse1"), 0);
                useTexture = true;
            }

            glUniform1i(glGetUniformLocation(shaderProgram, "useLighting"), useLighting ? 1 : 0);
            glUniform1i(glGetUniformLocation(shaderProgram, "useTexture"), useTexture ? 1 : 0);
            glUniform1i(glGetUniformLocation(shaderProgram, "useVertexColor"), 0);
            glUniform3f(glGetUniformLocation(shaderProgram, "objectColor"), 0.75f, 0.75f, 0.75f);

            if (enableSelectionHighlight && selectedHere)
            {
                glEnable(GL_STENCIL_TEST);
                glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
                glStencilFunc(GL_ALWAYS, 1, 0xFF);
                glStencilMask(0xFF);
            }

            DrawMesh(mesh);

            if (enableSelectionHighlight && selectedHere)
            {
                glStencilMask(0x00);
                glDisable(GL_STENCIL_TEST);
            }

            DrawMeshNormals(mesh, shaderProgram);

            if (drawAABB || selectedHere)
            {
                const AABB& aabb = go->GetGlobalAABB();
                if (aabb.IsValid())
                {
                    glm::vec3 corners[8];
                    aabb.GetCorners(corners);
                    AddDebugBox(corners, glm::vec3(0.0f, 1.0f, 0.0f));
                }
            }
            if (drawOBB && go->HasValidOBB())
            {
                AddDebugBox(go->GetOBBCorners(), glm::vec3(0.2f, 0.5f, 1.0f));
            }
        }
    }

    if (drawCameraFrustums)
    {
        if (const ComponentCamera* cam = go->GetComponent<ComponentCamera>())
        {
            if (cam->IsActive())
            {
                glm::vec3 corners[8];
                cam->GetFrustum().GetCorners(corners);
                AddDebugBox(corners, glm::vec3(1.0f, 1.0f, 0.0f));
            }
        }
    }

    for (const GameObject* child : go->GetChildren())
    {
        DrawGameObject(child, shaderProgram, checkerTexID, globalShowChecker, cullingFrustum, octreeVisibleSet, selectedHere);
    }
}

void ModuleRender::DrawSelectionOutline(const GameObject* go, unsigned int shaderProgram)
{
    if (!go || !go->IsActive()) return;

    const ComponentTransform* transform = go->GetComponent<ComponentTransform>();
    const ComponentMesh* mesh = go->GetComponent<ComponentMesh>();

    if (transform && mesh && mesh->GetVertexCount() > 0)
    {
        const glm::mat4 modelMatrix = transform->GetGlobalMatrix();
        glUniformMatrix4fv(glGetUniformLocation(shaderProgram, "model"), 1, GL_FALSE, &modelMatrix[0][0]);
        DrawMesh(mesh);
    }

    for (const GameObject* child : go->GetChildren())
    {
        DrawSelectionOutline(child, shaderProgram);
    }
}

void ModuleRender::DrawMesh(const ComponentMesh* mesh) const
{
    if (mesh->GetVAO() == 0 || mesh->GetVertexCount() == 0) return;

    glBindVertexArray(mesh->GetVAO());
    if (mesh->GetIndexCount() > 0)
    {
        glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(mesh->GetIndexCount()), GL_UNSIGNED_INT, 0);
    }
    else
    {
        glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(mesh->GetVertexCount()));
    }
    glBindVertexArray(0);
}

void ModuleRender::DrawMeshNormals(const ComponentMesh* mesh, unsigned int shaderProgram) const
{
    if (!mesh->showNormalsPerVertex && !mesh->showNormalsPerFace) return;

    glUniform1i(glGetUniformLocation(shaderProgram, "useTexture"), 0);
    glUniform1i(glGetUniformLocation(shaderProgram, "useLighting"), 0);
    const GLint objColorLoc = glGetUniformLocation(shaderProgram, "objectColor");

    // Vertex normals (cyan)
    if (mesh->showNormalsPerVertex && mesh->GetVertexNormalsVAO() != 0 && mesh->GetVertexNormalsCount() > 0)
    {
        glUniform3f(objColorLoc, 0.0f, 1.0f, 1.0f);
        glBindVertexArray(mesh->GetVertexNormalsVAO());
        glDrawArrays(GL_LINES, 0, static_cast<GLsizei>(mesh->GetVertexNormalsCount()));
        glBindVertexArray(0);
    }

    // Face normals (yellow)
    if (mesh->showNormalsPerFace && mesh->GetFaceNormalsVAO() != 0 && mesh->GetFaceNormalsCount() > 0)
    {
        glUniform3f(objColorLoc, 1.0f, 1.0f, 0.0f);
        glBindVertexArray(mesh->GetFaceNormalsVAO());
        glDrawArrays(GL_LINES, 0, static_cast<GLsizei>(mesh->GetFaceNormalsCount()));
        glBindVertexArray(0);
    }
}

static ComponentCamera* FindMainCameraRecursive(GameObject* go)
{
    if (!go || !go->IsActive()) return nullptr;
    if (ComponentCamera* cam = go->GetComponent<ComponentCamera>())
    {
        if (cam->IsActive() && cam->IsMainCamera())
        {
            return cam;
        }
    }
    for (GameObject* child : go->GetChildren())
    {
        if (ComponentCamera* found = FindMainCameraRecursive(child))
        {
            return found;
        }
    }
    return nullptr;
}

ComponentCamera* ModuleRender::FindMainGameCamera() const
{
    if (!App || !App->scene) return nullptr;
    for (GameObject* go : App->scene->GetGameObjects())
    {
        if (ComponentCamera* found = FindMainCameraRecursive(go))
        {
            return found;
        }
    }
    return nullptr;
}

void ModuleRender::RebuildOctree()
{
    octree.Clear();
    staticObjectsCount = 0;
    dynamicObjectsCount = 0;

    std::vector<GameObject*> staticObjs;
    AABB worldLimits;

    std::function<void(GameObject*)> collect = [&](GameObject* go) {
        if (!go) return;
        const ComponentMesh* mesh = go->GetComponent<ComponentMesh>();
        if (mesh && mesh->GetVertexCount() > 0 && go->GetGlobalAABB().IsValid())
        {
            if (go->IsStatic())
            {
                ++staticObjectsCount;
                staticObjs.push_back(go);
                worldLimits.Enclose(go->GetGlobalAABB());
            }
            else
            {
                ++dynamicObjectsCount;
            }
        }
        for (GameObject* child : go->GetChildren())
        {
            collect(child);
        }
    };

    if (App && App->scene)
    {
        for (GameObject* go : App->scene->GetGameObjects())
        {
            collect(go);
        }
    }

    if (worldLimits.IsValid())
    {
        worldLimits.min -= glm::vec3(0.5f);
        worldLimits.max += glm::vec3(0.5f);
        octree.Create(worldLimits, 4, 6);
        for (GameObject* go : staticObjs)
        {
            octree.Insert(go);
        }
    }

    octreeDirty = false;
}

GameObject* ModuleRender::PickGameObject(const Ray& worldRay)
{
    if (octreeDirty)
    {
        RebuildOctree();
    }

    lastPickingRay = worldRay;
    hasLastPickingRay = true;
    lastPickingRayLength = (App && App->camera) ? App->camera->GetFarPlane() : 200.0f;

    int testCount = 0;
    std::vector<std::pair<GameObject*, float>> candidates;

    auto testObjectAABB = [&](GameObject* go) {
        if (!go || !go->IsActive()) return;
        const ComponentMesh* mesh = go->GetComponent<ComponentMesh>();
        if (!mesh || mesh->GetVertexCount() == 0) return;

        ++testCount;
        float dist = 0.0f;
        if (worldRay.Intersects(go->GetGlobalAABB(), dist))
        {
            candidates.emplace_back(go, dist);
        }
    };

    if (useOctree)
    {
        std::vector<GameObject*> staticHits;
        octree.Intersect(staticHits, worldRay, &testCount);
        std::unordered_set<GameObject*> staticSet(staticHits.begin(), staticHits.end());

        for (GameObject* go : staticSet)
        {
            testObjectAABB(go);
        }

        std::function<void(GameObject*)> walkDynamic = [&](GameObject* go) {
            if (!go || !go->IsActive()) return;
            if (!go->IsStatic())
            {
                testObjectAABB(go);
            }
            for (GameObject* child : go->GetChildren()) walkDynamic(child);
        };
        if (App && App->scene)
        {
            for (GameObject* rootGo : App->scene->GetGameObjects()) walkDynamic(rootGo);
        }
    }
    else
    {
        std::function<void(GameObject*)> walkAll = [&](GameObject* go) {
            if (!go || !go->IsActive()) return;
            testObjectAABB(go);
            for (GameObject* child : go->GetChildren()) walkAll(child);
        };
        if (App && App->scene)
        {
            for (GameObject* rootGo : App->scene->GetGameObjects()) walkAll(rootGo);
        }
    }

    std::sort(candidates.begin(), candidates.end(),
              [](const auto& a, const auto& b) { return a.second < b.second; });

    GameObject* closestGO = nullptr;
    float closestDist = FLT_MAX;

    for (const auto& entry : candidates)
    {
        if (entry.second > closestDist)
        {
            break;
        }

        GameObject* go = entry.first;
        const ComponentTransform* transform = go->GetComponent<ComponentTransform>();
        const ComponentMesh* mesh = go->GetComponent<ComponentMesh>();
        if (!transform || !mesh) continue;

        const glm::mat4 invGlobal = glm::inverse(transform->GetGlobalMatrix());
        Ray localRay;
        localRay.origin = glm::vec3(invGlobal * glm::vec4(worldRay.origin, 1.0f));
        localRay.direction = glm::vec3(invGlobal * glm::vec4(worldRay.direction, 0.0f));

        const auto& verts = mesh->GetVertices();
        const auto& inds = mesh->GetIndices();

        if (!inds.empty())
        {
            for (size_t i = 0; i + 2 < inds.size(); i += 3)
            {
                ++testCount;
                float triDist = 0.0f;
                if (localRay.IntersectsTriangle(verts[inds[i]].Position,
                                                verts[inds[i + 1]].Position,
                                                verts[inds[i + 2]].Position,
                                                triDist))
                {
                    if (triDist < closestDist)
                    {
                        closestDist = triDist;
                        closestGO = go;
                    }
                }
            }
        }
        else
        {
            for (size_t i = 0; i + 2 < verts.size(); i += 3)
            {
                ++testCount;
                float triDist = 0.0f;
                if (localRay.IntersectsTriangle(verts[i].Position,
                                                verts[i + 1].Position,
                                                verts[i + 2].Position,
                                                triDist))
                {
                    if (triDist < closestDist)
                    {
                        closestDist = triDist;
                        closestGO = go;
                    }
                }
            }
        }
    }

    if (closestGO)
    {
        lastPickingRayLength = closestDist;
        LOG("[Picking] Selected '%s' (dist=%.2f, tests=%d)", closestGO->GetName().c_str(), closestDist, testCount);
    }
    else
    {
        LOG("[Picking] Nothing hit (deselected, tests=%d)", testCount);
    }

    if (App && App->scene)
    {
        App->scene->SetSelectedGameObject(closestGO);
    }
    return closestGO;
}

ModuleRender::ModuleRender() {}
ModuleRender::~ModuleRender() {}

bool ModuleRender::Init()
{
    LOG("Creating 3D Renderer context");

    context = SDL_GL_CreateContext(App->window->GetWindow());
    if (!context) return false;

    if (gladLoadGLLoader(reinterpret_cast<GLADloadproc>(SDL_GL_GetProcAddress)) == 0) return false;

    glViewport(0, 0, App->window->GetWidth(), App->window->GetHeight());
    glClearColor(clearColor[0], clearColor[1], clearColor[2], clearColor[3]);
    glEnable(GL_DEPTH_TEST);

    // Initialize default shader
    defaultShader = new Shader();
    if (!defaultShader->LoadFromFile("assets/shaders/default.vert", "assets/shaders/default.frag"))
    {
        LOG("Loading fallback shader from memory");
        if (!defaultShader->LoadFromSource(fallbackVertexShader, fallbackFragmentShader))
        {
            LOG("Failed to compile default shader");
            return false;
        }
    }

    CreateCheckerTexture();
    CreateGridBuffers();
    CreateSceneFBO(sceneWidth, sceneHeight);

    return true;
}

void ModuleRender::CreateGridBuffers()
{
    DestroyGridBuffers();

    std::vector<glm::vec3> gridLines;
    int halfCount = static_cast<int>(gridSize / gridStep);

    for (int i = -halfCount; i <= halfCount; ++i)
    {
        if (i == 0) continue; // Skip main axes lines (drawn separately with colors)
        float pos = i * gridStep;
        // Parallel to Z axis
        gridLines.push_back(glm::vec3(pos, 0.0f, -gridSize));
        gridLines.push_back(glm::vec3(pos, 0.0f, gridSize));

        // Parallel to X axis
        gridLines.push_back(glm::vec3(-gridSize, 0.0f, pos));
        gridLines.push_back(glm::vec3(gridSize, 0.0f, pos));
    }

    gridVertexCount = gridLines.size();

    glGenVertexArrays(1, &gridVAO);
    glGenBuffers(1, &gridVBO);

    glBindVertexArray(gridVAO);
    glBindBuffer(GL_ARRAY_BUFFER, gridVBO);
    glBufferData(GL_ARRAY_BUFFER, gridLines.size() * sizeof(glm::vec3), gridLines.data(), GL_STATIC_DRAW);

    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(glm::vec3), (void*)0);

    // Axes lines: X (Red), Z (Blue), Y (Green at origin)
    std::vector<glm::vec3> axesLines = {
        // X axis (Red)
        glm::vec3(-gridSize, 0.0f, 0.0f), glm::vec3(gridSize, 0.0f, 0.0f),
        // Z axis (Blue)
        glm::vec3(0.0f, 0.0f, -gridSize), glm::vec3(0.0f, 0.0f, gridSize),
        // Y axis (Green, vertical at origin)
        glm::vec3(0.0f, 0.0f, 0.0f), glm::vec3(0.0f, 5.0f, 0.0f)
    };
    gridAxisVertexCount = axesLines.size();

    glGenVertexArrays(1, &gridAxisVAO);
    glGenBuffers(1, &gridAxisVBO);

    glBindVertexArray(gridAxisVAO);
    glBindBuffer(GL_ARRAY_BUFFER, gridAxisVBO);
    glBufferData(GL_ARRAY_BUFFER, axesLines.size() * sizeof(glm::vec3), axesLines.data(), GL_STATIC_DRAW);

    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(glm::vec3), (void*)0);

    glBindVertexArray(0);
}

void ModuleRender::DestroyGridBuffers()
{
    if (gridVAO != 0) { glDeleteVertexArrays(1, &gridVAO); gridVAO = 0; }
    if (gridVBO != 0) { glDeleteBuffers(1, &gridVBO); gridVBO = 0; }
    if (gridAxisVAO != 0) { glDeleteVertexArrays(1, &gridAxisVAO); gridAxisVAO = 0; }
    if (gridAxisVBO != 0) { glDeleteBuffers(1, &gridAxisVBO); gridAxisVBO = 0; }
    gridVertexCount = 0;
    gridAxisVertexCount = 0;
}

void ModuleRender::DrawGrid()
{
    if (gridVAO == 0 || !defaultShader) return;

    glm::mat4 modelMatrix = glm::mat4(1.0f);
    glUniformMatrix4fv(glGetUniformLocation(defaultShader->GetProgramID(), "model"), 1, GL_FALSE, &modelMatrix[0][0]);
    glUniform1i(glGetUniformLocation(defaultShader->GetProgramID(), "useTexture"), 0);
    glUniform1i(glGetUniformLocation(defaultShader->GetProgramID(), "useLighting"), 0);

    // Subtle dark-gray grid lines
    glUniform3f(glGetUniformLocation(defaultShader->GetProgramID(), "objectColor"), 0.35f, 0.35f, 0.35f);
    glBindVertexArray(gridVAO);
    glDrawArrays(GL_LINES, 0, static_cast<GLsizei>(gridVertexCount));

    // Colored center axes
    if (showGridAxes && gridAxisVAO != 0)
    {
        glBindVertexArray(gridAxisVAO);

        // X axis (Red)
        glUniform3f(glGetUniformLocation(defaultShader->GetProgramID(), "objectColor"), 0.85f, 0.2f, 0.2f);
        glDrawArrays(GL_LINES, 0, 2);

        // Z axis (Blue)
        glUniform3f(glGetUniformLocation(defaultShader->GetProgramID(), "objectColor"), 0.2f, 0.4f, 0.85f);
        glDrawArrays(GL_LINES, 2, 2);

        // Y axis (Green)
        glUniform3f(glGetUniformLocation(defaultShader->GetProgramID(), "objectColor"), 0.2f, 0.85f, 0.2f);
        glDrawArrays(GL_LINES, 4, 2);
    }

    glBindVertexArray(0);
}

void ModuleRender::AddDebugLine(const glm::vec3& a, const glm::vec3& b, const glm::vec3& color)
{
    debugLineVertices.push_back({ a, color });
    debugLineVertices.push_back({ b, color });
}

void ModuleRender::AddDebugBox(const glm::vec3 corners[8], const glm::vec3& color)
{
    const int edges[12][2] = {
        {0, 1}, {1, 2}, {2, 3}, {3, 0},
        {4, 5}, {5, 6}, {6, 7}, {7, 4},
        {0, 4}, {1, 5}, {2, 6}, {3, 7}
    };
    for (int i = 0; i < 12; ++i)
    {
        AddDebugLine(corners[edges[i][0]], corners[edges[i][1]], color);
    }
}

void ModuleRender::RenderDebugLines()
{
    if (debugLineVertices.empty() || !defaultShader) return;

    if (debugLineVAO == 0)
    {
        glGenVertexArrays(1, &debugLineVAO);
        glGenBuffers(1, &debugLineVBO);

        glBindVertexArray(debugLineVAO);
        glBindBuffer(GL_ARRAY_BUFFER, debugLineVBO);

        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(DebugVertex), (void*)offsetof(DebugVertex, pos));

        glEnableVertexAttribArray(3);
        glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, sizeof(DebugVertex), (void*)offsetof(DebugVertex, color));

        glBindVertexArray(0);
    }

    glBindBuffer(GL_ARRAY_BUFFER, debugLineVBO);
    if (debugLineVertices.size() > debugLineCapacity)
    {
        debugLineCapacity = debugLineVertices.size() * 2;
        glBufferData(GL_ARRAY_BUFFER, debugLineCapacity * sizeof(DebugVertex), nullptr, GL_DYNAMIC_DRAW);
    }
    glBufferSubData(GL_ARRAY_BUFFER, 0, debugLineVertices.size() * sizeof(DebugVertex), debugLineVertices.data());
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    const GLuint prog = defaultShader->GetProgramID();
    const glm::mat4 identity(1.0f);
    glUniformMatrix4fv(glGetUniformLocation(prog, "model"), 1, GL_FALSE, &identity[0][0]);
    glUniform1i(glGetUniformLocation(prog, "useTexture"), 0);
    glUniform1i(glGetUniformLocation(prog, "useLighting"), 0);
    glUniform1i(glGetUniformLocation(prog, "useVertexColor"), 1);

    glBindVertexArray(debugLineVAO);
    glDrawArrays(GL_LINES, 0, static_cast<GLsizei>(debugLineVertices.size()));
    glBindVertexArray(0);

    glUniform1i(glGetUniformLocation(prog, "useVertexColor"), 0);
    debugLineVertices.clear();
}

void ModuleRender::DestroyDebugLineBuffers()
{
    if (debugLineVAO != 0) { glDeleteVertexArrays(1, &debugLineVAO); debugLineVAO = 0; }
    if (debugLineVBO != 0) { glDeleteBuffers(1, &debugLineVBO); debugLineVBO = 0; }
    debugLineCapacity = 0;
    debugLineVertices.clear();
}

void ModuleRender::CreateCheckerTexture()
{
    const int checkSize = 64;
    unsigned char checkerImage[checkSize][checkSize][4];
    for (int i = 0; i < checkSize; i++)
    {
        for (int j = 0; j < checkSize; j++)
        {
            int c = ((((i & 0x8) == 0) ^ ((j & 0x8) == 0))) * 255;
            checkerImage[i][j][0] = (unsigned char)c;
            checkerImage[i][j][1] = (unsigned char)c;
            checkerImage[i][j][2] = (unsigned char)c;
            checkerImage[i][j][3] = (unsigned char)255;
        }
    }

    glGenTextures(1, &checkerTextureID);
    glBindTexture(GL_TEXTURE_2D, checkerTextureID);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, checkSize, checkSize, 0, GL_RGBA, GL_UNSIGNED_BYTE, checkerImage);
    glBindTexture(GL_TEXTURE_2D, 0);
}

bool ModuleRender::CreateSceneFBO(int width, int height)
{
    if (width <= 0 || height <= 0) return false;
    DestroySceneFBO();

    sceneWidth = width;
    sceneHeight = height;

    glGenFramebuffers(1, &sceneFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, sceneFBO);

    glGenTextures(1, &sceneColorTexture);
    glBindTexture(GL_TEXTURE_2D, sceneColorTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, sceneColorTexture, 0);

    glGenRenderbuffers(1, &sceneDepthRBO);
    glBindRenderbuffer(GL_RENDERBUFFER, sceneDepthRBO);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, width, height);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, sceneDepthRBO);

    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
    {
        LOG("[ModuleRender] ERROR: Scene Framebuffer is incomplete!");
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        return false;
    }

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    return true;
}

void ModuleRender::DestroySceneFBO()
{
    if (sceneFBO != 0)
    {
        glDeleteFramebuffers(1, &sceneFBO);
        sceneFBO = 0;
    }
    if (sceneColorTexture != 0)
    {
        glDeleteTextures(1, &sceneColorTexture);
        sceneColorTexture = 0;
    }
    if (sceneDepthRBO != 0)
    {
        glDeleteRenderbuffers(1, &sceneDepthRBO);
        sceneDepthRBO = 0;
    }
}

void ModuleRender::BindSceneFBO()
{
    glBindFramebuffer(GL_FRAMEBUFFER, sceneFBO);
    glViewport(0, 0, sceneWidth, sceneHeight);
}

void ModuleRender::UnbindSceneFBO()
{
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (App && App->window)
    {
        glViewport(0, 0, App->window->GetWidth(), App->window->GetHeight());
    }
}

UpdateStatus ModuleRender::PreUpdate()
{
    BindSceneFBO();

    glm::vec4 bg(clearColor[0], clearColor[1], clearColor[2], clearColor[3]);
    if (App && App->camera)
    {
        bg = App->camera->GetBackgroundColor();
        clearColor[0] = bg.r;
        clearColor[1] = bg.g;
        clearColor[2] = bg.b;
        clearColor[3] = bg.a;
    }
    glClearColor(bg.r, bg.g, bg.b, bg.a);
    glStencilMask(0xFF);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    glStencilMask(0x00);
    glDisable(GL_STENCIL_TEST);

    if (depthTest)
        glEnable(GL_DEPTH_TEST);
    else
        glDisable(GL_DEPTH_TEST);

    if (cullFace)
        glEnable(GL_CULL_FACE);
    else
        glDisable(GL_CULL_FACE);

    glPolygonMode(GL_FRONT_AND_BACK, wireframe ? GL_LINE : GL_FILL);

    return UPDATE_CONTINUE;
}

UpdateStatus ModuleRender::Update()
{
    if (defaultShader != nullptr)
    {
        defaultShader->Use();

        // Camera View & Projection transformation matrices
        glm::mat4 view = (App && App->camera) ? App->camera->GetViewMatrix() : glm::mat4(1.0f);
        glm::mat4 projection = (App && App->camera) ? App->camera->GetProjectionMatrix() : glm::mat4(1.0f);

        defaultShader->SetMat4("view", view);
        defaultShader->SetMat4("projection", projection);
        defaultShader->SetBool("useLighting", useLighting);

        // Render 3D Grid
        if (showGrid)
        {
            DrawGrid();
        }

        if (octreeDirty)
        {
            RebuildOctree();
        }

        renderedObjectsCount = 0;
        culledObjectsCount = 0;
        frustumTestsCount = 0;

        const Frustum* cullingFrustum = nullptr;
        if (enableFrustumCulling)
        {
            if (ComponentCamera* mainCam = FindMainGameCamera())
            {
                if (mainCam->IsFrustumCullingEnabled())
                {
                    cullingFrustum = &mainCam->GetFrustum();
                }
            }
            else if (App && App->camera)
            {
                cullingFrustum = &App->camera->GetEditorCamera().GetFrustum();
            }
        }

        std::unordered_set<const GameObject*> octreeVisibleSet;
        const std::unordered_set<const GameObject*>* octreeSetPtr = nullptr;
        if (cullingFrustum && useOctree)
        {
            std::vector<GameObject*> staticCandidates;
            octree.Intersect(staticCandidates, *cullingFrustum, &frustumTestsCount);
            octreeVisibleSet.insert(staticCandidates.begin(), staticCandidates.end());
            octreeSetPtr = &octreeVisibleSet;
        }

        // Render all GameObjects in scene
        for (GameObject* go : App->scene->GetGameObjects())
        {
            if (go)
            {
                DrawGameObject(go, defaultShader->GetProgramID(), checkerTextureID, showCheckerTexture, cullingFrustum, octreeSetPtr);
            }
        }

        const GameObject* selectedGO = (App && App->scene) ? App->scene->GetSelectedGameObject() : nullptr;
        if (enableSelectionHighlight && selectedGO != nullptr)
        {
            const GLuint prog = defaultShader->GetProgramID();
            glEnable(GL_STENCIL_TEST);
            glStencilFunc(GL_NOTEQUAL, 1, 0xFF);
            glStencilMask(0x00);
            glDepthMask(GL_FALSE);
            glDisable(GL_DEPTH_TEST);
            glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);

            glUniform1i(glGetUniformLocation(prog, "useTexture"), 0);
            glUniform1i(glGetUniformLocation(prog, "useLighting"), 0);
            glUniform1i(glGetUniformLocation(prog, "useVertexColor"), 0);
            glUniform3f(glGetUniformLocation(prog, "objectColor"), outlineColor.r, outlineColor.g, outlineColor.b);
            glUniform1f(glGetUniformLocation(prog, "outlineWidth"), outlineWidth);

            DrawSelectionOutline(selectedGO, prog);

            glUniform1f(glGetUniformLocation(prog, "outlineWidth"), 0.0f);
            glStencilMask(0xFF);
            glStencilFunc(GL_ALWAYS, 0, 0xFF);
            glDisable(GL_STENCIL_TEST);
            glDepthMask(GL_TRUE);
            if (depthTest)
                glEnable(GL_DEPTH_TEST);
            else
                glDisable(GL_DEPTH_TEST);
            glPolygonMode(GL_FRONT_AND_BACK, wireframe ? GL_LINE : GL_FILL);
        }

        if (drawOctree)
        {
            std::vector<AABB> nodeBoxes;
            octree.CollectNodeBoxes(nodeBoxes);
            for (const AABB& box : nodeBoxes)
            {
                glm::vec3 corners[8];
                box.GetCorners(corners);
                AddDebugBox(corners, glm::vec3(0.0f, 0.85f, 1.0f));
            }
        }

        if (drawPickingRay && hasLastPickingRay)
        {
            AddDebugLine(lastPickingRay.origin,
                         lastPickingRay.origin + lastPickingRay.direction * lastPickingRayLength,
                         glm::vec3(1.0f, 0.1f, 0.1f));
        }

        RenderDebugLines();

        defaultShader->Unuse();
    }

    UnbindSceneFBO();

    return UPDATE_CONTINUE;
}

UpdateStatus ModuleRender::PostUpdate()
{
    return UPDATE_CONTINUE;
}

bool ModuleRender::CleanUp()
{
    LOG("Destroying 3D Renderer");

    octree.Clear();

    DestroyGridBuffers();
    DestroyDebugLineBuffers();
    DestroySceneFBO();

    if (checkerTextureID != 0)
    {
        glDeleteTextures(1, &checkerTextureID);
        checkerTextureID = 0;
    }

    if (defaultShader != nullptr)
    {
        defaultShader->CleanUp();
        delete defaultShader;
        defaultShader = nullptr;
    }

    if (context != nullptr)
    {
        SDL_GL_DestroyContext(context);
        context = nullptr;
    }

    return true;
}
