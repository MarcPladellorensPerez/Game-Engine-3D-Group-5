#include "Metadata.h"
#include "Application.h"
#include "ModuleResources.h"
#include "Globals.h"
#include "Model.h"
#include "CustomFormat.h"
#include <rapidjson/document.h>
#include <rapidjson/prettywriter.h>
#include <rapidjson/stringbuffer.h>
#include <IL/il.h>
#include <IL/ilu.h>
#include <fstream>
#include <sstream>
#include <filesystem>
#include <random>
#include <unordered_set>
#include <chrono>
#include <unordered_map>
#include <functional>
#include <algorithm>

namespace fs = std::filesystem;

static bool g_devILInitialized = false;
static void EnsureDevIL()
{
    if (!g_devILInitialized)
    {
        ilInit();
        iluInit();
        g_devILInitialized = true;
    }
}

static uint64_t GetFileTimestamp(const std::string& path)
{
    if (!fs::exists(path)) return 0;
    std::error_code ec;
    auto ftime = fs::last_write_time(path, ec);
    if (ec) return 0;
    auto s_time = std::chrono::clock_cast<std::chrono::system_clock>(ftime);
    auto secs = std::chrono::duration_cast<std::chrono::seconds>(s_time.time_since_epoch()).count();
    return static_cast<uint64_t>(secs > 0 ? secs : 0);
}

static std::string GetTimestampsFilePath(const std::string& libraryDir)
{
    return (fs::path(libraryDir) / "timestamps.json").generic_string();
}

static std::unordered_map<std::string, uint64_t> LoadTimestamps(const std::string& libraryDir)
{
    std::unordered_map<std::string, uint64_t> result;
    std::string path = GetTimestampsFilePath(libraryDir);
    std::ifstream in(path);
    if (!in.is_open()) return result;

    std::stringstream ss;
    ss << in.rdbuf();
    rapidjson::Document doc;
    if (doc.Parse(ss.str().c_str()).HasParseError() || !doc.IsObject()) return result;

    for (auto it = doc.MemberBegin(); it != doc.MemberEnd(); ++it)
    {
        if (it->name.IsString() && it->value.IsUint64())
        {
            result[it->name.GetString()] = it->value.GetUint64();
        }
    }
    return result;
}

static void SaveTimestamps(const std::string& libraryDir, const std::unordered_map<std::string, uint64_t>& map)
{
    fs::create_directories(libraryDir);
    rapidjson::StringBuffer sb;
    rapidjson::PrettyWriter<rapidjson::StringBuffer> writer(sb);
    writer.StartObject();
    for (const auto& [k, v] : map)
    {
        writer.Key(k.c_str());
        writer.Uint64(v);
    }
    writer.EndObject();

    std::ofstream out(GetTimestampsFilePath(libraryDir));
    if (out.is_open())
    {
        out << sb.GetString();
    }
}

uint64_t AssetMetadata::GetOrCreateMeshUID(const std::string& meshName)
{
    for (const auto& m : meshes)
    {
        if (m.name == meshName && m.uid != 0)
        {
            return m.uid;
        }
    }
    SubResourceMeta entry;
    entry.name = meshName;
    entry.uid = MetaManager::GenerateUID();
    meshes.push_back(entry);
    return entry.uid;
}

uint64_t AssetMetadata::GetOrCreateTextureUID(const std::string& texName, const std::string& texAssetPath)
{
    for (auto& t : textures)
    {
        if (t.name == texName && t.uid != 0)
        {
            if (t.assetPath.empty() && !texAssetPath.empty())
            {
                t.assetPath = texAssetPath;
            }
            return t.uid;
        }
    }
    SubResourceMeta entry;
    entry.name = texName;
    entry.uid = MetaManager::GenerateUID();
    entry.assetPath = texAssetPath;
    textures.push_back(entry);
    return entry.uid;
}

