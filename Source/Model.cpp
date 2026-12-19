#include "Model.h"
#include "Metadata.h"
#include "ModuleResources.h"
#include "TextureImporter.h"
#include "GameObject.h"
#include "ComponentTransform.h"
#include "ComponentMesh.h"
#include "ComponentTexture.h"
#include "CustomFormat.h"
#include "Globals.h"
#include <assimp/Importer.hpp>
#include <assimp/scene.h>
#include <assimp/postprocess.h>
#include <assimp/config.h>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <filesystem>
#include <algorithm>
#include <unordered_map>
#include <unordered_set>
#include <chrono>
#include <cmath>

namespace fs = std::filesystem;

static void ExtractMeshData(const aiMesh* mesh,
                            std::vector<Vertex>& outVertices,
                            std::vector<unsigned int>& outIndices,
                            glm::vec3& outMin,
                            glm::vec3& outMax)
{
    outVertices.reserve(mesh->mNumVertices);
    outMin = glm::vec3(1e9f);
    outMax = glm::vec3(-1e9f);

    for (unsigned int v = 0; v < mesh->mNumVertices; ++v)
    {
        Vertex vertex;
        vertex.Position = glm::vec3(mesh->mVertices[v].x,
                                    mesh->mVertices[v].y,
                                    mesh->mVertices[v].z);
        vertex.Normal = mesh->HasNormals()
            ? glm::vec3(mesh->mNormals[v].x, mesh->mNormals[v].y, mesh->mNormals[v].z)
            : glm::vec3(0.0f, 1.0f, 0.0f);
        vertex.TexCoords = mesh->mTextureCoords[0]
            ? glm::vec2(mesh->mTextureCoords[0][v].x, mesh->mTextureCoords[0][v].y)
            : glm::vec2(0.0f, 0.0f);
        outVertices.push_back(vertex);

        outMin = glm::min(outMin, vertex.Position);
        outMax = glm::max(outMax, vertex.Position);
    }

    for (unsigned int f = 0; f < mesh->mNumFaces; ++f)
    {
        const aiFace& face = mesh->mFaces[f];
        for (unsigned int ind = 0; ind < face.mNumIndices; ++ind)
        {
            outIndices.push_back(face.mIndices[ind]);
        }
    }
}

static glm::vec3 QuatToEulerXYZDegrees(const aiQuaternion& q)
{
    const glm::quat glmQuat(q.w, q.x, q.y, q.z);
    const glm::mat3 rotMat = glm::mat3_cast(glmQuat);

    const float sy = glm::clamp(rotMat[2][0], -1.0f, 1.0f);
    float ry = std::asin(sy);
    float rx = 0.0f;
    float rz = 0.0f;

    if (std::abs(sy) < 0.99999f)
    {
        rx = std::atan2(-rotMat[2][1], rotMat[2][2]);
        rz = std::atan2(-rotMat[1][0], rotMat[0][0]);
    }
    else
    {
        rx = std::atan2(rotMat[0][1], rotMat[1][1]);
        rz = 0.0f;
    }

    return glm::degrees(glm::vec3(rx, ry, rz));
}

static bool ExportTextureToCustomFormat(const std::string& imagePath, const TextureImportOptions& options, const std::string& outCtexPath)
{
    return TextureImporter::Import(imagePath, options, outCtexPath);
}

struct ExportContext
{
    const aiScene* scene = nullptr;
    AssetMetadata* modelMeta = nullptr;
    std::string modelName;
    std::string directory;
    std::string outputDir;
    std::unordered_set<std::string> ignoredNodeNames;
    std::unordered_map<unsigned int, uint64_t> meshUIDs;
    std::unordered_map<unsigned int, uint64_t> meshTextureUIDs;
    std::unordered_map<std::string, uint64_t> exportedTextures;
};

