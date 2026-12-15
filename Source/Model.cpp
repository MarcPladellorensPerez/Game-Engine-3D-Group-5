#include "Model.h"
#include "Metadata.h"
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
#include <IL/il.h>
#include <IL/ilu.h>
#include <filesystem>
#include <algorithm>
#include <unordered_map>
#include <unordered_set>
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

    // Intrinsic XYZ order matching ComponentTransform::GetLocalMatrix()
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

static bool g_modelDevILInit = false;
static void EnsureModelDevIL()
{
    if (!g_modelDevILInit)
    {
        ilInit();
        iluInit();
        ilEnable(IL_ORIGIN_SET);
        ilOriginFunc(IL_ORIGIN_UPPER_LEFT);
        g_modelDevILInit = true;
    }
}

static bool ExportTextureToCustomFormat(const std::string& imagePath, const std::string& outCtexPath)
{
    EnsureModelDevIL();
    ILuint imgId = 0;
    ilGenImages(1, &imgId);
    ilBindImage(imgId);
    if (ilLoadImage(imagePath.c_str()))
    {
        ilConvertImage(IL_RGBA, IL_UNSIGNED_BYTE);
        if (ilGetInteger(IL_IMAGE_ORIGIN) != IL_ORIGIN_UPPER_LEFT)
        {
            iluFlipImage();
        }
        int w = ilGetInteger(IL_IMAGE_WIDTH);
        int h = ilGetInteger(IL_IMAGE_HEIGHT);
        unsigned char* data = ilGetData();
        bool ok = CustomFormat::SaveTexture(outCtexPath, w, h, 4, data);
        ilDeleteImages(1, &imgId);
        return ok;
    }
    ilDeleteImages(1, &imgId);
    return false;
}

static std::string SanitizeName(const std::string& raw)
{
    std::string safe = raw;
    for (char& c : safe)
    {
        if (c == ' ' || c == ':' || c == '/' || c == '\\') c = '_';
    }
    return safe;
}

struct ExportContext
{
    const aiScene* scene = nullptr;
    std::string modelName;
    std::string directory;
    std::string outputDir;
    std::unordered_set<std::string> ignoredNodeNames;
    std::unordered_map<unsigned int, std::string> meshFiles;
    std::unordered_map<unsigned int, std::string> meshTextureFiles;
    std::unordered_map<std::string, std::string> exportedTextures;
};

