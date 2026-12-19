#pragma once
#include <string>
#include <vector>
#include <memory>
#include <glm/glm.hpp>
#include "Application.h"
#include "ModuleScene.h"
#include "GameObject.h"
#include "ComponentTransform.h"

class EditorCommand
{
public:
    virtual ~EditorCommand() = default;
    virtual void Execute() = 0;
    virtual void Undo() = 0;
    virtual void Redo() { Execute(); }
    virtual std::string GetName() const = 0;
};

class CreateGameObjectCommand : public EditorCommand
{
public:
    CreateGameObjectCommand(GameObject* go, GameObject* parent = nullptr, int index = -1)
        : gameObject(go), parent(parent), index(index), inScene(true)
    {
        if (go) name = go->GetName();
    }

    virtual ~CreateGameObjectCommand()
    {
        if (!inScene && gameObject != nullptr)
        {
            delete gameObject;
            gameObject = nullptr;
        }
    }

    void Execute() override
    {
        if (!inScene && gameObject != nullptr && App && App->scene)
        {
            gameObject->AcquireResourceReferences();
            App->scene->AddGameObject(gameObject, parent, index);
            inScene = true;
            App->scene->SetSelectedGameObject(gameObject);
        }
    }

    void Undo() override
    {
        if (inScene && gameObject != nullptr && App && App->scene)
        {
            App->scene->DetachGameObject(gameObject);
            gameObject->ReleaseResourceReferences();
            inScene = false;
        }
    }

    void Redo() override
    {
        Execute();
    }

    std::string GetName() const override
    {
        return "Create " + name;
    }

private:
    GameObject* gameObject = nullptr;
    GameObject* parent = nullptr;
    int index = -1;
    bool inScene = true;
    std::string name;
};

class DeleteGameObjectCommand : public EditorCommand
{
public:
    DeleteGameObjectCommand(GameObject* go)
        : gameObject(go), inScene(true)
    {
        if (go)
        {
            name = go->GetName();
            parent = go->GetParent();
            if (parent)
            {
                index = parent->GetChildIndex(go);
            }
            else if (App && App->scene)
            {
                index = App->scene->GetRootGameObjectIndex(go);
            }
        }
    }

    virtual ~DeleteGameObjectCommand()
    {
        if (!inScene && gameObject != nullptr)
        {
            delete gameObject;
            gameObject = nullptr;
        }
    }

    void Execute() override
    {
        if (inScene && gameObject != nullptr && App && App->scene)
        {
            App->scene->DetachGameObject(gameObject);
            gameObject->ReleaseResourceReferences();
            inScene = false;
        }
    }

    void Undo() override
    {
        if (!inScene && gameObject != nullptr && App && App->scene)
        {
            gameObject->AcquireResourceReferences();
            App->scene->AddGameObject(gameObject, parent, index);
            inScene = true;
            App->scene->SetSelectedGameObject(gameObject);
        }
    }

    void Redo() override
    {
        Execute();
    }

    std::string GetName() const override
    {
        return "Delete " + name;
    }

private:
    GameObject* gameObject = nullptr;
    GameObject* parent = nullptr;
    int index = -1;
    bool inScene = true;
    std::string name;
};

class TransformCommand : public EditorCommand
{
public:
    TransformCommand(GameObject* go,
                     const glm::vec3& oldPos, const glm::vec3& oldRot, const glm::vec3& oldScale,
                     const glm::vec3& newPos, const glm::vec3& newRot, const glm::vec3& newScale)
        : gameObject(go),
          oldPosition(oldPos), oldRotation(oldRot), oldScale(oldScale),
          newPosition(newPos), newRotation(newRot), newScale(newScale)
    {
        if (go) name = go->GetName();
    }

    virtual ~TransformCommand() = default;

    void Execute() override
    {
        if (gameObject && IsValidGameObject(gameObject))
        {
            ComponentTransform* transform = gameObject->GetComponent<ComponentTransform>();
            if (transform)
            {
                transform->position = newPosition;
                transform->rotation = newRotation;
                transform->scale = newScale;
                transform->MarkDirty();
            }
        }
    }

    void Undo() override
    {
        if (gameObject && IsValidGameObject(gameObject))
        {
            ComponentTransform* transform = gameObject->GetComponent<ComponentTransform>();
            if (transform)
            {
                transform->position = oldPosition;
                transform->rotation = oldRotation;
                transform->scale = oldScale;
                transform->MarkDirty();
            }
        }
    }

    void Redo() override
    {
        Execute();
    }

