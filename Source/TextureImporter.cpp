#include "TextureImporter.h"
#include "Metadata.h"
#include "CustomFormat.h"
#include "Globals.h"
#include <IL/il.h>
#include <IL/ilu.h>
#include <chrono>
#include <filesystem>

namespace fs = std::filesystem;

static bool g_devilInitialized = false;

void TextureImporter::Init()
{
    if (!g_devilInitialized)
    {
        ilInit();
        iluInit();
        ilEnable(IL_ORIGIN_SET);
        ilOriginFunc(IL_ORIGIN_UPPER_LEFT);
        g_devilInitialized = true;
    }
}

bool TextureImporter::Import(const std::string& assetPath, const TextureImportOptions& options, const std::string& outLibraryPath)
{
    Init();

    auto startTime = std::chrono::high_resolution_clock::now();

    ILuint imgId = 0;
    ilGenImages(1, &imgId);
    ilBindImage(imgId);

    if (!ilLoadImage(assetPath.c_str()))
    {
        ilDeleteImages(1, &imgId);
        LOG("[TextureImporter] Failed to load image '%s' with DevIL", assetPath.c_str());
        return false;
    }

    ilConvertImage(IL_RGBA, IL_UNSIGNED_BYTE);
    if (ilGetInteger(IL_IMAGE_ORIGIN) != IL_ORIGIN_UPPER_LEFT)
    {
        iluFlipImage();
    }
    int w = ilGetInteger(IL_IMAGE_WIDTH);
    int h = ilGetInteger(IL_IMAGE_HEIGHT);
    const int comp = 4;

    if (options.flipY)
    {
        iluFlipImage();
    }
    if (options.flipX)
    {
        iluMirror();
    }

    unsigned char* data = ilGetData();
    bool saved = false;
    if (data)
    {
        fs::create_directories(fs::path(outLibraryPath).parent_path());
        saved = CustomFormat::SaveTexture(outLibraryPath, w, h, comp, data);
    }

    ilDeleteImages(1, &imgId);

    if (!saved)
    {
        LOG("[TextureImporter] Failed to save custom texture '%s'", outLibraryPath.c_str());
        return false;
    }

    auto endTime = std::chrono::high_resolution_clock::now();
    double elapsedMs = std::chrono::duration<double, std::milli>(endTime - startTime).count();
    LOG("[TextureImporter] Imported '%s' -> '%s' (%dx%d) in %.2f ms (DevIL)",
        assetPath.c_str(), outLibraryPath.c_str(), w, h, elapsedMs);
    return true;
}

std::string TextureImporter::GetVersionString()
{
    Init();
    int ver = ilGetInteger(IL_VERSION_NUM);
    int major = ver / 100;
    int minor = (ver / 10) % 10;
    int patch = ver % 10;
    return "DevIL " + std::to_string(major) + "." + std::to_string(minor) + "." + std::to_string(patch);
}