uint64_t AssetMetadata::GetOptionsHash() const
{
    uint64_t h = 0x9e3779b97f4a7c15ULL;
    h ^= (uint64_t)texOptions.flipY + 0x517cc1b727220a95ULL + (h << 6) + (h >> 2);
    h ^= (uint64_t)texOptions.flipX + 0x517cc1b727220a95ULL + (h << 6) + (h >> 2);
    h ^= (uint64_t)texOptions.filterMode + 0x517cc1b727220a95ULL + (h << 6) + (h >> 2);
    h ^= (uint64_t)texOptions.wrapMode + 0x517cc1b727220a95ULL + (h << 6) + (h >> 2);
    union { float f; uint32_t u; } u;
    u.f = meshOptions.globalScale;
    h ^= (uint64_t)u.u + 0x517cc1b727220a95ULL + (h << 6) + (h >> 2);
    h ^= (uint64_t)meshOptions.ignoreCameras + 0x517cc1b727220a95ULL + (h << 6) + (h >> 2);
    h ^= (uint64_t)meshOptions.ignoreLights + 0x517cc1b727220a95ULL + (h << 6) + (h >> 2);
    h ^= (uint64_t)meshOptions.axisConversion + 0x517cc1b727220a95ULL + (h << 6) + (h >> 2);
    return h;
}

bool AssetMetadata::SaveToFile(const std::string& metaFilePath) const
{
    rapidjson::StringBuffer sb;
    rapidjson::PrettyWriter<rapidjson::StringBuffer> writer(sb);

    writer.StartObject();

    writer.Key("uid");
    writer.Uint64(uid);

    writer.Key("type");
    writer.Int(static_cast<int>(type));

    writer.Key("assetPath");
    writer.String(assetPath.c_str());

    writer.Key("optionsHash");
    writer.Uint64(GetOptionsHash());

    writer.Key("textureOptions");
    writer.StartObject();
    writer.Key("flipY");
    writer.Bool(texOptions.flipY);
    writer.Key("flipX");
    writer.Bool(texOptions.flipX);
    writer.Key("filterMode");
    writer.Int(texOptions.filterMode);
    writer.Key("wrapMode");
    writer.Int(texOptions.wrapMode);
    writer.EndObject();

    writer.Key("meshOptions");
    writer.StartObject();
    writer.Key("globalScale");
    writer.Double(static_cast<double>(meshOptions.globalScale));
    writer.Key("ignoreCameras");
    writer.Bool(meshOptions.ignoreCameras);
    writer.Key("ignoreLights");
    writer.Bool(meshOptions.ignoreLights);
    writer.Key("axisConversion");
    writer.Int(meshOptions.axisConversion);
    writer.EndObject();

    writer.Key("meshes");
    writer.StartArray();
    for (const auto& m : meshes)
    {
        writer.StartObject();
        writer.Key("name");
        writer.String(m.name.c_str());
        writer.Key("uid");
        writer.Uint64(m.uid);
        writer.EndObject();
    }
    writer.EndArray();

    writer.Key("textures");
    writer.StartArray();
    for (const auto& t : textures)
    {
        writer.StartObject();
        writer.Key("name");
        writer.String(t.name.c_str());
        writer.Key("uid");
        writer.Uint64(t.uid);
        if (!t.assetPath.empty())
        {
            writer.Key("assetPath");
            writer.String(t.assetPath.c_str());
        }
        writer.EndObject();
    }
    writer.EndArray();

    writer.Key("generatedFiles");
    writer.StartArray();
    for (const auto& file : generatedFiles)
    {
        writer.String(file.c_str());
    }
    writer.EndArray();

    writer.EndObject();

    std::ofstream out(metaFilePath);
    if (!out.is_open()) return false;
    out << sb.GetString();
    return true;
}