    std::string GetName() const override
    {
        return "Transform " + name;
    }

private:
    static bool IsValidGameObject(GameObject* go)
    {
        if (!go || !App || !App->scene) return false;
        auto search = [&](auto& self, GameObject* current) -> bool {
            if (current == go) return true;
            for (GameObject* child : current->GetChildren())
            {
                if (self(self, child)) return true;
            }
            return false;
        };
        for (GameObject* root : App->scene->GetGameObjects())
        {
            if (search(search, root)) return true;
        }
        return false;
    }

    GameObject* gameObject = nullptr;
    std::string name;
    glm::vec3 oldPosition, oldRotation, oldScale;
    glm::vec3 newPosition, newRotation, newScale;
};

class ReparentGameObjectCommand : public EditorCommand
{
public:
    ReparentGameObjectCommand(GameObject* go, GameObject* newParent)
        : gameObject(go), newParent(newParent)
    {
        if (!go || !App || !App->scene) return;
        name = go->GetName();
        oldParent = go->GetParent();
        oldIndex = oldParent ? oldParent->GetChildIndex(go) : App->scene->GetRootGameObjectIndex(go);

        ComponentTransform* transform = go->GetComponent<ComponentTransform>();
        if (transform)
        {
            oldPosition = transform->position;
            oldRotation = transform->rotation;
            oldScale = transform->scale;

            // Keep the world transform: new local = inverse(new parent global) * current global
            glm::mat4 parentGlobal(1.0f);
            if (newParent)
            {
                const ComponentTransform* parentTransform = newParent->GetComponent<ComponentTransform>();
                if (parentTransform) parentGlobal = parentTransform->GetGlobalMatrix();
            }
            newLocal = glm::inverse(parentGlobal) * transform->GetGlobalMatrix();
        }
    }

    void Execute() override
    {
        Move(newParent, -1);
        if (ComponentTransform* transform = gameObject->GetComponent<ComponentTransform>())
        {
            transform->SetFromLocalMatrix(newLocal);
        }
    }

    void Undo() override
    {
        Move(oldParent, oldIndex);
        if (ComponentTransform* transform = gameObject->GetComponent<ComponentTransform>())
        {
            transform->position = oldPosition;
            transform->rotation = oldRotation;
            transform->scale = oldScale;
        }
    }

    std::string GetName() const override
    {
        return "Reparent " + name;
    }

private:
    void Move(GameObject* parent, int index)
    {
        if (!gameObject || !App || !App->scene) return;
        GameObject* selected = App->scene->GetSelectedGameObject();
        App->scene->DetachGameObject(gameObject);
        App->scene->AddGameObject(gameObject, parent, index);
        App->scene->SetSelectedGameObject(selected);
    }

    GameObject* gameObject = nullptr;
    GameObject* oldParent = nullptr;
    GameObject* newParent = nullptr;
    int oldIndex = -1;
    std::string name;
    glm::vec3 oldPosition{0.0f}, oldRotation{0.0f}, oldScale{1.0f};
    glm::mat4 newLocal{1.0f};
};

class ReplaceSceneCommand : public EditorCommand
{
public:
    ReplaceSceneCommand(const std::vector<GameObject*>& oldObjects, GameObject* newObj)
        : oldObjects(oldObjects), newObject(newObj), replaced(true)
    {
    }

    virtual ~ReplaceSceneCommand()
    {
        if (replaced)
        {
            for (GameObject* go : oldObjects)
            {
                if (go) delete go;
            }
            oldObjects.clear();
        }
        else
        {
            if (newObject)
            {
                delete newObject;
                newObject = nullptr;
            }
        }
    }

    void Execute() override
    {
        if (!replaced && App && App->scene)
        {
            if (newObject)
            {
                newObject->AcquireResourceReferences();
                App->scene->AddGameObject(newObject, nullptr);
            }
            for (GameObject* go : oldObjects)
            {
                if (go)
                {
                    App->scene->DetachGameObject(go);
                    go->ReleaseResourceReferences();
                }
            }
            replaced = true;
            if (newObject) App->scene->SetSelectedGameObject(newObject);
        }
    }

    void Undo() override
    {
        if (replaced && App && App->scene)
        {
            if (newObject)
            {
                App->scene->DetachGameObject(newObject);
                newObject->ReleaseResourceReferences();
            }
            for (size_t i = 0; i < oldObjects.size(); ++i)
            {
                if (oldObjects[i])
                {
                    oldObjects[i]->AcquireResourceReferences();
                    App->scene->AddGameObject(oldObjects[i], nullptr, static_cast<int>(i));
                }
            }
            replaced = false;
        }
    }

    void Redo() override
    {
        Execute();
    }

    std::string GetName() const override
    {
        return newObject ? "Load " + newObject->GetName() : "Clear Scene";
    }

private:
    std::vector<GameObject*> oldObjects;
    GameObject* newObject = nullptr;
    bool replaced = true;
};


