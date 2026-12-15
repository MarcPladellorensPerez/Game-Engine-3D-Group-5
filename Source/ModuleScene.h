#pragma once
#include "Module.h"
#include <string>
#include <vector>
#include <cstdint>

class GameObject;

class ModuleScene : public Module
{
public:
    ModuleScene();
    virtual ~ModuleScene();

    bool Init() override;
    UpdateStatus Update() override;
    bool CleanUp() override;

    GameObject* LoadModel(const std::string& path);
    void ApplyTextureToSelected(const std::string& texturePath);
    GameObject* CreatePrimitive(const std::string& type, GameObject* parent = nullptr);
    GameObject* CreateGameObject(const std::string& name = "GameObject", GameObject* parent = nullptr);

    int GetRootGameObjectIndex(const GameObject* go) const;
    void AddGameObject(GameObject* go, GameObject* parent = nullptr, int index = -1);
    void DetachGameObject(GameObject* go);
    void DeleteGameObject(GameObject* go);
    void ClearScene();
    bool IsDescendantOf(const GameObject* candidate, const GameObject* potentialAncestor) const;

    // Scene files are JSON with a flat list of GameObjects linked by parent UID
    void NewScene();
    bool SaveScene(const std::string& path);
    bool LoadScene(const std::string& path);
    std::string SerializeScene() const;
    bool DeserializeScene(const std::string& json);

    // Play mode: the scene is serialized in memory and restored on Stop
    void BeginPlay();
    void EndPlay();

    GameObject* FindGameObjectByUID(uint64_t uid) const;

    const std::string& GetCurrentScenePath() const { return currentScenePath; }
    bool HasUnsavedChanges() const { return modified; }
    void SetModified(bool value) { modified = value; }

    const std::vector<GameObject*>& GetGameObjects() const { return gameObjects; }
    GameObject* GetSelectedGameObject() const { return selectedGameObject; }
    void SetSelectedGameObject(GameObject* go) { selectedGameObject = go; }

private:
    std::vector<GameObject*> gameObjects;
    GameObject* selectedGameObject = nullptr;
    std::string currentScenePath;
    bool modified = false;

    std::string playBackup;
    bool modifiedBeforePlay = false;
};
