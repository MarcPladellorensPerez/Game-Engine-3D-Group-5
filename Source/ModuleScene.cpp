#include "ModuleScene.h"
#include "Application.h"
#include "ModuleTime.h"
#include "GameObject.h"
#include "ComponentTransform.h"
#include "ComponentMesh.h"
#include "ComponentTexture.h"
#include "Model.h"
#include "Metadata.h"
#include "ModuleResources.h"
#include "Globals.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <unordered_map>
#include <rapidjson/document.h>
#include <rapidjson/prettywriter.h>
#include <rapidjson/stringbuffer.h>

namespace
{
    // Parents are written before their children so loading can link them in one pass
    void SaveGameObject(const GameObject* go, rapidjson::Value& list, JsonAllocator& alloc)
    {
        rapidjson::Value obj(rapidjson::kObjectType);
        obj.AddMember("uid", go->GetUID(), alloc);
        obj.AddMember("parentUID", go->GetParent() ? go->GetParent()->GetUID() : 0, alloc);
        obj.AddMember("name", rapidjson::Value(go->GetName().c_str(), alloc), alloc);
        obj.AddMember("active", go->IsActive(), alloc);

        rapidjson::Value components(rapidjson::kArrayType);
        for (const Component* comp : go->GetComponents())
        {
            rapidjson::Value compObj(rapidjson::kObjectType);
            compObj.AddMember("type", static_cast<int>(comp->GetType()), alloc);
            compObj.AddMember("active", comp->IsActive(), alloc);
            comp->Save(compObj, alloc);
            components.PushBack(compObj, alloc);
        }
        obj.AddMember("components", components, alloc);
        list.PushBack(obj, alloc);

        for (const GameObject* child : go->GetChildren())
        {
            SaveGameObject(child, list, alloc);
        }
    }
}

ModuleScene::ModuleScene() {}
ModuleScene::~ModuleScene() {}

bool ModuleScene::Init()
{
    LOG("Creating scene");

    // Street environment loaded automatically at startup
    LoadModel("assets/Street/Street environment_V01.FBX");

    return true;
}

UpdateStatus ModuleScene::Update()
{
    // GameObject logic only runs while the game clock is advancing
    if (!App || !App->time || !App->time->IsPlaying() || App->time->GetDeltaTime() <= 0.0f)
    {
        return UPDATE_CONTINUE;
    }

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
        mesh->CreatePrimitive(type);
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
        AssetMetadata meta;
        MetaManager::CreateOrLoadMeta(path, meta);

        std::string customModelFile = ModuleResources::GetLibraryPath(ResourceType::MODEL, meta.uid, "Library");

        // Check if options changed in .meta or if the library file is missing
        uint64_t currentOptHash = meta.GetOptionsHash();
        bool optionsChanged = (meta.optionsHash == 0 || meta.optionsHash != currentOptHash);
        bool fileMissing = !std::filesystem::exists(customModelFile);

        if (optionsChanged || fileMissing)
        {
            if (App && App->resources)
            {
                App->resources->ImportFile(path);
            }
            else
            {
                MetaManager::ImportAssetToLibrary(path, meta, "Library");
            }
        }

        if (std::filesystem::exists(customModelFile))
        {
            newObj = Model::LoadFromCustomModel(customModelFile);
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

    if (!App || !App->resources) return;

    uint64_t texUID = App->resources->FindUIDByLibraryPath(texturePath);
    if (texUID == 0) texUID = App->resources->Find(texturePath);
    if (texUID == 0 && std::filesystem::exists(texturePath))
    {
        texUID = App->resources->ImportFile(texturePath);
    }
    if (texUID == 0)
    {
        LOG("[WARNING] Texture resource not found for '%s'", texturePath.c_str());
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
            tex->SetResourceTexture(texUID);
        }
    };

    applyTexToGO(target);
    for (GameObject* child : target->GetChildren())
    {
        applyTexToGO(child);
    }
    LOG("Applied texture '%s' to GameObject '%s'", texturePath.c_str(), target->GetName().c_str());
}

void ModuleScene::NewScene()
{
    ClearScene();
    currentScenePath.clear();
    modified = false;
    LOG("[Scene] New scene");
}