static std::string ResolveAndExportTexture(ExportContext& ctx, unsigned int materialIndex)
{
    if (materialIndex >= ctx.scene->mNumMaterials) return "";

    const aiMaterial* material = ctx.scene->mMaterials[materialIndex];
    aiString texPath;
    if (material->GetTexture(aiTextureType_DIFFUSE, 0, &texPath) != AI_SUCCESS &&
        material->GetTexture(aiTextureType_BASE_COLOR, 0, &texPath) != AI_SUCCESS)
    {
        return "";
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

    std::string resolvedSource;
    for (const std::string& cand : candidates)
    {
        if (fs::exists(cand))
        {
            resolvedSource = cand;
            break;
        }
    }

    if (resolvedSource.empty()) return "";

    auto texIt = ctx.exportedTextures.find(resolvedSource);
    if (texIt != ctx.exportedTextures.end())
    {
        return texIt->second;
    }

    const std::string safeTexName = SanitizeName(fs::path(resolvedSource).stem().generic_string());
    const std::string texBinaryPath = (fs::path(ctx.outputDir) / "Textures" / (safeTexName + ".ctex")).generic_string();
    if (!fs::exists(texBinaryPath))
    {
        ExportTextureToCustomFormat(resolvedSource, texBinaryPath);
    }
    ctx.exportedTextures[resolvedSource] = texBinaryPath;
    return texBinaryPath;
}

static void ExportMeshOnce(ExportContext& ctx, unsigned int meshIndex, std::string& outMeshFile, std::string& outTexFile)
{
    auto it = ctx.meshFiles.find(meshIndex);
    if (it != ctx.meshFiles.end())
    {
        outMeshFile = it->second;
        outTexFile = ctx.meshTextureFiles[meshIndex];
        return;
    }

    const aiMesh* mesh = ctx.scene->mMeshes[meshIndex];
    const std::string rawMeshName = (mesh->mName.length > 0) ? mesh->mName.C_Str() : "mesh";
    const std::string safeMeshName = SanitizeName(ctx.modelName + "_" + rawMeshName + "_" + std::to_string(meshIndex));

    std::vector<Vertex> vertices;
    std::vector<unsigned int> indices;
    glm::vec3 minP, maxP;
    ExtractMeshData(mesh, vertices, indices, minP, maxP);

    outMeshFile = (fs::path(ctx.outputDir) / "Meshes" / (safeMeshName + ".cmesh")).generic_string();
    CustomFormat::SaveMesh(outMeshFile, vertices, indices, minP, maxP);

    outTexFile = ResolveAndExportTexture(ctx, mesh->mMaterialIndex);
    if (outTexFile.empty())
    {
        // Fallback: check for a texture matching the model name in the same folder or assets/
        static const char* exts[] = { ".png", ".jpg", ".jpeg", ".tga", ".dds" };
        for (const char* ext : exts)
        {
            std::string cand = ctx.directory.empty()
                ? ("assets/" + ctx.modelName + ext)
                : (ctx.directory + "/" + ctx.modelName + ext);
            if (!fs::exists(cand)) cand = "assets/" + ctx.modelName + ext;
            if (fs::exists(cand))
            {
                auto texIt = ctx.exportedTextures.find(cand);
                if (texIt != ctx.exportedTextures.end())
                {
                    outTexFile = texIt->second;
                }
                else
                {
                    std::string texBin = (fs::path(ctx.outputDir) / "Textures" / (SanitizeName(ctx.modelName) + ".ctex")).generic_string();
                    if (!fs::exists(texBin))
                    {
                        ExportTextureToCustomFormat(cand, texBin);
                    }
                    ctx.exportedTextures[cand] = texBin;
                    outTexFile = texBin;
                }
                break;
            }
        }
    }

    ctx.meshFiles[meshIndex] = outMeshFile;
    ctx.meshTextureFiles[meshIndex] = outTexFile;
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

    // Merge auxiliary FBX pivot nodes with their single child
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
    outNode.meshFile.clear();
    outNode.textureFile.clear();
    outNode.children.clear();

    if (node->mNumMeshes == 1)
    {
        ExportMeshOnce(ctx, node->mMeshes[0], outNode.meshFile, outNode.textureFile);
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
            ExportMeshOnce(ctx, meshIdx, meshChild.meshFile, meshChild.textureFile);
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
    return ExportToCustomFormat(sourceModelPath, outputDir, outModelFile, MeshImportOptions());
}

bool Model::ExportToCustomFormat(const std::string& sourceModelPath,
                                 const std::string& outputDir,
                                 std::string& outModelFile,
                                 const MeshImportOptions& options)
{
    MeshImportOptions effectiveOptions = options;
    std::string metaPath = sourceModelPath + ".meta";
    if (fs::exists(metaPath))
    {
        AssetMetadata meta;
        if (meta.LoadFromFile(metaPath))
        {
            MeshImportOptions defaultOpts;
            if (options.globalScale == defaultOpts.globalScale &&
                options.ignoreCameras == defaultOpts.ignoreCameras &&
                options.ignoreLights == defaultOpts.ignoreLights &&
                options.axisConversion == defaultOpts.axisConversion)
            {
                effectiveOptions = meta.meshOptions;
            }
        }
    }

    fs::path srcPath(sourceModelPath);
    std::string modelName = srcPath.stem().generic_string();
    outModelFile = (fs::path(outputDir) / "Models" / (modelName + ".cmodel")).generic_string();

    Assimp::Importer importer;
    importer.SetPropertyBool(AI_CONFIG_IMPORT_FBX_PRESERVE_PIVOTS, false);

    unsigned int flags = aiProcess_Triangulate | aiProcess_FlipUVs | aiProcess_GenNormals;
    int removeFlags = 0;
    if (effectiveOptions.ignoreCameras) removeFlags |= aiComponent_CAMERAS;
    if (effectiveOptions.ignoreLights) removeFlags |= aiComponent_LIGHTS;
    if (removeFlags != 0)
    {
        importer.SetPropertyInteger(AI_CONFIG_PP_RVC_FLAGS, removeFlags);
        flags |= aiProcess_RemoveComponent;
    }

    const aiScene* scene = importer.ReadFile(sourceModelPath, flags);
    if (!scene || scene->mFlags & AI_SCENE_FLAGS_INCOMPLETE || !scene->mRootNode)
    {
        LOG("ERROR::ASSIMP: %s", importer.GetErrorString());
        return false;
    }

    fs::create_directories(fs::path(outputDir) / "Meshes");
    fs::create_directories(fs::path(outputDir) / "Textures");
    fs::create_directories(fs::path(outputDir) / "Models");

    ExportContext ctx;
    ctx.scene = scene;
    ctx.modelName = modelName;
    ctx.directory = srcPath.parent_path().generic_string();
    ctx.outputDir = outputDir;

    if (effectiveOptions.ignoreCameras)
    {
        for (unsigned int i = 0; i < scene->mNumCameras; ++i)
        {
            ctx.ignoredNodeNames.insert(scene->mCameras[i]->mName.C_Str());
        }
    }
    if (effectiveOptions.ignoreLights)
    {
        for (unsigned int i = 0; i < scene->mNumLights; ++i)
        {
            ctx.ignoredNodeNames.insert(scene->mLights[i]->mName.C_Str());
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

    return CustomFormat::SaveModel(outModelFile, rootNode);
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

    if (!node.meshFile.empty())
    {
        ComponentMesh* compMesh = static_cast<ComponentMesh*>(go->CreateComponent(ComponentType::MESH));
        if (compMesh)
        {
            compMesh->LoadFromCustomFile(node.meshFile);
        }
    }
    if (!node.textureFile.empty())
    {
        ComponentTexture* compTex = static_cast<ComponentTexture*>(go->CreateComponent(ComponentType::TEXTURE));
        if (compTex)
        {
            compTex->LoadFromCustomFile(node.textureFile);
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
    CustomModelNode rootNode;
    if (!CustomFormat::LoadModel(customModelPath, rootNode))
    {
        LOG("[Model] Failed to load custom model from %s", customModelPath.c_str());
        return nullptr;
    }
    return BuildGOFromNode(rootNode, parent);
}