bool AssetMetadata::LoadFromFile(const std::string& metaFilePath)
{
    std::ifstream in(metaFilePath);
    if (!in.is_open()) return false;

    std::stringstream ss;
    ss << in.rdbuf();
    std::string jsonStr = ss.str();

    rapidjson::Document doc;
    if (doc.Parse(jsonStr.c_str()).HasParseError()) return false;

    if (doc.HasMember("uid") && doc["uid"].IsUint64())
        uid = doc["uid"].GetUint64();

    if (doc.HasMember("type") && doc["type"].IsInt())
        type = static_cast<AssetType>(doc["type"].GetInt());

    if (doc.HasMember("assetPath") && doc["assetPath"].IsString())
        assetPath = doc["assetPath"].GetString();

    if (doc.HasMember("optionsHash") && doc["optionsHash"].IsUint64())
        optionsHash = doc["optionsHash"].GetUint64();

    if (doc.HasMember("textureOptions") && doc["textureOptions"].IsObject())
    {
        const auto& to = doc["textureOptions"];
        if (to.HasMember("flipY") && to["flipY"].IsBool()) texOptions.flipY = to["flipY"].GetBool();
        if (to.HasMember("flipX") && to["flipX"].IsBool()) texOptions.flipX = to["flipX"].GetBool();
        if (to.HasMember("filterMode") && to["filterMode"].IsInt()) texOptions.filterMode = to["filterMode"].GetInt();
        if (to.HasMember("wrapMode") && to["wrapMode"].IsInt()) texOptions.wrapMode = to["wrapMode"].GetInt();
    }

    if (doc.HasMember("meshOptions") && doc["meshOptions"].IsObject())
    {
        const auto& mo = doc["meshOptions"];
        if (mo.HasMember("globalScale") && mo["globalScale"].IsNumber()) meshOptions.globalScale = static_cast<float>(mo["globalScale"].GetDouble());
        if (mo.HasMember("ignoreCameras") && mo["ignoreCameras"].IsBool()) meshOptions.ignoreCameras = mo["ignoreCameras"].GetBool();
        if (mo.HasMember("ignoreLights") && mo["ignoreLights"].IsBool()) meshOptions.ignoreLights = mo["ignoreLights"].GetBool();
        if (mo.HasMember("axisConversion") && mo["axisConversion"].IsInt()) meshOptions.axisConversion = mo["axisConversion"].GetInt();
    }

    meshes.clear();
    if (doc.HasMember("meshes") && doc["meshes"].IsArray())
    {
        for (const auto& item : doc["meshes"].GetArray())
        {
            if (item.IsObject() && item.HasMember("name") && item["name"].IsString() && item.HasMember("uid") && item["uid"].IsUint64())
            {
                meshes.push_back({ item["name"].GetString(), item["uid"].GetUint64(), "" });
            }
        }
    }

    textures.clear();
    if (doc.HasMember("textures") && doc["textures"].IsArray())
    {
        for (const auto& item : doc["textures"].GetArray())
        {
            if (item.IsObject() && item.HasMember("name") && item["name"].IsString() && item.HasMember("uid") && item["uid"].IsUint64())
            {
                std::string ap = (item.HasMember("assetPath") && item["assetPath"].IsString()) ? item["assetPath"].GetString() : "";
                textures.push_back({ item["name"].GetString(), item["uid"].GetUint64(), ap });
            }
        }
    }

    generatedFiles.clear();
    if (doc.HasMember("generatedFiles") && doc["generatedFiles"].IsArray())
    {
        const auto& arr = doc["generatedFiles"];
        for (rapidjson::SizeType i = 0; i < arr.Size(); ++i)
        {
            if (arr[i].IsString())
            {
                generatedFiles.push_back(fs::path(arr[i].GetString()).generic_string());
            }
        }
    }

    return true;
}

uint64_t MetaManager::GenerateUID()
{
    static std::mt19937_64 rng(std::random_device{}());
    uint64_t val = 0;
    while (val == 0) val = rng();
    return val;
}

AssetType MetaManager::DetectAssetType(const std::string& filePath)
{
    std::string ext = fs::path(filePath).extension().string();
    for (char& c : ext) c = static_cast<char>(tolower(c));

    if (ext == ".fbx" || ext == ".obj" || ext == ".dae" || ext == ".gltf" || ext == ".blend")
        return AssetType::MODEL;
    if (ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".tga" || ext == ".dds" || ext == ".bmp")
        return AssetType::TEXTURE;
    if (ext == ".scene" || ext == ".json")
        return AssetType::SCENE;

    return AssetType::UNKNOWN;
}

std::string MetaManager::GetMetaPath(const std::string& assetPath)
{
    return assetPath + ".meta";
}

bool MetaManager::CreateOrLoadMeta(const std::string& assetPath, AssetMetadata& outMeta)
{
    std::string metaPath = GetMetaPath(assetPath);
    if (fs::exists(metaPath))
    {
        if (outMeta.LoadFromFile(metaPath) && outMeta.uid != 0)
        {
            return true;
        }
    }

    outMeta.uid = GenerateUID();
    outMeta.type = DetectAssetType(assetPath);
    outMeta.assetPath = fs::path(assetPath).generic_string();
    outMeta.generatedFiles.clear();

    return outMeta.SaveToFile(metaPath);
}

