#pragma once
#include <string>

class GameObject;
struct AssetMetadata;
struct MeshImportOptions;

class Model
{
public:
    static bool ExportToCustomFormat(const std::string& sourceModelPath,
                                     const std::string& outputDir,
                                     std::string& outModelFile,
                                     AssetMetadata& modelMeta);

    static bool ExportToCustomFormat(const std::string& sourceModelPath,
                                     const std::string& outputDir,
                                     std::string& outModelFile);

    static GameObject* LoadFromCustomModel(const std::string& customModelPath, GameObject* parent = nullptr);
};
