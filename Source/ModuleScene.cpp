#include "ModuleScene.h"
#include "Application.h"
#include "GameObject.h"
#include "ComponentMesh.h"
#include "ComponentTexture.h"
#include "Model.h"
#include "Metadata.h"
#include "Globals.h"
#include <algorithm>
#include <filesystem>

ModuleScene::ModuleScene() {}
ModuleScene::~ModuleScene() {}

bool ModuleScene::Init()
{
    LOG("Creating scene");

    // Baker_house loaded automatically at startup
    LoadModel("assets/BakerHouse.fbx");

    return true;
}

UpdateStatus ModuleScene::Update()
{
    for (GameObject* go : gameObjects)
    {
        if (go) go->Update();
    }
    return UPDATE_CONTINUE;
}

bool ModuleScene::CleanUp()
{
    LOG("Destroying scene");
    ClearScene();
    return true;
}

bool ModuleScene::IsDescendantOf(const GameObject* candidate, const GameObject* potentialAncestor) const
{
    if (!candidate || !potentialAncestor) return false;
    const GameObject* curr = candidate->GetParent();
    while (curr)
    {
        if (curr == potentialAncestor) return true;
        curr = curr->GetParent();
    }
    return false;
}

int ModuleScene::GetRootGameObjectIndex(const GameObject* go) const
{
    for (size_t i = 0; i < gameObjects.size(); ++i)
    {
        if (gameObjects[i] == go) return static_cast<int>(i);
    }
    return -1;
}

void ModuleScene::AddGameObject(GameObject* go, GameObject* parent, int index)
{
    if (!go) return;

    if (parent)
    {
        parent->InsertChild(index, go);
    }
    else
    {
        go->SetParent(nullptr);
        if (std::find(gameObjects.begin(), gameObjects.end(), go) == gameObjects.end())
        {
            if (index >= 0 && index <= static_cast<int>(gameObjects.size()))
            {
                gameObjects.insert(gameObjects.begin() + index, go);
            }
            else
            {
                gameObjects.push_back(go);
            }
        }
    }
}

void ModuleScene::DetachGameObject(GameObject* go)
{
    if (!go) return;

    if (selectedGameObject == go || IsDescendantOf(selectedGameObject, go))
    {
        selectedGameObject = nullptr;
    }

    if (go->GetParent())
    {
        go->GetParent()->RemoveChild(go);
    }
    else
    {
        auto it = std::find(gameObjects.begin(), gameObjects.end(), go);
        if (it != gameObjects.end())
        {
            gameObjects.erase(it);
        }
    }
}

void ModuleScene::DeleteGameObject(GameObject* go)
{
    if (!go) return;
    DetachGameObject(go);
    delete go;
}

void ModuleScene::ClearScene()
{
    while (!gameObjects.empty())
    {
        GameObject* go = gameObjects.back();
        gameObjects.pop_back();
        if (go) delete go;
    }
    selectedGameObject = nullptr;
}

GameObject* ModuleScene::CreateGameObject(const std::string& name, GameObject* parent)
{
    GameObject* go = new GameObject(name, parent);
    if (!parent)
    {
        gameObjects.push_back(go);
    }
    selectedGameObject = go;
    return go;
}

GameObject* ModuleScene::CreatePrimitive(const std::string& type, GameObject* parent)
{
    std::string name = type + " " + std::to_string(gameObjects.size() + 1);
    GameObject* go = new GameObject(name, parent);
    ComponentMesh* mesh = static_cast<ComponentMesh*>(go->CreateComponent(ComponentType::MESH));
    if (mesh)
    {
        if (type == "Cube") mesh->CreateCube();
        else if (type == "Plane" || type == "Plane / Quad") mesh->CreatePlane();
        else if (type == "Sphere") mesh->CreateSphere();
        else if (type == "Cylinder") mesh->CreateCylinder();
        else if (type == "Pyramid") mesh->CreatePyramid();
        else if (type == "Triangle") mesh->CreateTriangle();
        mesh->meshName = type;
    }

    if (!parent)
    {
        gameObjects.push_back(go);
    }
    selectedGameObject = go;
    LOG("Created basic geometry: %s", type.c_str());
    return go;
}

GameObject* ModuleScene::LoadModel(const std::string& path)
{
    std::filesystem::path p(path);
    std::string ext = p.extension().string();
    for (char& c : ext) c = static_cast<char>(tolower(c));

    GameObject* newObj = nullptr;
    if (ext == ".cmodel")
    {
        newObj = Model::LoadFromCustomModel(path);
    }
    else
    {
        std::string stem = p.stem().string();
        std::string customModelFile = (std::filesystem::path("Library") / "Models" / (stem + ".cmodel")).generic_string();

        AssetMetadata meta;
        MetaManager::CreateOrLoadMeta(path, meta);

        // Check if options changed in .meta or if the library file is missing
        uint64_t currentOptHash = meta.GetOptionsHash();
        bool optionsChanged = (meta.optionsHash == 0 || meta.optionsHash != currentOptHash);
        bool fileMissing = !std::filesystem::exists(customModelFile);

        if (optionsChanged || fileMissing)
        {
            MetaManager::ImportAssetToLibrary(path, meta, "Library");
        }

        if (std::filesystem::exists(customModelFile))
        {
            newObj = Model::LoadFromCustomModel(customModelFile);
        }
        else
        {
            newObj = Model::LoadToGameObject(path);
        }
    }

    if (!newObj)
    {
        return nullptr;
    }

    gameObjects.push_back(newObj);
    selectedGameObject = newObj;

    return newObj;
}

void ModuleScene::ApplyTextureToSelected(const std::string& texturePath)
{
    GameObject* target = selectedGameObject;
    if (!target && !gameObjects.empty())
    {
        target = gameObjects.back();
    }

    if (!target)
    {
        LOG("[WARNING] Cannot apply texture: No GameObject in scene.");
        return;
    }

    auto applyTexToGO = [&](GameObject* go) {
        if (!go) return;
        ComponentTexture* tex = go->GetComponent<ComponentTexture>();
        if (!tex)
        {
            tex = static_cast<ComponentTexture*>(go->CreateComponent(ComponentType::TEXTURE));
        }
        if (tex)
        {
            tex->LoadTexture(texturePath);
        }
    };

    applyTexToGO(target);
    for (GameObject* child : target->GetChildren())
    {
        applyTexToGO(child);
    }
    LOG("Applied texture '%s' to GameObject '%s'", texturePath.c_str(), target->GetName().c_str());
}
