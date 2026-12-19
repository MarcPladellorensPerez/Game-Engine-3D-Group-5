#ifndef _USE_MATH_DEFINES
#define _USE_MATH_DEFINES
#endif
#include "ComponentMesh.h"
#include "CustomFormat.h"
#include "Application.h"
#include "ModuleResources.h"
#include "GameObject.h"
#include <glad/glad.h>
#include <cmath>
#include "Globals.h"
#include <rapidjson/document.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#ifndef M_PI_2
#define M_PI_2 1.57079632679489661923
#endif

ComponentMesh::ComponentMesh(GameObject* owner)
    : Component(owner, ComponentType::MESH)
{
}

ComponentMesh::~ComponentMesh()
{
    CleanUp();
}

void ComponentMesh::CleanUp()
{
    if (meshUID != 0)
    {
        if (hasResourceRef && App && App->resources)
        {
            App->resources->ReleaseResource(meshUID);
            hasResourceRef = false;
        }
        meshUID = 0;
        VAO = 0;
        VBO = 0;
        EBO = 0;
    }
    else
    {
        if (VAO != 0) { glDeleteVertexArrays(1, &VAO); VAO = 0; }
        if (VBO != 0) { glDeleteBuffers(1, &VBO); VBO = 0; }
        if (EBO != 0) { glDeleteBuffers(1, &EBO); EBO = 0; }
    }

    if (vertexNormalsVAO != 0) { glDeleteVertexArrays(1, &vertexNormalsVAO); vertexNormalsVAO = 0; }
    if (vertexNormalsVBO != 0) { glDeleteBuffers(1, &vertexNormalsVBO); vertexNormalsVBO = 0; }

    if (faceNormalsVAO != 0) { glDeleteVertexArrays(1, &faceNormalsVAO); faceNormalsVAO = 0; }
    if (faceNormalsVBO != 0) { glDeleteBuffers(1, &faceNormalsVBO); faceNormalsVBO = 0; }

    vertices.clear();
    indices.clear();
    vertexNormalsCount = 0;
    faceNormalsCount = 0;
    if (owner) owner->MarkBoundsDirty();
}

void ComponentMesh::SetResourceMesh(uint64_t uid)
{
    if (uid == 0)
    {
        CleanUp();
        meshName = "None";
        return;
    }
    if (meshUID == uid && hasResourceRef) return;
    CleanUp();
    if (!App || !App->resources) return;
    ResourceMesh* res = App->resources->RequestMesh(uid);
    if (res)
    {
        meshUID = res->uid;
        hasResourceRef = true;
        meshName = res->name;
        aabbMin = res->aabbMin;
        aabbMax = res->aabbMax;
        VAO = res->VAO;
        VBO = res->VBO;
        EBO = res->EBO;
        vertices = res->vertices;
        indices = res->indices;
        GenerateNormalsBuffers();
        if (owner) owner->MarkBoundsDirty();
    }
}

void ComponentMesh::SetResourceMesh(const std::string& libraryPath)
{
    if (!App || !App->resources) return;
    uint64_t uid = App->resources->FindUIDByLibraryPath(libraryPath);
    if (uid == 0) uid = App->resources->FindUIDByAssetPath(libraryPath);
    if (uid != 0)
    {
        SetResourceMesh(uid);
    }
}

void ComponentMesh::SetDeferredResourceUID(uint64_t uid, const std::string& name)
{
    CleanUp();
    meshUID = uid;
    meshName = name;
    hasResourceRef = false;
}

void ComponentMesh::ReleaseResourceReference()
{
    if (meshUID != 0 && hasResourceRef && App && App->resources)
    {
        App->resources->ReleaseResource(meshUID);
        hasResourceRef = false;
        VAO = 0;
        VBO = 0;
        EBO = 0;
    }
}

