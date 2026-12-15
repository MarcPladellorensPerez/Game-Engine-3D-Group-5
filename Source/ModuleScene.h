#pragma once
#include "Module.h"
#include <string>
#include <vector>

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

    const std::vector<GameObject*>& GetGameObjects() const { return gameObjects; }
    GameObject* GetSelectedGameObject() const { return selectedGameObject; }
    void SetSelectedGameObject(GameObject* go) { selectedGameObject = go; }

private:
    std::vector<GameObject*> gameObjects;
    GameObject* selectedGameObject = nullptr;
};