bool MetaManager::ImportAssetToLibrary(const std::string& assetPath, AssetMetadata& meta, const std::string& libraryDir)
{
    fs::create_directories(fs::path(libraryDir) / "Meshes");
    fs::create_directories(fs::path(libraryDir) / "Textures");
    fs::create_directories(fs::path(libraryDir) / "Models");

    if (meta.uid == 0) meta.uid = GenerateUID();
    meta.generatedFiles.clear();

    if (meta.type == AssetType::MODEL)
    {
        std::string outModelFile;
        if (Model::ExportToCustomFormat(assetPath, libraryDir, outModelFile, meta))
        {
            meta.generatedFiles.push_back(fs::path(outModelFile).generic_string());
            for (const auto& sub : meta.meshes)
            {
                std::string p = ModuleResources::GetLibraryPath(ResourceType::MESH, sub.uid, libraryDir);
                if (std::find(meta.generatedFiles.begin(), meta.generatedFiles.end(), p) == meta.generatedFiles.end())
                    meta.generatedFiles.push_back(p);
            }
            for (const auto& sub : meta.textures)
            {
                std::string p = ModuleResources::GetLibraryPath(ResourceType::TEXTURE, sub.uid, libraryDir);
                if (std::find(meta.generatedFiles.begin(), meta.generatedFiles.end(), p) == meta.generatedFiles.end())
                    meta.generatedFiles.push_back(p);
            }
            LOG("[MetaManager] Imported model '%s' to '%s'", assetPath.c_str(), outModelFile.c_str());
        }
        else
        {
            LOG("[MetaManager] Failed to import model '%s'", assetPath.c_str());
            return false;
        }
    }
    else if (meta.type == AssetType::TEXTURE)
    {
        std::string outTexFile = ModuleResources::GetLibraryPath(ResourceType::TEXTURE, meta.uid, libraryDir);

        EnsureDevIL();
        ilEnable(IL_ORIGIN_SET);
        ilOriginFunc(IL_ORIGIN_UPPER_LEFT);
        ILuint imgId = 0;
        ilGenImages(1, &imgId);
        ilBindImage(imgId);

        bool saved = false;
        if (ilLoadImage(assetPath.c_str()))
        {
            ilConvertImage(IL_RGBA, IL_UNSIGNED_BYTE);
            int w = ilGetInteger(IL_IMAGE_WIDTH);
            int h = ilGetInteger(IL_IMAGE_HEIGHT);
            int comp = 4;
            if (ilGetInteger(IL_IMAGE_ORIGIN) != IL_ORIGIN_UPPER_LEFT)
            {
                iluFlipImage();
            }
            if (meta.texOptions.flipY) iluFlipImage();
            if (meta.texOptions.flipX) iluMirror();

            unsigned char* data = ilGetData();
            if (data && CustomFormat::SaveTexture(outTexFile, w, h, comp, data))
            {
                meta.generatedFiles.push_back(outTexFile);
                saved = true;
                LOG("[MetaManager] Imported texture '%s' to '%s'", assetPath.c_str(), outTexFile.c_str());
            }
        }
        ilDeleteImages(1, &imgId);

        if (!saved)
        {
            LOG("[MetaManager] Failed to import texture '%s'", assetPath.c_str());
            return false;
        }
    }

    auto timestamps = LoadTimestamps(libraryDir);
    timestamps[fs::path(assetPath).generic_string()] = GetFileTimestamp(assetPath);
    SaveTimestamps(libraryDir, timestamps);

    meta.optionsHash = meta.GetOptionsHash();
    meta.SaveToFile(GetMetaPath(assetPath));
    return true;
}

static bool HasTextureSourceWithUID(const std::string& assetsDir, uint64_t uid, const std::string& excludeAssetPath)
{
    std::error_code ec;
    if (!fs::exists(assetsDir, ec)) return false;

    std::string normExclude = fs::path(excludeAssetPath).lexically_normal().generic_string();
    for (const auto& entry : fs::recursive_directory_iterator(assetsDir, ec))
    {
        if (!entry.is_regular_file(ec)) continue;
        std::string p = entry.path().generic_string();
        if (p.ends_with(".meta")) continue;
        if (fs::path(p).lexically_normal().generic_string() == normExclude) continue;
        if (MetaManager::DetectAssetType(p) == AssetType::TEXTURE)
        {
            AssetMetadata texMeta;
            if (texMeta.LoadFromFile(MetaManager::GetMetaPath(p)) && texMeta.uid == uid)
            {
                return true;
            }
        }
    }
    return false;
}