void ComponentMesh::AcquireResourceReference()
{
    if (meshUID != 0 && !hasResourceRef && App && App->resources)
    {
        ResourceMesh* res = App->resources->RequestMesh(meshUID);
        if (res)
        {
            hasResourceRef = true;
            meshName = res->name;
            aabbMin = res->aabbMin;
            aabbMax = res->aabbMax;
            VAO = res->VAO;
            VBO = res->VBO;
            EBO = res->EBO;
            vertices = res->vertices;
            indices = res->indices;
            if (vertexNormalsVAO != 0) { glDeleteVertexArrays(1, &vertexNormalsVAO); vertexNormalsVAO = 0; }
            if (vertexNormalsVBO != 0) { glDeleteBuffers(1, &vertexNormalsVBO); vertexNormalsVBO = 0; }
            if (faceNormalsVAO != 0) { glDeleteVertexArrays(1, &faceNormalsVAO); faceNormalsVAO = 0; }
            if (faceNormalsVBO != 0) { glDeleteBuffers(1, &faceNormalsVBO); faceNormalsVBO = 0; }
            vertexNormalsCount = 0;
            faceNormalsCount = 0;
            GenerateNormalsBuffers();
            if (owner) owner->MarkBoundsDirty();
        }
    }
}

void ComponentMesh::SyncWithResource()
{
    if (meshUID != 0 && hasResourceRef && App && App->resources)
    {
        Resource* base = App->resources->GetResource(meshUID);
        if (base && base->type == ResourceType::MESH && base->isLoaded)
        {
            ResourceMesh* res = static_cast<ResourceMesh*>(base);
            meshName = res->name;
            aabbMin = res->aabbMin;
            aabbMax = res->aabbMax;
            VAO = res->VAO;
            VBO = res->VBO;
            EBO = res->EBO;
            vertices = res->vertices;
            indices = res->indices;
            if (vertexNormalsVAO != 0) { glDeleteVertexArrays(1, &vertexNormalsVAO); vertexNormalsVAO = 0; }
            if (vertexNormalsVBO != 0) { glDeleteBuffers(1, &vertexNormalsVBO); vertexNormalsVBO = 0; }
            if (faceNormalsVAO != 0) { glDeleteVertexArrays(1, &faceNormalsVAO); faceNormalsVAO = 0; }
            if (faceNormalsVBO != 0) { glDeleteBuffers(1, &faceNormalsVBO); faceNormalsVBO = 0; }
            vertexNormalsCount = 0;
            faceNormalsCount = 0;
            GenerateNormalsBuffers();
            if (owner) owner->MarkBoundsDirty();
        }
    }
}

void ComponentMesh::InitBuffers(const std::vector<Vertex>& verts, const std::vector<unsigned int>& inds)
{
    CleanUp();

    vertices = verts;
    indices = inds;

    if (!vertices.empty())
    {
        aabbMin = vertices[0].Position;
        aabbMax = vertices[0].Position;
        for (const auto& v : vertices)
        {
            aabbMin = glm::min(aabbMin, v.Position);
            aabbMax = glm::max(aabbMax, v.Position);
        }
    }
    else
    {
        aabbMin = glm::vec3(0.0f);
        aabbMax = glm::vec3(0.0f);
    }

    glGenVertexArrays(1, &VAO);
    glGenBuffers(1, &VBO);

    glBindVertexArray(VAO);

    glBindBuffer(GL_ARRAY_BUFFER, VBO);
    glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(Vertex), vertices.data(), GL_STATIC_DRAW);

    if (!indices.empty())
    {
        glGenBuffers(1, &EBO);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, EBO);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(unsigned int), indices.data(), GL_STATIC_DRAW);
    }

    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, Position));

    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, Normal));

    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, TexCoords));

    glBindVertexArray(0);

    GenerateNormalsBuffers();
    if (owner) owner->MarkBoundsDirty();
}