static uint64_t ExportTextureBySource(ExportContext& ctx, const std::string& resolvedSource)
{
    if (resolvedSource.empty()) return 0;

    std::string normSource = fs::path(resolvedSource).lexically_normal().generic_string();
    auto texIt = ctx.exportedTextures.find(normSource);
    if (texIt != ctx.exportedTextures.end())
    {
        return texIt->second;
    }

    uint64_t texUID = 0;
    TextureImportOptions texOptions;
    if (fs::exists(MetaManager::GetMetaPath(resolvedSource)) ||
        normSource.rfind("assets/", 0) == 0)
    {
        AssetMetadata texMeta;
        MetaManager::CreateOrLoadMeta(normSource, texMeta);
        texUID = texMeta.uid;
        texOptions = texMeta.texOptions;
    }
    else
    {
        std::string texStem = fs::path(resolvedSource).stem().generic_string();
        texUID = ctx.modelMeta->GetOrCreateTextureUID(texStem, normSource);
    }

    std::string texBinaryPath = ModuleResources::GetLibraryPath(ResourceType::TEXTURE, texUID, ctx.outputDir);
    if (!fs::exists(texBinaryPath))
    {
        ExportTextureToCustomFormat(resolvedSource, texOptions, texBinaryPath);
    }

    ctx.exportedTextures[normSource] = texUID;
    return texUID;
}

static uint64_t ResolveAndExportTexture(ExportContext& ctx, unsigned int materialIndex)
{
    if (materialIndex >= ctx.scene->mNumMaterials) return 0;

    const aiMaterial* material = ctx.scene->mMaterials[materialIndex];
    aiString texPath;
    if (material->GetTexture(aiTextureType_DIFFUSE, 0, &texPath) != AI_SUCCESS &&
        material->GetTexture(aiTextureType_BASE_COLOR, 0, &texPath) != AI_SUCCESS)
    {
        return 0;
    }

    std::string rawTex = texPath.C_Str();
    for (char& c : rawTex)
    {
        if (c == '\\') c = '/';
    }

    const std::string texBase = fs::path(rawTex).filename().generic_string();
    std::vector<std::string> candidates;
    if (!ctx.directory.empty())
    {
        candidates.push_back(ctx.directory + "/" + texBase);
        candidates.push_back(ctx.directory + "/" + rawTex);
    }
    candidates.push_back("assets/" + texBase);
    candidates.push_back("assets/" + rawTex);

    for (const std::string& cand : candidates)
    {
        if (fs::exists(cand))
        {
            return ExportTextureBySource(ctx, cand);
        }
    }
    return 0;
}

static void ExportMeshOnce(ExportContext& ctx, unsigned int meshIndex, uint64_t& outMeshUID, uint64_t& outTexUID)
{
    auto it = ctx.meshUIDs.find(meshIndex);
    if (it != ctx.meshUIDs.end())
    {
        outMeshUID = it->second;
        outTexUID = ctx.meshTextureUIDs[meshIndex];
        return;
    }

    const aiMesh* mesh = ctx.scene->mMeshes[meshIndex];
    const std::string rawMeshName = (mesh->mName.length > 0) ? mesh->mName.C_Str() : "mesh";
    const std::string meshKey = ctx.modelName + "_" + rawMeshName + "_" + std::to_string(meshIndex);

    outMeshUID = ctx.modelMeta->GetOrCreateMeshUID(meshKey);

    std::vector<Vertex> vertices;
    std::vector<unsigned int> indices;
    glm::vec3 minP, maxP;
    ExtractMeshData(mesh, vertices, indices, minP, maxP);

    std::string meshBinaryPath = ModuleResources::GetLibraryPath(ResourceType::MESH, outMeshUID, ctx.outputDir);
    CustomFormat::SaveMesh(meshBinaryPath, vertices, indices, minP, maxP);

    outTexUID = ResolveAndExportTexture(ctx, mesh->mMaterialIndex);
    if (outTexUID == 0)
    {
        static const char* exts[] = { ".png", ".jpg", ".jpeg", ".tga", ".dds" };
        for (const char* ext : exts)
        {
            std::string cand = ctx.directory.empty()
                ? ("assets/" + ctx.modelName + ext)
                : (ctx.directory + "/" + ctx.modelName + ext);
            if (!fs::exists(cand)) cand = "assets/" + ctx.modelName + ext;
            if (fs::exists(cand))
            {
                outTexUID = ExportTextureBySource(ctx, cand);
                break;
            }
        }
    }

    ctx.meshUIDs[meshIndex] = outMeshUID;
    ctx.meshTextureUIDs[meshIndex] = outTexUID;
}