static void CleanupAssetLibraryAndResources(const std::string& assetPath, const AssetMetadata& meta, const std::string& assetsDir)
{
    for (const auto& genFile : meta.generatedFiles)
    {
        std::error_code ec;
        if (!fs::exists(genFile, ec)) continue;

        if (genFile.ends_with(".ctex") && meta.type == AssetType::MODEL)
        {
            uint64_t texUid = 0;
            try { texUid = std::stoull(fs::path(genFile).stem().string()); } catch (...) {}
            if (texUid != 0 && HasTextureSourceWithUID(assetsDir, texUid, assetPath))
            {
                continue;
            }
        }

        fs::remove(genFile, ec);
        LOG("[MetaManager] Deleted Library file: %s", genFile.c_str());
    }

    if (App && App->resources)
    {
        App->resources->UnregisterResourceByAssetPath(assetPath);
        if (meta.uid != 0)
        {
            App->resources->UnregisterResource(meta.uid);
        }
    }
}

bool MetaManager::ScanAssetsAndSyncLibrary(const std::string& assetsDir, const std::string& libraryDir)
{
    if (!fs::exists(assetsDir))
    {
        fs::create_directories(assetsDir);
        return true;
    }

    LOG("[MetaManager] Scanning assets directory: %s", assetsDir.c_str());

    auto timestamps = LoadTimestamps(libraryDir);

    std::vector<std::string> orphanedMetas;
    for (const auto& entry : fs::recursive_directory_iterator(assetsDir))
    {
        if (entry.is_regular_file())
        {
            std::string pathStr = entry.path().generic_string();
            if (pathStr.ends_with(".meta"))
            {
                std::string sourceAsset = pathStr.substr(0, pathStr.length() - 5);
                if (!fs::exists(sourceAsset))
                {
                    orphanedMetas.push_back(pathStr);
                }
            }
        }
    }
    for (const auto& metaPath : orphanedMetas)
    {
        std::string sourceAsset = metaPath.substr(0, metaPath.length() - 5);
        AssetMetadata orphanMeta;
        if (orphanMeta.LoadFromFile(metaPath))
        {
            CleanupAssetLibraryAndResources(sourceAsset, orphanMeta, assetsDir);
        }
        timestamps.erase(sourceAsset);
        LOG("[MetaManager] Removing orphaned meta file: %s", metaPath.c_str());
        std::error_code ec;
        fs::remove(metaPath, ec);
    }

    struct ScannedAsset
    {
        std::string pathStr;
        AssetType type;
        AssetMetadata meta;
    };
    std::vector<ScannedAsset> scannedAssets;

    // Import standalone textures first so models can reference their UIDs cleanly
    std::vector<std::string> textureFiles;
    std::vector<std::string> modelFiles;
    for (const auto& entry : fs::recursive_directory_iterator(assetsDir))
    {
        if (!entry.is_regular_file()) continue;
        std::string pathStr = entry.path().generic_string();
        if (pathStr.ends_with(".meta")) continue;

        AssetType type = DetectAssetType(pathStr);
        if (type == AssetType::TEXTURE) textureFiles.push_back(pathStr);
        else if (type == AssetType::MODEL) modelFiles.push_back(pathStr);
    }

    auto processAssetList = [&](const std::vector<std::string>& files, AssetType type) {
        for (const std::string& pathStr : files)
        {
            AssetMetadata meta;
            CreateOrLoadMeta(pathStr, meta);

            uint64_t currentMod = GetFileTimestamp(pathStr);
            uint64_t cachedMod = 0;
            auto tsIt = timestamps.find(pathStr);
            if (tsIt != timestamps.end()) cachedMod = tsIt->second;

            uint64_t currentOptHash = meta.GetOptionsHash();
            bool optionsChanged = (meta.optionsHash == 0 || meta.optionsHash != currentOptHash);
            bool needsReimport = (cachedMod == 0 || currentMod != cachedMod || optionsChanged || meta.generatedFiles.empty());

            if (!needsReimport)
            {
                for (const auto& genFile : meta.generatedFiles)
                {
                    if (!fs::exists(genFile))
                    {
                        needsReimport = true;
                        break;
                    }
                }
            }

            if (needsReimport)
            {
                LOG("[MetaManager] Re-importing asset: %s", pathStr.c_str());
                if (ImportAssetToLibrary(pathStr, meta, libraryDir))
                {
                    timestamps[pathStr] = currentMod;
                    if (App && App->resources)
                    {
                        App->resources->ReloadResourcesForAsset(pathStr);
                    }
                }
            }

            scannedAssets.push_back({pathStr, type, meta});
        }
    };

    processAssetList(textureFiles, AssetType::TEXTURE);
    processAssetList(modelFiles, AssetType::MODEL);

    SaveTimestamps(libraryDir, timestamps);

    if (App && App->resources)
    {
        for (const auto& item : scannedAssets)
        {
            if (item.type == AssetType::TEXTURE)
            {
                std::string stem = fs::path(item.pathStr).stem().generic_string();
                std::string libTex = ModuleResources::GetLibraryPath(ResourceType::TEXTURE, item.meta.uid, libraryDir);
                App->resources->RegisterResource(item.meta.uid, ResourceType::TEXTURE, stem, item.pathStr, libTex);
            }
        }

        for (const auto& item : scannedAssets)
        {
            if (item.type == AssetType::MODEL)
            {
                for (const auto& m : item.meta.meshes)
                {
                    std::string libMesh = ModuleResources::GetLibraryPath(ResourceType::MESH, m.uid, libraryDir);
                    App->resources->RegisterResource(m.uid, ResourceType::MESH, m.name, item.pathStr, libMesh);
                }
                for (const auto& t : item.meta.textures)
                {
                    std::string libTex = ModuleResources::GetLibraryPath(ResourceType::TEXTURE, t.uid, libraryDir);
                    App->resources->RegisterResource(t.uid, ResourceType::TEXTURE, t.name,
                                                     t.assetPath.empty() ? item.pathStr : t.assetPath, libTex);
                }
            }
        }
    }

    return true;
}