void ComponentMesh::GenerateNormalsBuffers()
{
    if (vertices.empty()) return;

    const float normalLength = 0.2f;

    // Vertex normals
    std::vector<glm::vec3> vertNormalLines;
    vertNormalLines.reserve(vertices.size() * 2);
    for (const auto& v : vertices)
    {
        vertNormalLines.push_back(v.Position);
        vertNormalLines.push_back(v.Position + v.Normal * normalLength);
    }

    if (!vertNormalLines.empty())
    {
        glGenVertexArrays(1, &vertexNormalsVAO);
        glGenBuffers(1, &vertexNormalsVBO);

        glBindVertexArray(vertexNormalsVAO);
        glBindBuffer(GL_ARRAY_BUFFER, vertexNormalsVBO);
        glBufferData(GL_ARRAY_BUFFER, vertNormalLines.size() * sizeof(glm::vec3), vertNormalLines.data(), GL_STATIC_DRAW);

        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(glm::vec3), (void*)0);

        glBindVertexArray(0);
        vertexNormalsCount = vertNormalLines.size();
    }

    // Face normals
    std::vector<glm::vec3> faceNormalLines;
    size_t numTriangles = indices.empty() ? (vertices.size() / 3) : (indices.size() / 3);
    faceNormalLines.reserve(numTriangles * 2);

    for (size_t t = 0; t < numTriangles; ++t)
    {
        glm::vec3 p0, p1, p2;
        if (!indices.empty())
        {
            p0 = vertices[indices[t * 3 + 0]].Position;
            p1 = vertices[indices[t * 3 + 1]].Position;
            p2 = vertices[indices[t * 3 + 2]].Position;
        }
        else
        {
            p0 = vertices[t * 3 + 0].Position;
            p1 = vertices[t * 3 + 1].Position;
            p2 = vertices[t * 3 + 2].Position;
        }

        glm::vec3 center = (p0 + p1 + p2) / 3.0f;
        glm::vec3 edge1 = p1 - p0;
        glm::vec3 edge2 = p2 - p0;
        glm::vec3 normal = glm::cross(edge1, edge2);
        float len = glm::length(normal);
        if (len > 0.0001f)
            normal = normal / len;
        else
            normal = glm::vec3(0.0f, 1.0f, 0.0f);

        faceNormalLines.push_back(center);
        faceNormalLines.push_back(center + normal * normalLength);
    }

    if (!faceNormalLines.empty())
    {
        glGenVertexArrays(1, &faceNormalsVAO);
        glGenBuffers(1, &faceNormalsVBO);

        glBindVertexArray(faceNormalsVAO);
        glBindBuffer(GL_ARRAY_BUFFER, faceNormalsVBO);
        glBufferData(GL_ARRAY_BUFFER, faceNormalLines.size() * sizeof(glm::vec3), faceNormalLines.data(), GL_STATIC_DRAW);

        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(glm::vec3), (void*)0);

        glBindVertexArray(0);
        faceNormalsCount = faceNormalLines.size();
    }
}

