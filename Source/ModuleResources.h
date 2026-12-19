#pragma once
#include "Module.h"
#include "Vertex.h"
#include <string>
#include <map>
#include <unordered_map>
#include <vector>
#include <cstdint>
#include <chrono>
#include <glm/glm.hpp>

enum class ResourceType {
    UNKNOWN = 0,
    MESH,
    TEXTURE,
    MODEL
};

struct Resource {
    uint64_t uid = 0;
    ResourceType type = ResourceType::UNKNOWN;
    std::string name;
    std::string assetsPath;
    std::string libraryPath;
    uint32_t referenceCount = 0;
    bool isLoaded = false;

    virtual ~Resource() = default;
};

struct ResourceMesh : public Resource {
    std::vector<Vertex> vertices;
    std::vector<unsigned int> indices;
    glm::vec3 aabbMin{0.0f};
    glm::vec3 aabbMax{0.0f};
    unsigned int VAO = 0, VBO = 0, EBO = 0;

    bool Load();
    void Unload();
    ~ResourceMesh() override { Unload(); }
};

struct ResourceTexture : public Resource {
    unsigned int textureID = 0;
    int width = 0;
    int height = 0;
    int channels = 0;

    bool Load();
    void Unload();
    ~ResourceTexture() override { Unload(); }
};

class ModuleResources : public Module {
public:
    ModuleResources();
    virtual ~ModuleResources();

    bool Init() override;
    UpdateStatus Update() override;
    bool CleanUp() override;

    void CheckAssetsFolder();

    uint64_t GenerateNewUID() const;
    uint64_t Find(const std::string& fileInAssets) const;
    uint64_t ImportFile(const std::string& fileInAssets);

    Resource* RequestResource(uint64_t uid);
    void ReleaseResource(uint64_t uid);

    ResourceMesh* RequestMesh(uint64_t uid);
    ResourceTexture* RequestTexture(uint64_t uid);

    Resource* GetResource(uint64_t uid) const;
    const std::map<uint64_t, Resource*>& GetAllResources() const { return resources; }

    uint64_t FindUIDByAssetPath(const std::string& path) const;
    uint64_t FindUIDByLibraryPath(const std::string& path) const;

    void RegisterResource(uint64_t uid, ResourceType type, const std::string& name, const std::string& assetPath, const std::string& libraryPath);
    void UnregisterResource(uint64_t uid);
    void UnregisterResourceByAssetPath(const std::string& assetPath);
    void ReloadResourcesForAsset(const std::string& assetPath);

    static std::string GetLibraryPath(ResourceType type, uint64_t uid, const std::string& libraryDir = "Library");

private:
    std::map<uint64_t, Resource*> resources;
    std::unordered_map<std::string, uint64_t> assetPathToUID;
    std::unordered_map<std::string, uint64_t> libraryPathToUID;
    std::chrono::steady_clock::time_point lastAssetsCheckTime{};
};