static bool ConvertAssimpNode(const aiNode* node,
                              ExportContext& ctx,
                              const aiMatrix4x4& parentAccum,
                              CustomModelNode& outNode)
{
    if (!node) return false;

    const std::string nodeName = node->mName.C_Str();
    if (ctx.ignoredNodeNames.find(nodeName) != ctx.ignoredNodeNames.end())
    {
        return false;
    }

    const aiMatrix4x4 combinedMat = parentAccum * node->mTransformation;

    if (nodeName.find("$AssimpFbx$") != std::string::npos && node->mNumMeshes == 0 && node->mNumChildren == 1)
    {
        return ConvertAssimpNode(node->mChildren[0], ctx, combinedMat, outNode);
    }

    aiVector3D aiScale;
    aiQuaternion aiRot;
    aiVector3D aiPos;
    combinedMat.Decompose(aiScale, aiRot, aiPos);

    outNode.name = nodeName.empty() ? ctx.modelName : nodeName;
    outNode.position = glm::vec3(aiPos.x, aiPos.y, aiPos.z);
    outNode.rotationEuler = QuatToEulerXYZDegrees(aiRot);
    outNode.scale = glm::vec3(aiScale.x, aiScale.y, aiScale.z);
    outNode.meshUID = 0;
    outNode.textureUID = 0;
    outNode.children.clear();

    if (node->mNumMeshes == 1)
    {
        ExportMeshOnce(ctx, node->mMeshes[0], outNode.meshUID, outNode.textureUID);
    }
    else if (node->mNumMeshes > 1)
    {
        for (unsigned int i = 0; i < node->mNumMeshes; ++i)
        {
            const unsigned int meshIdx = node->mMeshes[i];
            const aiMesh* mesh = ctx.scene->mMeshes[meshIdx];

            CustomModelNode meshChild;
            meshChild.name = (mesh->mName.length > 0) ? mesh->mName.C_Str() : (outNode.name + "_Mesh_" + std::to_string(i));
            meshChild.position = glm::vec3(0.0f);
            meshChild.rotationEuler = glm::vec3(0.0f);
            meshChild.scale = glm::vec3(1.0f);
            ExportMeshOnce(ctx, meshIdx, meshChild.meshUID, meshChild.textureUID);
            outNode.children.push_back(std::move(meshChild));
        }
    }

    for (unsigned int i = 0; i < node->mNumChildren; ++i)
    {
        CustomModelNode childNode;
        if (ConvertAssimpNode(node->mChildren[i], ctx, aiMatrix4x4(), childNode))
        {
            outNode.children.push_back(std::move(childNode));
        }
    }

    return true;
}

bool Model::ExportToCustomFormat(const std::string& sourceModelPath,
                                 const std::string& outputDir,
                                 std::string& outModelFile)
{
    AssetMetadata meta;
    MetaManager::CreateOrLoadMeta(sourceModelPath, meta);
    bool ok = ExportToCustomFormat(sourceModelPath, outputDir, outModelFile, meta);
    if (ok) meta.SaveToFile(MetaManager::GetMetaPath(sourceModelPath));
    return ok;
}