void ComponentMesh::CreateCube(float size)
{
    meshName = "Cube";
    float half = size * 0.5f;
    std::vector<Vertex> verts = {
        // Front
        { {-half, -half,  half}, { 0.0f,  0.0f,  1.0f}, {0.0f, 0.0f} },
        { { half, -half,  half}, { 0.0f,  0.0f,  1.0f}, {1.0f, 0.0f} },
        { { half,  half,  half}, { 0.0f,  0.0f,  1.0f}, {1.0f, 1.0f} },
        { {-half,  half,  half}, { 0.0f,  0.0f,  1.0f}, {0.0f, 1.0f} },

        // Back
        { { half, -half, -half}, { 0.0f,  0.0f, -1.0f}, {0.0f, 0.0f} },
        { {-half, -half, -half}, { 0.0f,  0.0f, -1.0f}, {1.0f, 0.0f} },
        { {-half,  half, -half}, { 0.0f,  0.0f, -1.0f}, {1.0f, 1.0f} },
        { { half,  half, -half}, { 0.0f,  0.0f, -1.0f}, {0.0f, 1.0f} },

        // Left
        { {-half, -half, -half}, {-1.0f,  0.0f,  0.0f}, {0.0f, 0.0f} },
        { {-half, -half,  half}, {-1.0f,  0.0f,  0.0f}, {1.0f, 0.0f} },
        { {-half,  half,  half}, {-1.0f,  0.0f,  0.0f}, {1.0f, 1.0f} },
        { {-half,  half, -half}, {-1.0f,  0.0f,  0.0f}, {0.0f, 1.0f} },

        // Right
        { { half, -half,  half}, { 1.0f,  0.0f,  0.0f}, {0.0f, 0.0f} },
        { { half, -half, -half}, { 1.0f,  0.0f,  0.0f}, {1.0f, 0.0f} },
        { { half,  half, -half}, { 1.0f,  0.0f,  0.0f}, {1.0f, 1.0f} },
        { { half,  half,  half}, { 1.0f,  0.0f,  0.0f}, {0.0f, 1.0f} },

        // Top
        { {-half,  half,  half}, { 0.0f,  1.0f,  0.0f}, {0.0f, 0.0f} },
        { { half,  half,  half}, { 0.0f,  1.0f,  0.0f}, {1.0f, 0.0f} },
        { { half,  half, -half}, { 0.0f,  1.0f,  0.0f}, {1.0f, 1.0f} },
        { {-half,  half, -half}, { 0.0f,  1.0f,  0.0f}, {0.0f, 1.0f} },

        // Bottom
        { {-half, -half, -half}, { 0.0f, -1.0f,  0.0f}, {0.0f, 0.0f} },
        { { half, -half, -half}, { 0.0f, -1.0f,  0.0f}, {1.0f, 0.0f} },
        { { half, -half,  half}, { 0.0f, -1.0f,  0.0f}, {1.0f, 1.0f} },
        { {-half, -half,  half}, { 0.0f, -1.0f,  0.0f}, {0.0f, 1.0f} },
    };

    std::vector<unsigned int> inds = {
        0, 1, 2,  0, 2, 3,
        4, 5, 6,  4, 6, 7,
        8, 9, 10, 8, 10, 11,
        12, 13, 14, 12, 14, 15,
        16, 17, 18, 16, 18, 19,
        20, 21, 22, 20, 22, 23
    };

    InitBuffers(verts, inds);
}

void ComponentMesh::CreatePlane(float size)
{
    meshName = "Plane";
    float half = size * 0.5f;
    std::vector<Vertex> verts = {
        { {-half, 0.0f,  half}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f} },
        { { half, 0.0f,  half}, {0.0f, 1.0f, 0.0f}, {1.0f, 0.0f} },
        { { half, 0.0f, -half}, {0.0f, 1.0f, 0.0f}, {1.0f, 1.0f} },
        { {-half, 0.0f, -half}, {0.0f, 1.0f, 0.0f}, {0.0f, 1.0f} }
    };

    std::vector<unsigned int> inds = { 0, 1, 2, 0, 2, 3 };
    InitBuffers(verts, inds);
}

void ComponentMesh::CreateSphere(float radius, unsigned int rings, unsigned int sectors)
{
    meshName = "Sphere";
    std::vector<Vertex> verts;
    std::vector<unsigned int> inds;

    float const R = 1.0f / (float)(rings - 1);
    float const S = 1.0f / (float)(sectors - 1);

    for (unsigned int r = 0; r < rings; ++r)
    {
        for (unsigned int s = 0; s < sectors; ++s)
        {
            float const y = static_cast<float>(sin(-M_PI_2 + M_PI * r * R));
            float const x = static_cast<float>(cos(2.0f * M_PI * s * S) * sin(M_PI * r * R));
            float const z = static_cast<float>(sin(2.0f * M_PI * s * S) * sin(M_PI * r * R));

            Vertex v;
            v.Position = glm::vec3(x * radius, y * radius, z * radius);
            v.Normal = glm::vec3(x, y, z);
            v.TexCoords = glm::vec2(s * S, r * R);
            verts.push_back(v);
        }
    }

    for (unsigned int r = 0; r < rings - 1; ++r)
    {
        for (unsigned int s = 0; s < sectors - 1; ++s)
        {
            unsigned int cur = r * sectors + s;
            unsigned int next = (r + 1) * sectors + s;

            inds.push_back(cur);
            inds.push_back(next);
            inds.push_back(next + 1);

            inds.push_back(cur);
            inds.push_back(next + 1);
            inds.push_back(cur + 1);
        }
    }

    InitBuffers(verts, inds);
}

