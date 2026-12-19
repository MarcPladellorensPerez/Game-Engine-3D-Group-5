#pragma once
#include <string>

struct TextureImportOptions;

namespace TextureImporter
{
    void Init();
    bool Import(const std::string& assetPath, const TextureImportOptions& options, const std::string& outLibraryPath);
    std::string GetVersionString();
}
