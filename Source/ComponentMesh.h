#pragma once
#include "Component.h"
#include "Vertex.h"
#include <vector>
#include <string>
#include <glm/glm.hpp>

class ComponentMesh : public Component {
public:
    static constexpr ComponentType StaticType = ComponentType::MESH;

    ComponentMesh(GameObject* owner);
    virtual ~ComponentMesh();

    void InitBuffers(const std::vector<Vertex>& verts, const std::vector<unsigned int>& inds);
    void CleanUp() override;

    const std::vector<Vertex>& GetVertices() const { return vertices; }
    const std::vector<unsigned int>& GetIndices() const { return indices; }
    size_t GetVertexCount() const { return vertices.size(); }
    size_t GetIndexCount() const { return indices.size(); }
    size_t GetTriangleCount() const { return indices.empty() ? (vertices.size() / 3) : (indices.size() / 3); }

    unsigned int GetVAO() const { return VAO; }
    unsigned int GetVertexNormalsVAO() const { return vertexNormalsVAO; }
    size_t GetVertexNormalsCount() const { return vertexNormalsCount; }
    unsigned int GetFaceNormalsVAO() const { return faceNormalsVAO; }
    size_t GetFaceNormalsCount() const { return faceNormalsCount; }

    const glm::vec3& GetAABBMin() const { return aabbMin; }
    const glm::vec3& GetAABBMax() const { return aabbMax; }

    bool LoadFromCustomFile(const std::string& filePath);
    bool SaveToCustomFile(const std::string& filePath) const;

    void SetResourceMesh(uint64_t uid);
    void SetResourceMesh(const std::string& libraryPath);
    void SetDeferredResourceUID(uint64_t uid, const std::string& name);
    void ReleaseResourceReference();
    void AcquireResourceReference();
    void SyncWithResource();
    uint64_t GetMeshUID() const { return meshUID; }

    std::string meshName = "Mesh";
    std::string customFilePath = "";
    bool showNormalsPerFace = false;
    bool showNormalsPerVertex = false;

    void CreateCube(float size = 1.0f);
    void CreatePlane(float size = 2.0f);
    void CreateSphere(float radius = 1.0f, unsigned int rings = 16, unsigned int sectors = 16);
    void CreateCylinder(float radius = 0.5f, float height = 2.0f, unsigned int sectors = 16);
    void CreatePyramid(float baseSize = 1.0f, float height = 1.5f);
    void CreateTriangle(float size = 1.0f);
    bool CreatePrimitive(const std::string& type);

    void Save(rapidjson::Value& obj, JsonAllocator& alloc) const override;
    void Load(const rapidjson::Value& obj) override;

private:
    void GenerateNormalsBuffers();

    std::vector<Vertex> vertices;
    std::vector<unsigned int> indices;

    glm::vec3 aabbMin{0.0f};
    glm::vec3 aabbMax{0.0f};
    uint64_t meshUID = 0;
    bool hasResourceRef = false;

    unsigned int VAO = 0, VBO = 0, EBO = 0;

    unsigned int vertexNormalsVAO = 0, vertexNormalsVBO = 0;
    size_t vertexNormalsCount = 0;

    unsigned int faceNormalsVAO = 0, faceNormalsVBO = 0;
    size_t faceNormalsCount = 0;
};
