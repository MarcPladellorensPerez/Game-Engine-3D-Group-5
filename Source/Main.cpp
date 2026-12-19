#include "Application.h"
#include "ModuleScene.h"
#include "ModuleEditor.h"
#include "ModuleCamera.h"
#include "ModuleResources.h"
#include "Globals.h"
#include "EditorCommand.h"
#include "GameObject.h"
#include "ComponentMesh.h"
#include <SDL3/SDL_main.h>
#include <imgui_impl_sdl3.h>
#include <filesystem>

static std::string CopyDroppedFileToAssets(const std::string& droppedPath)
{
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::path assetsRoot = fs::weakly_canonical("assets", ec);
    fs::path srcPath = fs::weakly_canonical(droppedPath, ec);

    if (!assetsRoot.empty() && !srcPath.empty())
    {
        fs::path rel = fs::relative(srcPath, assetsRoot, ec);
        if (!ec && !rel.empty() && rel.generic_string().rfind("..", 0) != 0 && !rel.is_absolute())
        {
            return (fs::path("assets") / rel).lexically_normal().generic_string();
        }
    }

    std::string destDir = (App && App->editor && !App->editor->GetCurrentAssetsFolder().empty())
        ? App->editor->GetCurrentAssetsFolder()
        : "assets";
    fs::create_directories(destDir, ec);

    fs::path destPath = (fs::path(destDir) / fs::path(droppedPath).filename()).lexically_normal();
    if (fs::copy_file(droppedPath, destPath, fs::copy_options::overwrite_existing, ec))
    {
        LOG("[DRAG&DROP] Copied '%s' to '%s'", droppedPath.c_str(), destPath.generic_string().c_str());
        return destPath.generic_string();
    }

    LOG("[DRAG&DROP] Failed to copy '%s' to '%s': %s", droppedPath.c_str(), destPath.generic_string().c_str(), ec.message().c_str());
    return droppedPath;
}

int main(int argc, char* argv[])
{
    App = new Application();

    if (!App->Init())
    {
        delete App;
        return -1;
    }

    UpdateStatus status = UPDATE_CONTINUE;
    bool running = true;

    while (running && status == UPDATE_CONTINUE)
    {
        SDL_Event e;
        while (SDL_PollEvent(&e))
        {
            bool cameraNavigating = (App && App->camera && App->camera->IsNavigating());
            if (!cameraNavigating || e.type != SDL_EVENT_MOUSE_MOTION)
            {
                ImGui_ImplSDL3_ProcessEvent(&e);
            }
            if (e.type == SDL_EVENT_QUIT)
            {
                // The editor may ask to save the scene first
                if (!App || !App->editor || App->editor->RequestQuit())
                {
                    running = false;
                }
            }
            else if (e.type == SDL_EVENT_DROP_FILE)
            {
                if (e.drop.data && App && App->scene)
                {
                    std::string droppedPath = e.drop.data;
                    size_t dotPos = droppedPath.find_last_of('.');
                    std::string ext = "";
                    if (dotPos != std::string::npos)
                    {
                        ext = droppedPath.substr(dotPos + 1);
                        for (auto& c : ext) c = static_cast<char>(tolower(c));
                    }

                    if (ext == "fbx" || ext == "obj" || ext == "dae" || ext == "gltf" || ext == "glb")
                    {
                        std::string assetPath = CopyDroppedFileToAssets(droppedPath);
                        if (App && App->resources)
                        {
                            App->resources->ImportFile(assetPath);
                        }
                        LOG("[DRAG&DROP] 3D Model: %s", assetPath.c_str());
                        if (App && App->editor)
                        {
                            App->editor->PromptLoadModel(assetPath);
                        }
                        else if (App && App->scene)
                        {
                            App->scene->LoadModel(assetPath);
                        }
                    }
                    else if (ext == "cmodel")
                    {
                        LOG("[DRAG&DROP] 3D Model: %s", droppedPath.c_str());
                        if (App && App->editor)
                        {
                            App->editor->PromptLoadModel(droppedPath);
                        }
                        else if (App && App->scene)
                        {
                            App->scene->LoadModel(droppedPath);
                        }
                    }
                    else if (ext == "dds" || ext == "png" || ext == "jpg" || ext == "jpeg" || ext == "tga" || ext == "bmp")
                    {
                        std::string assetPath = CopyDroppedFileToAssets(droppedPath);
                        if (App && App->resources)
                        {
                            App->resources->ImportFile(assetPath);
                        }
                        LOG("[DRAG&DROP] Texture: %s", assetPath.c_str());
                        App->scene->ApplyTextureToSelected(assetPath);
                    }
                    else if (ext == "ctex")
                    {
                        LOG("[DRAG&DROP] Texture: %s", droppedPath.c_str());
                        App->scene->ApplyTextureToSelected(droppedPath);
                    }
                    else if (ext == "cmesh")
                    {
                        LOG("[DRAG&DROP] Mesh: %s", droppedPath.c_str());
                        if (App && App->scene)
                        {
                            GameObject* target = App->scene->GetSelectedGameObject();
                            if (!target)
                            {
                                std::string meshName = std::filesystem::path(droppedPath).stem().string();
                                target = App->scene->CreateGameObject(meshName);
                            }
                            if (target)
                            {
                                ComponentMesh* mesh = target->GetComponent<ComponentMesh>();
                                if (!mesh)
                                {
                                    mesh = static_cast<ComponentMesh*>(target->CreateComponent(ComponentType::MESH));
                                }
                                if (mesh)
                                {
                                    mesh->LoadFromCustomFile(droppedPath);
                                }
                            }
                        }
                    }
                    else
                    {
                        LOG("[DRAG&DROP] Unsupported file type: %s", droppedPath.c_str());
                    }
                }
            }
        }

        status = App->Update();
    }

    App->CleanUp();
    delete App;

    return 0;
}