bool MetaManager::RegenerateLibrary(const std::string& assetsDir, const std::string& libraryDir)
{
    LOG("[MetaManager] Regenerating entire Library from Assets and .meta files...");

    if (fs::exists(libraryDir))
    {
        std::error_code ec;
        fs::remove_all(libraryDir, ec);
    }

    fs::create_directories(fs::path(libraryDir) / "Meshes");
    fs::create_directories(fs::path(libraryDir) / "Textures");
    fs::create_directories(fs::path(libraryDir) / "Models");

    ScanAssetsAndSyncLibrary(assetsDir, libraryDir);

    LOG("[MetaManager] Library regenerated successfully.");
    return true;
}

bool MetaManager::DeleteAsset(const std::string& assetPath, const std::string& libraryDir)
{
    std::string metaPath = GetMetaPath(assetPath);
    AssetMetadata meta;
    if (meta.LoadFromFile(metaPath))
    {
        // A texture can be generated by its own image and by a model that uses it: keep the shared files
        std::unordered_set<std::string> sharedFiles;
        const fs::path assetsRoot = *fs::path(assetPath).begin();
        std::error_code scanEc;
        for (const auto& entry : fs::recursive_directory_iterator(assetsRoot, scanEc))
        {
            if (!entry.is_regular_file() || entry.path().extension() != ".meta") continue;
            if (entry.path().generic_string() == fs::path(metaPath).generic_string()) continue;

            AssetMetadata other;
            if (other.LoadFromFile(entry.path().generic_string()))
            {
                sharedFiles.insert(other.generatedFiles.begin(), other.generatedFiles.end());
            }
        }

        for (const auto& genFile : meta.generatedFiles)
        {
            if (sharedFiles.count(genFile) > 0)
            {
                LOG("[MetaManager] Kept shared Library file: %s", genFile.c_str());
                continue;
            }
            if (fs::exists(genFile))
            {
                std::error_code ec;
                fs::remove(genFile, ec);
                LOG("[MetaManager] Deleted Library file: %s", genFile.c_str());
            }
        }
    }
    if (App && App->resources)
    {
        App->resources->UnregisterResourceByAssetPath(assetPath);
        if (meta.uid != 0)
        {
            App->resources->UnregisterResource(meta.uid);
        }
    }

    auto timestamps = LoadTimestamps(libraryDir);
    timestamps.erase(fs::path(assetPath).generic_string());
    SaveTimestamps(libraryDir, timestamps);

    if (fs::exists(assetPath))
    {
        std::error_code ec;
        fs::remove(assetPath, ec);
        LOG("[MetaManager] Deleted Asset file: %s", assetPath.c_str());
    }

    if (fs::exists(metaPath))
    {
        std::error_code ec;
        fs::remove(metaPath, ec);
        LOG("[MetaManager] Deleted Meta file: %s", metaPath.c_str());
    }

    return true;
}
