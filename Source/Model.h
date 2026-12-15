#pragma once
#include "Metadata.h"
#include <string>

class GameObject;

namespace Model
{
    GameObject* LoadToGameObject(const std::string& path, GameObject* parent = nullptr);
    bool ExportToCustomFormat(const std::string& sourceModelPath,
                              const std::string& outputDir,
                              std::string& outModelFile,
                              const MeshImportOptions& options = MeshImportOptions());
    GameObject* LoadFromCustomModel(const std::string& customModelPath, GameObject* parent = nullptr);
}