std::string ModuleScene::SerializeScene() const
{
    rapidjson::Document doc;
    doc.SetObject();
    JsonAllocator& alloc = doc.GetAllocator();

    rapidjson::Value list(rapidjson::kArrayType);
    for (const GameObject* go : gameObjects)
    {
        SaveGameObject(go, list, alloc);
    }
    doc.AddMember("gameObjects", list, alloc);

    rapidjson::StringBuffer buffer;
    rapidjson::PrettyWriter<rapidjson::StringBuffer> writer(buffer);
    doc.Accept(writer);
    return buffer.GetString();
}

bool ModuleScene::DeserializeScene(const std::string& json)
{
    rapidjson::Document doc;
    doc.Parse(json.c_str());
    if (doc.HasParseError() || !doc.IsObject() || !doc.HasMember("gameObjects") || !doc["gameObjects"].IsArray())
    {
        LOG("[Scene] Invalid scene data");
        return false;
    }

    ClearScene();

    std::unordered_map<uint64_t, GameObject*> loaded;
    for (const rapidjson::Value& obj : doc["gameObjects"].GetArray())
    {
        const char* name = (obj.HasMember("name") && obj["name"].IsString()) ? obj["name"].GetString() : "GameObject";
        GameObject* go = new GameObject(name);
        if (obj.HasMember("uid") && obj["uid"].IsUint64()) go->SetUID(obj["uid"].GetUint64());
        if (obj.HasMember("active")) go->SetActive(obj["active"].GetBool());

        if (obj.HasMember("components") && obj["components"].IsArray())
        {
            for (const rapidjson::Value& compObj : obj["components"].GetArray())
            {
                if (!compObj.HasMember("type") || !compObj["type"].IsInt()) continue;
                const ComponentType type = static_cast<ComponentType>(compObj["type"].GetInt());

                // The transform always exists, the rest are created on demand
                Component* comp = (type == ComponentType::TRANSFORM) ? go->GetTransform() : go->CreateComponent(type);
                if (!comp) continue;
                if (compObj.HasMember("active")) comp->SetActive(compObj["active"].GetBool());
                comp->Load(compObj);
            }
        }

        GameObject* parent = nullptr;
        if (obj.HasMember("parentUID") && obj["parentUID"].IsUint64())
        {
            auto it = loaded.find(obj["parentUID"].GetUint64());
            if (it != loaded.end()) parent = it->second;
        }
        AddGameObject(go, parent);
        loaded[go->GetUID()] = go;
    }

    LOG("[Scene] Loaded %zu GameObjects", loaded.size());
    return true;
}

bool ModuleScene::SaveScene(const std::string& path)
{
    std::filesystem::create_directories(std::filesystem::path(path).parent_path());
    std::ofstream file(path, std::ios::trunc);
    if (!file.is_open())
    {
        LOG("[Scene] Could not write scene file %s", path.c_str());
        return false;
    }
    file << SerializeScene();

    currentScenePath = path;
    modified = false;
    LOG("[Scene] Saved scene %s", path.c_str());
    return true;
}

bool ModuleScene::LoadScene(const std::string& path)
{
    std::ifstream file(path);
    if (!file.is_open())
    {
        LOG("[Scene] Could not open scene file %s", path.c_str());
        return false;
    }
    std::stringstream content;
    content << file.rdbuf();

    if (!DeserializeScene(content.str())) return false;

    currentScenePath = path;
    modified = false;
    LOG("[Scene] Opened scene %s", path.c_str());
    return true;
}

void ModuleScene::BeginPlay()
{
    playBackup = SerializeScene();
    modifiedBeforePlay = modified;
}

void ModuleScene::EndPlay()
{
    if (playBackup.empty()) return;

    const uint64_t selectedUID = selectedGameObject ? selectedGameObject->GetUID() : 0;

    // GameObjects created or destroyed while playing disappear with the reload
    DeserializeScene(playBackup);
    playBackup.clear();
    modified = modifiedBeforePlay;

    if (selectedUID != 0) selectedGameObject = FindGameObjectByUID(selectedUID);
}

GameObject* ModuleScene::FindGameObjectByUID(uint64_t uid) const
{
    std::vector<GameObject*> pending(gameObjects.begin(), gameObjects.end());
    while (!pending.empty())
    {
        GameObject* go = pending.back();
        pending.pop_back();
        if (go->GetUID() == uid) return go;
        pending.insert(pending.end(), go->GetChildren().begin(), go->GetChildren().end());
    }
    return nullptr;
}
