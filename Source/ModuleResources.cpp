#include "ModuleResources.h"
#include "Metadata.h"
#include "CustomFormat.h"
#include "Globals.h"
#include <glad/glad.h>
#include <IL/il.h>
#include <IL/ilu.h>
#include <filesystem>

namespace fs = std::filesystem;

static std::string NormalizePath(const std::string& p)
{
    if (p.empty()) return "";
    return fs::path(p).lexically_normal().generic_string();
}

bool ResourceMesh::Load()
{
    if (isLoaded) return true;

    if (!CustomFormat::LoadMesh(libraryPath, vertices, indices, aabbMin, aabbMax))
    {
        LOG("[ModuleResources] Failed to load binary mesh from: %s", libraryPath.c_str());
        return false;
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

    isLoaded = true;
    LOG("[ModuleResources] Loaded ResourceMesh '%s' into GPU memory (VAO: %u, Vertices: %zu)",
        name.c_str(), VAO, vertices.size());
    return true;
}

void ResourceMesh::Unload()
{
    if (isLoaded)
    {
        if (VAO != 0) { glDeleteVertexArrays(1, &VAO); VAO = 0; }
        if (VBO != 0) { glDeleteBuffers(1, &VBO); VBO = 0; }
        if (EBO != 0) { glDeleteBuffers(1, &EBO); EBO = 0; }
        vertices.clear();
        indices.clear();
        isLoaded = false;
        LOG("[ModuleResources] Unloaded ResourceMesh '%s' from GPU memory", name.c_str());
    }
}

static bool g_rmDevILInit = false;
static void EnsureRMDevIL()
{
    if (!g_rmDevILInit)
    {
        ilInit();
        iluInit();
        g_rmDevILInit = true;
    }
}

bool ResourceTexture::Load()
{
    if (isLoaded) return true;

    if (libraryPath.ends_with(".ctex") && fs::exists(libraryPath))
    {
        std::vector<unsigned char> data;
        if (CustomFormat::LoadTexture(libraryPath, width, height, channels, data) && !data.empty())
        {
            GLenum format = (channels == 4) ? GL_RGBA : GL_RGB;
            glGenTextures(1, &textureID);
            glBindTexture(GL_TEXTURE_2D, textureID);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            glTexImage2D(GL_TEXTURE_2D, 0, format, width, height, 0, format, GL_UNSIGNED_BYTE, data.data());
            glGenerateMipmap(GL_TEXTURE_2D);

            GLint wrap = GL_REPEAT;
            GLint minFilter = GL_LINEAR_MIPMAP_LINEAR;
            GLint magFilter = GL_LINEAR;

            if (!assetsPath.empty())
            {
                std::string metaPath = MetaManager::GetMetaPath(assetsPath);
                AssetMetadata meta;
                if (meta.LoadFromFile(metaPath))
                {
                    if (meta.texOptions.wrapMode == 1) wrap = GL_CLAMP_TO_EDGE;
                    if (meta.texOptions.filterMode == 1)
                    {
                        minFilter = GL_NEAREST_MIPMAP_NEAREST;
                        magFilter = GL_NEAREST;
                    }
                }
            }

            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, minFilter);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, magFilter);
            glBindTexture(GL_TEXTURE_2D, 0);

            isLoaded = true;
            LOG("[ModuleResources] Loaded ResourceTexture '%s' into GPU memory (ID: %u, %dx%d)",
                name.c_str(), textureID, width, height);
            return true;
        }
    }

    std::string fallbackPath = (!assetsPath.empty() && fs::exists(assetsPath)) ? assetsPath : libraryPath;
    if (!fallbackPath.empty() && fs::exists(fallbackPath))
    {
        EnsureRMDevIL();
        ILuint imgId = 0;
        ilGenImages(1, &imgId);
        ilBindImage(imgId);
        if (ilLoadImage(fallbackPath.c_str()))
        {
            ilConvertImage(IL_RGBA, IL_UNSIGNED_BYTE);
            width = ilGetInteger(IL_IMAGE_WIDTH);
            height = ilGetInteger(IL_IMAGE_HEIGHT);
            channels = 4;
            unsigned char* pixData = ilGetData();

            glGenTextures(1, &textureID);
            glBindTexture(GL_TEXTURE_2D, textureID);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixData);
            glGenerateMipmap(GL_TEXTURE_2D);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glBindTexture(GL_TEXTURE_2D, 0);

            ilDeleteImages(1, &imgId);
            isLoaded = true;
            return true;
        }
        ilDeleteImages(1, &imgId);
    }

    LOG("[ModuleResources] Failed to load ResourceTexture: %s", libraryPath.c_str());
    return false;
}