void ComponentMesh::CreateCylinder(float radius, float height, unsigned int sectors)
{
    meshName = "Cylinder";
    std::vector<Vertex> verts;
    std::vector<unsigned int> inds;

    float halfH = height * 0.5f;

    for (unsigned int i = 0; i <= sectors; ++i)
    {
        float theta = static_cast<float>(i) / static_cast<float>(sectors) * 2.0f * static_cast<float>(M_PI);
        float x = cos(theta);
        float z = sin(theta);
        float u = (float)i / (float)sectors;

        verts.push_back({ {x * radius, halfH, z * radius}, {x, 0.0f, z}, {u, 1.0f} });
        verts.push_back({ {x * radius, -halfH, z * radius}, {x, 0.0f, z}, {u, 0.0f} });
    }

    for (unsigned int i = 0; i < sectors; ++i)
    {
        unsigned int top1 = i * 2;
        unsigned int bottom1 = top1 + 1;
        unsigned int top2 = (i + 1) * 2;
        unsigned int bottom2 = top2 + 1;

        inds.push_back(top1);
        inds.push_back(bottom1);
        inds.push_back(top2);

        inds.push_back(top2);
        inds.push_back(bottom1);
        inds.push_back(bottom2);
    }

    InitBuffers(verts, inds);
}

void ComponentMesh::CreatePyramid(float baseSize, float height)
{
    meshName = "Pyramid";
    float half = baseSize * 0.5f;

    std::vector<Vertex> verts = {
        // Base
        { {-half, 0.0f,  half}, {0.0f, -1.0f, 0.0f}, {0.0f, 0.0f} },
        { { half, 0.0f,  half}, {0.0f, -1.0f, 0.0f}, {1.0f, 0.0f} },
        { { half, 0.0f, -half}, {0.0f, -1.0f, 0.0f}, {1.0f, 1.0f} },
        { {-half, 0.0f, -half}, {0.0f, -1.0f, 0.0f}, {0.0f, 1.0f} },

        // Front
        { {-half, 0.0f,  half}, {0.0f, 0.5f, 0.5f}, {0.0f, 0.0f} },
        { { half, 0.0f,  half}, {0.0f, 0.5f, 0.5f}, {1.0f, 0.0f} },
        { { 0.0f, height, 0.0f}, {0.0f, 0.5f, 0.5f}, {0.5f, 1.0f} },

        // Right
        { { half, 0.0f,  half}, {0.5f, 0.5f, 0.0f}, {0.0f, 0.0f} },
        { { half, 0.0f, -half}, {0.5f, 0.5f, 0.0f}, {1.0f, 0.0f} },
        { { 0.0f, height, 0.0f}, {0.5f, 0.5f, 0.0f}, {0.5f, 1.0f} },

        // Back
        { { half, 0.0f, -half}, {0.0f, 0.5f, -0.5f}, {0.0f, 0.0f} },
        { {-half, 0.0f, -half}, {0.0f, 0.5f, -0.5f}, {1.0f, 0.0f} },
        { { 0.0f, height, 0.0f}, {0.0f, 0.5f, -0.5f}, {0.5f, 1.0f} },

        // Left
        { {-half, 0.0f, -half}, {-0.5f, 0.5f, 0.0f}, {0.0f, 0.0f} },
        { {-half, 0.0f,  half}, {-0.5f, 0.5f, 0.0f}, {1.0f, 0.0f} },
        { { 0.0f, height, 0.0f}, {-0.5f, 0.5f, 0.0f}, {0.5f, 1.0f} },
    };

    std::vector<unsigned int> inds = {
        0, 2, 1, 0, 3, 2,
        4, 5, 6,
        7, 8, 9,
        10, 11, 12,
        13, 14, 15
    };

    InitBuffers(verts, inds);
}