bool Model::ExportToCustomFormat(const std::string& sourceModelPath,
                                 const std::string& outputDir,
                                 std::string& outModelFile,
                                 AssetMetadata& modelMeta)
{
    if (modelMeta.uid == 0) modelMeta.uid = MetaManager::GenerateUID();
    const MeshImportOptions& effectiveOptions = modelMeta.meshOptions;

    auto totalStart = std::chrono::high_resolution_clock::now();

    fs::path srcPath(sourceModelPath);
    std::string modelName = srcPath.stem().generic_string();
    outModelFile = ModuleResources::GetLibraryPath(ResourceType::MODEL, modelMeta.uid, outputDir);

    Assimp::Importer importer;
    importer.SetPropertyBool(AI_CONFIG_IMPORT_FBX_PRESERVE_PIVOTS, false);

    unsigned int flags = aiProcess_Triangulate | aiProcess_FlipUVs | aiProcess_GenNormals;
    auto assimpStart = std::chrono::high_resolution_clock::now();
    const aiScene* scene = importer.ReadFile(sourceModelPath, flags);
    auto assimpEnd = std::chrono::high_resolution_clock::now();
    if (!scene || scene->mFlags & AI_SCENE_FLAGS_INCOMPLETE || !scene->mRootNode)
    {
        LOG("ERROR::ASSIMP: %s", importer.GetErrorString());
        return false;
    }
    double assimpMs = std::chrono::duration<double, std::milli>(assimpEnd - assimpStart).count();

    fs::create_directories(fs::path(outputDir) / "Meshes");
    fs::create_directories(fs::path(outputDir) / "Textures");
    fs::create_directories(fs::path(outputDir) / "Models");

    ExportContext ctx;
    ctx.scene = scene;
    ctx.modelMeta = &modelMeta;
    ctx.modelName = modelName;
    ctx.directory = srcPath.parent_path().generic_string();
    ctx.outputDir = outputDir;

    if (effectiveOptions.ignoreCameras)
    {
        for (unsigned int i = 0; i < scene->mNumCameras; ++i)
        {
            std::string camName = scene->mCameras[i]->mName.C_Str();
            ctx.ignoredNodeNames.insert(camName);
            ctx.ignoredNodeNames.insert(camName + ".Target");
        }
    }
    if (effectiveOptions.ignoreLights)
    {
        for (unsigned int i = 0; i < scene->mNumLights; ++i)
        {
            std::string lightName = scene->mLights[i]->mName.C_Str();
            ctx.ignoredNodeNames.insert(lightName);
            ctx.ignoredNodeNames.insert(lightName + ".Target");
        }
    }

    CustomModelNode rootNode;
    if (!ConvertAssimpNode(scene->mRootNode, ctx, aiMatrix4x4(), rootNode))
    {
        return false;
    }

    rootNode.name = modelName;
    const float gScale = (effectiveOptions.globalScale > 0.0f) ? effectiveOptions.globalScale : 1.0f;
    rootNode.scale *= gScale;

    if (effectiveOptions.axisConversion == 1)
    {
        rootNode.rotationEuler.x -= 90.0f;
    }
    else if (effectiveOptions.axisConversion == 2)
    {
        rootNode.rotationEuler.x += 90.0f;
    }

    bool saved = CustomFormat::SaveModel(outModelFile, rootNode);
    if (saved)
    {
        auto totalEnd = std::chrono::high_resolution_clock::now();
        double totalMs = std::chrono::duration<double, std::milli>(totalEnd - totalStart).count();
        LOG("[ModelImporter] Imported '%s' -> '%s' (Assimp: %.2f ms, Total export: %.2f ms)",
            sourceModelPath.c_str(), outModelFile.c_str(), assimpMs, totalMs);
    }
    return saved;
}

static GameObject* BuildGOFromNode(const CustomModelNode& node, GameObject* parent)
{
    GameObject* go = new GameObject(node.name, parent);
    ComponentTransform* transform = go->GetComponent<ComponentTransform>();
    if (transform)
    {
        transform->SetPosition(node.position);
        transform->SetRotation(node.rotationEuler);
        transform->SetScale(node.scale);
    }

    if (node.meshUID != 0)
    {
        ComponentMesh* compMesh = static_cast<ComponentMesh*>(go->CreateComponent(ComponentType::MESH));
        if (compMesh)
        {
            compMesh->SetResourceMesh(node.meshUID);
        }
    }
    if (node.textureUID != 0)
    {
        ComponentTexture* compTex = static_cast<ComponentTexture*>(go->CreateComponent(ComponentType::TEXTURE));
        if (compTex)
        {
            compTex->SetResourceTexture(node.textureUID);
        }
    }

    for (const auto& childNode : node.children)
    {
        BuildGOFromNode(childNode, go);
    }
    return go;
}

GameObject* Model::LoadFromCustomModel(const std::string& customModelPath, GameObject* parent)
{
    auto startTime = std::chrono::high_resolution_clock::now();
    CustomModelNode rootNode;
    if (!CustomFormat::LoadModel(customModelPath, rootNode))
    {
        LOG("[Model] Failed to load custom model from %s", customModelPath.c_str());
        return nullptr;
    }
    GameObject* rootGO = BuildGOFromNode(rootNode, parent);
    auto endTime = std::chrono::high_resolution_clock::now();
    double elapsedMs = std::chrono::duration<double, std::milli>(endTime - startTime).count();
    LOG("[ModelImporter] Loaded custom model '%s' in %.2f ms", customModelPath.c_str(), elapsedMs);
    return rootGO;
}