void ResourceTexture::Unload()
{
    if (isLoaded)
    {
        if (textureID != 0)
        {
            glDeleteTextures(1, &textureID);
            textureID = 0;
        }
        isLoaded = false;
        LOG("[ModuleResources] Unloaded ResourceTexture '%s' from GPU memory", name.c_str());
    }
}

ModuleResources::ModuleResources() {}
ModuleResources::~ModuleResources() {}

bool ModuleResources::Init()
{
    LOG("[ModuleResources] Initializing ModuleResources and syncing Library...");
    MetaManager::ScanAssetsAndSyncLibrary("assets", "Library");
    return true;
}

bool ModuleResources::CleanUp()
{
    for (auto& pair : resources)
    {
        if (pair.second)
        {
            if (pair.second->type == ResourceType::MESH)
            {
                static_cast<ResourceMesh*>(pair.second)->Unload();
            }
            else if (pair.second->type == ResourceType::TEXTURE)
            {
                static_cast<ResourceTexture*>(pair.second)->Unload();
            }
            delete pair.second;
        }
    }
    resources.clear();
    assetPathToUID.clear();
    libraryPathToUID.clear();
    return true;
}

uint64_t ModuleResources::GenerateNewUID() const
{
    return MetaManager::GenerateUID();
}

uint64_t ModuleResources::Find(const std::string& fileInAssets) const
{
    return FindUIDByAssetPath(fileInAssets);
}

uint64_t ModuleResources::ImportFile(const std::string& fileInAssets)
{
    AssetMetadata meta;
    if (!MetaManager::CreateOrLoadMeta(fileInAssets, meta)) return 0;
    if (!MetaManager::ImportAssetToLibrary(fileInAssets, meta, "Library")) return 0;

    std::string stem = fs::path(fileInAssets).stem().generic_string();
    if (meta.type == AssetType::TEXTURE)
    {
        std::string libPath = GetLibraryPath(ResourceType::TEXTURE, meta.uid, "Library");
        RegisterResource(meta.uid, ResourceType::TEXTURE, stem, fileInAssets, libPath);
    }
    else if (meta.type == AssetType::MODEL)
    {
        for (const auto& sub : meta.meshes)
        {
            std::string libPath = GetLibraryPath(ResourceType::MESH, sub.uid, "Library");
            RegisterResource(sub.uid, ResourceType::MESH, sub.name, fileInAssets, libPath);
        }
        for (const auto& sub : meta.textures)
        {
            std::string libPath = GetLibraryPath(ResourceType::TEXTURE, sub.uid, "Library");
            RegisterResource(sub.uid, ResourceType::TEXTURE, sub.name, sub.assetPath.empty() ? fileInAssets : sub.assetPath, libPath);
        }
    }
    return meta.uid;
}

std::string ModuleResources::GetLibraryPath(ResourceType type, uint64_t uid, const std::string& libraryDir)
{
    std::string idStr = std::to_string(uid);
    if (type == ResourceType::MESH)
        return (fs::path(libraryDir) / "Meshes" / (idStr + ".cmesh")).generic_string();
    if (type == ResourceType::TEXTURE)
        return (fs::path(libraryDir) / "Textures" / (idStr + ".ctex")).generic_string();
    if (type == ResourceType::MODEL)
        return (fs::path(libraryDir) / "Models" / (idStr + ".cmodel")).generic_string();
    return "";
}

void ModuleResources::RegisterResource(uint64_t uid, ResourceType type, const std::string& name, const std::string& assetPath, const std::string& libraryPath)
{
    if (uid == 0) return;
    if (resources.find(uid) != resources.end()) return;

    Resource* res = nullptr;
    if (type == ResourceType::MESH)
    {
        res = new ResourceMesh();
    }
    else if (type == ResourceType::TEXTURE)
    {
        res = new ResourceTexture();
    }
    else
    {
        return;
    }

    res->uid = uid;
    res->type = type;
    res->name = name;
    res->assetsPath = NormalizePath(assetPath);
    res->libraryPath = NormalizePath(libraryPath);
    resources[uid] = res;

    if (!res->assetsPath.empty() && assetPathToUID.find(res->assetsPath) == assetPathToUID.end())
    {
        assetPathToUID[res->assetsPath] = uid;
    }
    if (!res->libraryPath.empty())
    {
        libraryPathToUID[res->libraryPath] = uid;
    }
}

uint64_t ModuleResources::FindUIDByAssetPath(const std::string& path) const
{
    std::string norm = NormalizePath(path);
    auto it = assetPathToUID.find(norm);
    if (it != assetPathToUID.end()) return it->second;

    std::string fn = fs::path(norm).filename().string();
    for (const auto& pair : assetPathToUID)
    {
        if (fs::path(pair.first).filename().string() == fn) return pair.second;
    }
    return 0;
}