void ComponentMesh::CreateTriangle(float size)
{
    meshName = "Triangle";
    float half = size * 0.5f;
    std::vector<Vertex> verts = {
        { {-half, -half, 0.0f}, {0.0f, 0.0f, 1.0f}, {0.0f, 0.0f} },
        { { half, -half, 0.0f}, {0.0f, 0.0f, 1.0f}, {1.0f, 0.0f} },
        { { 0.0f,  half, 0.0f}, {0.0f, 0.0f, 1.0f}, {0.5f, 1.0f} }
    };
    std::vector<unsigned int> inds = { 0, 1, 2 };
    InitBuffers(verts, inds);
}

bool ComponentMesh::LoadFromCustomFile(const std::string& filePath)
{
    SetResourceMesh(filePath);
    if (meshUID != 0)
    {
        customFilePath = filePath;
        return true;
    }

    std::vector<Vertex> loadedVerts;
    std::vector<unsigned int> loadedInds;
    glm::vec3 minP(0.0f), maxP(0.0f);

    if (CustomFormat::LoadMesh(filePath, loadedVerts, loadedInds, minP, maxP))
    {
        InitBuffers(loadedVerts, loadedInds);
        aabbMin = minP;
        aabbMax = maxP;
        customFilePath = filePath;
        size_t lastSlash = filePath.find_last_of("/\\");
        meshName = (lastSlash != std::string::npos) ? filePath.substr(lastSlash + 1) : filePath;
        return true;
    }
    return false;
}

bool ComponentMesh::SaveToCustomFile(const std::string& filePath) const
{
    return CustomFormat::SaveMesh(filePath, vertices, indices, aabbMin, aabbMax);
}

bool ComponentMesh::CreatePrimitive(const std::string& type)
{
    if (type == "Cube") CreateCube();
    else if (type == "Plane" || type == "Plane / Quad") CreatePlane();
    else if (type == "Sphere") CreateSphere();
    else if (type == "Cylinder") CreateCylinder();
    else if (type == "Pyramid") CreatePyramid();
    else if (type == "Triangle") CreateTriangle();
    else return false;

    meshName = type;
    return true;
}

void ComponentMesh::Save(rapidjson::Value& obj, JsonAllocator& alloc) const
{
    // Imported meshes are referenced by resource UID, primitives by their name
    obj.AddMember("meshUID", meshUID, alloc);
    obj.AddMember("name", rapidjson::Value(meshName.c_str(), alloc), alloc);
    obj.AddMember("showNormalsPerFace", showNormalsPerFace, alloc);
    obj.AddMember("showNormalsPerVertex", showNormalsPerVertex, alloc);
}

void ComponentMesh::Load(const rapidjson::Value& obj)
{
    const uint64_t uid = (obj.HasMember("meshUID") && obj["meshUID"].IsUint64()) ? obj["meshUID"].GetUint64() : 0;
    const std::string name = (obj.HasMember("name") && obj["name"].IsString()) ? obj["name"].GetString() : "";

    if (uid != 0)
    {
        SetResourceMesh(uid);
        if (meshUID == 0) LOG("[Scene] Mesh resource %llu not found", static_cast<unsigned long long>(uid));
    }
    else if (!CreatePrimitive(name))
    {
        LOG("[Scene] Unknown mesh '%s'", name.c_str());
    }

    if (obj.HasMember("showNormalsPerFace")) showNormalsPerFace = obj["showNormalsPerFace"].GetBool();
    if (obj.HasMember("showNormalsPerVertex")) showNormalsPerVertex = obj["showNormalsPerVertex"].GetBool();
}