uint64_t ModuleResources::FindUIDByLibraryPath(const std::string& path) const
{
    std::string norm = NormalizePath(path);
    auto it = libraryPathToUID.find(norm);
    if (it != libraryPathToUID.end()) return it->second;

    std::string fn = fs::path(norm).filename().string();
    for (const auto& pair : libraryPathToUID)
    {
        if (fs::path(pair.first).filename().string() == fn) return pair.second;
    }
    return 0;
}

Resource* ModuleResources::GetResource(uint64_t uid) const
{
    auto it = resources.find(uid);
    return (it != resources.end()) ? it->second : nullptr;
}

Resource* ModuleResources::RequestResource(uint64_t uid)
{
    auto it = resources.find(uid);
    if (it == resources.end() || !it->second) return nullptr;

    Resource* res = it->second;
    if (!res->isLoaded)
    {
        bool ok = false;
        if (res->type == ResourceType::MESH)
            ok = static_cast<ResourceMesh*>(res)->Load();
        else if (res->type == ResourceType::TEXTURE)
            ok = static_cast<ResourceTexture*>(res)->Load();

        if (!ok)
        {
            LOG("[ModuleResources] Failed to load resource '%s' (UID %llu)", res->name.c_str(), (unsigned long long)uid);
            return nullptr;
        }
    }

    res->referenceCount++;
    LOG("[ModuleResources] RequestResource '%s': ref count is now %u", res->name.c_str(), res->referenceCount);
    return res;
}

void ModuleResources::ReleaseResource(uint64_t uid)
{
    auto it = resources.find(uid);
    if (it == resources.end() || !it->second) return;

    Resource* res = it->second;
    if (res->referenceCount > 0)
    {
        res->referenceCount--;
        LOG("[ModuleResources] ReleaseResource '%s': ref count is now %u", res->name.c_str(), res->referenceCount);
        if (res->referenceCount == 0)
        {
            if (res->type == ResourceType::MESH)
                static_cast<ResourceMesh*>(res)->Unload();
            else if (res->type == ResourceType::TEXTURE)
                static_cast<ResourceTexture*>(res)->Unload();
        }
    }
}

ResourceMesh* ModuleResources::RequestMesh(uint64_t uid)
{
    Resource* res = RequestResource(uid);
    return (res && res->type == ResourceType::MESH) ? static_cast<ResourceMesh*>(res) : nullptr;
}

ResourceTexture* ModuleResources::RequestTexture(uint64_t uid)
{
    Resource* res = RequestResource(uid);
    return (res && res->type == ResourceType::TEXTURE) ? static_cast<ResourceTexture*>(res) : nullptr;
}

void ModuleResources::UnregisterResource(uint64_t uid)
{
    auto it = resources.find(uid);
    if (it == resources.end()) return;

    Resource* res = it->second;
    if (res)
    {
        if (res->referenceCount > 0)
        {
            LOG("[ModuleResources] WARNING: Unregistering '%s' with referenceCount=%u", res->name.c_str(), res->referenceCount);
        }
        else if (res->isLoaded)
        {
            if (res->type == ResourceType::MESH)
                static_cast<ResourceMesh*>(res)->Unload();
            else if (res->type == ResourceType::TEXTURE)
                static_cast<ResourceTexture*>(res)->Unload();
        }
        if (!res->assetsPath.empty())
            assetPathToUID.erase(NormalizePath(res->assetsPath));
        if (!res->libraryPath.empty())
            libraryPathToUID.erase(NormalizePath(res->libraryPath));
        delete res;
    }
    resources.erase(it);
}

void ModuleResources::UnregisterResourceByAssetPath(const std::string& assetPath)
{
    std::string normPath = NormalizePath(assetPath);
    std::vector<uint64_t> toErase;
    for (const auto& [uid, res] : resources)
    {
        if (res && NormalizePath(res->assetsPath) == normPath)
        {
            toErase.push_back(uid);
        }
    }
    for (uint64_t uid : toErase)
    {
        UnregisterResource(uid);
    }
}

void ModuleResources::ReloadResourcesForAsset(const std::string& assetPath)
{
    std::string normPath = NormalizePath(assetPath);
    for (auto& [uid, res] : resources)
    {
        if (!res || !res->isLoaded) continue;
        if (!res->assetsPath.empty() && NormalizePath(res->assetsPath) == normPath)
        {
            if (res->type == ResourceType::MESH)
            {
                ResourceMesh* meshRes = static_cast<ResourceMesh*>(res);
                meshRes->Unload();
                meshRes->Load();
            }
            else if (res->type == ResourceType::TEXTURE)
            {
                ResourceTexture* texRes = static_cast<ResourceTexture*>(res);
                texRes->Unload();
                texRes->Load();
            }
        }
    }
}
