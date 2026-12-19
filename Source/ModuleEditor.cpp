#include "ModuleEditor.h"
#include "Application.h"
#include "ModuleWindow.h"
#include "ModuleCamera.h"
#include "ModuleRender.h"
#include "ModuleScene.h"
#include "ModuleTime.h"
#include "Model.h"
#include "GameObject.h"
#include "ComponentTransform.h"
#include "ComponentMesh.h"
#include "ComponentTexture.h"
#include "ComponentCamera.h"
#include "EditorCommand.h"
#include "ModuleResources.h"
#include "TextureImporter.h"
#include "Metadata.h"
#include <rapidjson/rapidjson.h>
#include <SDL3/SDL.h>
#include <glad/glad.h>
#include <cfloat>
#include <imgui.h>
#include <imgui_internal.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_opengl3.h>
#include <ImGuizmo.h>
#include <cstdio>
#include <cstdarg>
#include <algorithm>
#include <filesystem>
#include <functional>
#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>
#elif defined(__linux__)
#include <sys/resource.h>
#endif

ModuleEditor::ModuleEditor() {}
ModuleEditor::~ModuleEditor() {}

bool ModuleEditor::Init()
{
    ClearLog();
    ClearHistory();
    LOG("Init ImGui Editor");

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO(); (void)io;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;

    ImGui::StyleColorsDark();
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 0.0f;
    style.WindowBorderSize = 1.0f;

    ImGui_ImplSDL3_InitForOpenGL(App->window->GetWindow(), App->renderer->GetContext());
    ImGui_ImplOpenGL3_Init("#version 460");

    return true;
}

UpdateStatus ModuleEditor::PreUpdate()
{
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplSDL3_NewFrame();

    if (App && App->camera && App->camera->IsNavigating())
    {
        ImGuiIO& io = ImGui::GetIO();
        io.MousePos = ImVec2(-FLT_MAX, -FLT_MAX);
    }

    ImGui::NewFrame();
    ImGuizmo::BeginFrame();
    return UPDATE_CONTINUE;
}

UpdateStatus ModuleEditor::Update()
{
    // Auto-relayout when the application window is resized
    ImGuiIO& io = ImGui::GetIO();
    float curW = io.DisplaySize.x;
    float curH = io.DisplaySize.y;
    if (curW > 0.0f && curH > 0.0f && (curW != lastDisplayW || curH != lastDisplayH))
    {
        needResetLayout = true;
        lastDisplayW = curW;
        lastDisplayH = curH;
    }

    HandleShortcuts();

    DrawMainMenuBar();

    if (showSceneWindow) DrawSceneWindow();
    if (showConfigWindow) DrawConfigurationWindow();
    if (showConsoleWindow) DrawConsoleWindow();
    if (showAssetsWindow) DrawAssetsWindow();
    if (showHierarchyWindow) DrawHierarchyWindow();
    if (showInspectorWindow) DrawInspectorWindow();
    if (showResourcesWindow) DrawResourcesWindow();
    if (showAboutWindow) DrawAboutWindow();

    DrawImportModelModal();
    DrawSceneFileModals();
    DrawDeleteAssetModal();

    ProcessPendingActions();

    if (needResetLayout)
    {
        needResetLayout = false;
    }

    // Keep track of FPS and MS
    float currentFps = ImGui::GetIO().Framerate;
    fpsLog.push_back(currentFps);
    if (fpsLog.size() > 100) fpsLog.erase(fpsLog.begin());

    float currentMs = currentFps > 0.0f ? (1000.0f / currentFps) : 0.0f;
    msLog.push_back(currentMs);
    if (msLog.size() > 100) msLog.erase(msLog.begin());

    return UPDATE_CONTINUE;
}

UpdateStatus ModuleEditor::PostUpdate()
{
    // Clear the default framebuffer before rendering ImGui UI.
    // The scene was rendered into the FBO; nothing should bleed into FB0.
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glClearColor(0.1f, 0.1f, 0.1f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    SDL_GL_SwapWindow(App->window->GetWindow());
    return UPDATE_CONTINUE;
}

bool ModuleEditor::CleanUp()
{
    LOG("CleanUp ImGui Editor");
    ClearHistory();
    if (clipboardGameObject)
    {
        delete clipboardGameObject;
        clipboardGameObject = nullptr;
    }
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    return true;
}

void ModuleEditor::AddLog(const char* fmt, ...)
{
    int old_size = logBuffer.size();
    va_list args;
    va_start(args, fmt);
    logBuffer.appendfv(fmt, args);
    va_end(args);
    for (int new_size = logBuffer.size(); old_size < new_size; old_size++)
    {
        if (logBuffer[old_size] == '\n')
            logLineOffsets.push_back(old_size + 1);
    }
}

void ModuleEditor::ClearLog()
{
    logBuffer.clear();
    logLineOffsets.clear();
    logLineOffsets.push_back(0);
}

void ModuleEditor::ExecuteCommand(EditorCommand* cmd, bool execute)
{
    if (!cmd) return;

    if (execute)
    {
        cmd->Execute();
    }

    redoStack.clear();
    undoStack.push_back(std::unique_ptr<EditorCommand>(cmd));
    if (App && App->scene) App->scene->SetModified(true);

    if (undoStack.size() > maxHistorySize)
    {
        undoStack.erase(undoStack.begin());
    }

    LOG("[History] %s", cmd->GetName().c_str());
}

bool ModuleEditor::Undo()
{
    if (undoStack.empty()) return false;

    auto cmd = std::move(undoStack.back());
    undoStack.pop_back();

    cmd->Undo();
    LOG("[Undo] %s", cmd->GetName().c_str());
    if (App && App->scene) App->scene->SetModified(true);

    redoStack.push_back(std::move(cmd));
    return true;
}

bool ModuleEditor::Redo()
{
    if (redoStack.empty()) return false;

    auto cmd = std::move(redoStack.back());
    redoStack.pop_back();

    cmd->Redo();
    LOG("[Redo] %s", cmd->GetName().c_str());
    if (App && App->scene) App->scene->SetModified(true);

    undoStack.push_back(std::move(cmd));
    return true;
}

bool ModuleEditor::CanUndo() const
{
    return !undoStack.empty();
}

bool ModuleEditor::CanRedo() const
{
    return !redoStack.empty();
}

std::string ModuleEditor::GetUndoCommandName() const
{
    if (!undoStack.empty()) return undoStack.back()->GetName();
    return "";
}

std::string ModuleEditor::GetRedoCommandName() const
{
    if (!redoStack.empty()) return redoStack.back()->GetName();
    return "";
}

void ModuleEditor::ClearHistory()
{
    undoStack.clear();
    redoStack.clear();
}

void ModuleEditor::HandleShortcuts()
{
    ImGuiIO& io = ImGui::GetIO();
    if (io.WantTextInput) return;

    bool ctrl = io.KeyCtrl;
    bool shift = io.KeyShift;

    // Undo: Ctrl + Z
    if (ctrl && !shift && ImGui::IsKeyPressed(ImGuiKey_Z, false))
    {
        Undo();
    }
    // Redo: Ctrl + Y or Ctrl + Shift + Z
    else if ((ctrl && ImGui::IsKeyPressed(ImGuiKey_Y, false)) ||
             (ctrl && shift && ImGui::IsKeyPressed(ImGuiKey_Z, false)))
    {
        Redo();
    }
    // Duplicate: Ctrl + D
    else if (ctrl && ImGui::IsKeyPressed(ImGuiKey_D, false))
    {
        DuplicateSelectedGameObject();
    }
    // Copy: Ctrl + C
    else if (ctrl && ImGui::IsKeyPressed(ImGuiKey_C, false))
    {
        CopySelectedGameObject();
    }
    // Paste: Ctrl + V
    else if (ctrl && ImGui::IsKeyPressed(ImGuiKey_V, false))
    {
        PasteGameObject();
    }
    // Cut: Ctrl + X
    else if (ctrl && ImGui::IsKeyPressed(ImGuiKey_X, false))
    {
        CutSelectedGameObject();
    }
    // New Scene: Ctrl + N
    else if (ctrl && ImGui::IsKeyPressed(ImGuiKey_N, false))
    {
        RequestSceneFileAction(SceneFileAction::NewScene);
    }
    // Play / Stop: Ctrl + P
    else if (ctrl && ImGui::IsKeyPressed(ImGuiKey_P, false))
    {
        if (App && App->time && App->time->IsPlaying()) StopPlay();
        else StartPlay();
    }
    // Save Scene: Ctrl + S
    else if (ctrl && ImGui::IsKeyPressed(ImGuiKey_S, false))
    {
        SaveCurrentScene();
    }
    // Delete: Delete key (asset if the Assets window has focus, GameObject otherwise)
    else if (ImGui::IsKeyPressed(ImGuiKey_Delete, false))
    {
        if (isAssetsWindowFocused && !selectedAssetPath.empty())
        {
            pendingDeleteAssetPath = selectedAssetPath;
            openDeleteAssetPopup = true;
        }
        else
        {
            DeleteSelectedGameObject();
        }
    }
    // Reset Window Layout: Ctrl + Shift + R
    else if (ctrl && shift && ImGui::IsKeyPressed(ImGuiKey_R, false))
    {
        ResetWindowLayout();
    }

    // Gizmo modes (W/E/R) when not navigating with camera
    const bool navigating = (App && App->camera && App->camera->IsNavigating());
    if (!ctrl && !shift && !io.MouseDown[1] && !navigating)
    {
        if (ImGui::IsKeyPressed(ImGuiKey_W, false)) gizmoOperation = ImGuizmo::TRANSLATE;
        else if (ImGui::IsKeyPressed(ImGuiKey_E, false)) gizmoOperation = ImGuizmo::ROTATE;
        else if (ImGui::IsKeyPressed(ImGuiKey_R, false)) gizmoOperation = ImGuizmo::SCALE;
    }
}

void ModuleEditor::PromptLoadModel(const std::string& path)
{
    if (path.empty()) return;

    if (dragDropAction == DragDropAction::Replace)
    {
        ClearSceneAndLoadModel(path);
    }
    else if (dragDropAction == DragDropAction::Add || !App || !App->scene || App->scene->GetGameObjects().empty())
    {
        LoadModelDirect(path);
    }
    else
    {
        pendingDroppedModelPath = path;
        showImportModelModal = true;
    }
}

void ModuleEditor::LoadModelDirect(const std::string& path)
{
    if (!App || !App->scene) return;

    GameObject* go = App->scene->LoadModel(path);
    if (go)
    {
        ExecuteCommand(new CreateGameObjectCommand(go, nullptr), false);
        App->scene->SetSelectedGameObject(go);
        if (App->camera)
        {
            App->camera->FocusOnModel();
        }
        LOG("[Scene] Added 3D Model '%s' to scene", go->GetName().c_str());
    }
}

void ModuleEditor::ClearSceneAndLoadModel(const std::string& path)
{
    if (!App || !App->scene) return;

    std::vector<GameObject*> oldObjects = App->scene->GetGameObjects();
    for (GameObject* go : oldObjects)
    {
        App->scene->DetachGameObject(go);
        if (go) go->ReleaseResourceReferences();
    }

    GameObject* newObj = App->scene->LoadModel(path);
    ExecuteCommand(new ReplaceSceneCommand(oldObjects, newObj), false);
    if (newObj)
    {
        App->scene->SetSelectedGameObject(newObj);
        if (App->camera)
        {
            App->camera->FocusOnModel();
        }
        LOG("[Scene] Replaced scene with model '%s'", newObj->GetName().c_str());
    }
}

void ModuleEditor::ClearScene()
{
    if (!App || !App->scene || App->scene->GetGameObjects().empty()) return;

    std::vector<GameObject*> oldObjects = App->scene->GetGameObjects();
    for (GameObject* go : oldObjects)
    {
        App->scene->DetachGameObject(go);
        if (go) go->ReleaseResourceReferences();
    }
    ExecuteCommand(new ReplaceSceneCommand(oldObjects, nullptr), false);
    App->scene->SetSelectedGameObject(nullptr);
    LOG("[Scene] Cleared scene");
}

void ModuleEditor::RequestSceneFileAction(SceneFileAction action, const std::string& path)
{
    if (!App || !App->scene) return;

    if (action != SceneFileAction::Quit && App->time && App->time->IsPlaying())
    {
        LOG("[Scene] Stop the game before changing the scene");
        return;
    }

    if (App->scene->HasUnsavedChanges())
    {
        pendingSceneFileAction = action;
        pendingScenePath = path;
        openUnsavedChangesPopup = true;
        return;
    }
    RunSceneFileAction(action, path);
}

void ModuleEditor::RunSceneFileAction(SceneFileAction action, const std::string& path)
{
    if (!App || !App->scene) return;

    switch (action)
    {
    case SceneFileAction::NewScene:
        // Commands keep pointers to the old GameObjects, so the history goes first
        ClearHistory();
        App->scene->NewScene();
        break;
    case SceneFileAction::OpenScene:
        ClearHistory();
        App->scene->LoadScene(path);
        break;
    case SceneFileAction::Quit:
    {
        quitConfirmed = true;
        SDL_Event quitEvent;
        quitEvent.type = SDL_EVENT_QUIT;
        SDL_PushEvent(&quitEvent);
        break;
    }
    case SceneFileAction::None:
        break;
    }
}

void ModuleEditor::SaveCurrentScene()
{
    if (!App || !App->scene) return;

    if (App->time && App->time->IsPlaying())
    {
        LOG("[Scene] Stop the game before saving the scene");
        return;
    }

    if (App->scene->GetCurrentScenePath().empty())
    {
        pendingSceneFileAction = SceneFileAction::None;
        openSaveAsPopup = true;
        return;
    }
    App->scene->SaveScene(App->scene->GetCurrentScenePath());
}

bool ModuleEditor::RequestQuit()
{
    // Quitting while playing goes back to the edited scene first
    if (App && App->time && App->time->IsPlaying()) StopPlay();

    if (quitConfirmed || !App || !App->scene || !App->scene->HasUnsavedChanges()) return true;

    RequestSceneFileAction(SceneFileAction::Quit);
    return false;
}

void ModuleEditor::DrawSceneFileModals()
{
    const ImVec2 center = ImGui::GetMainViewport()->GetCenter();
    const std::string scenesDir = "assets/Scenes";

    if (openUnsavedChangesPopup)
    {
        ImGui::OpenPopup("Unsaved Changes##Scene");
        openUnsavedChangesPopup = false;
    }
    if (openSaveAsPopup)
    {
        ImGui::OpenPopup("Save Scene As##Scene");
        openSaveAsPopup = false;
    }
    if (openOpenScenePopup)
    {
        ImGui::OpenPopup("Open Scene##Scene");
        openOpenScenePopup = false;
    }

    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (ImGui::BeginPopupModal("Unsaved Changes##Scene", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::Text("The current scene has unsaved changes.");
        ImGui::Text("Do you want to save them before continuing?");
        ImGui::Spacing();

        if (ImGui::Button("Save", ImVec2(100, 0)))
        {
            ImGui::CloseCurrentPopup();
            if (App->scene->GetCurrentScenePath().empty())
            {
                // The pending action runs once the scene has a name
                openSaveAsPopup = true;
            }
            else if (App->scene->SaveScene(App->scene->GetCurrentScenePath()))
            {
                RunSceneFileAction(pendingSceneFileAction, pendingScenePath);
                pendingSceneFileAction = SceneFileAction::None;
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Don't Save", ImVec2(100, 0)))
        {
            ImGui::CloseCurrentPopup();
            RunSceneFileAction(pendingSceneFileAction, pendingScenePath);
            pendingSceneFileAction = SceneFileAction::None;
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(100, 0)))
        {
            ImGui::CloseCurrentPopup();
            pendingSceneFileAction = SceneFileAction::None;
        }
        ImGui::EndPopup();
    }

    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (ImGui::BeginPopupModal("Save Scene As##Scene", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::Text("Scenes are saved in %s/", scenesDir.c_str());
        ImGui::InputText("Name", saveAsName, sizeof(saveAsName));
        const std::string targetPath = scenesDir + "/" + saveAsName + ".scene";
        const bool validName = saveAsName[0] != '\0';
        if (validName && std::filesystem::exists(targetPath))
        {
            ImGui::TextColored(ImVec4(1.0f, 0.7f, 0.2f, 1.0f), "A scene with this name already exists and will be overwritten");
        }

        ImGui::BeginDisabled(!validName);
        if (ImGui::Button("Save", ImVec2(100, 0)))
        {
            ImGui::CloseCurrentPopup();
            if (App->scene->SaveScene(targetPath))
            {
                assetsDirty = true;
                RunSceneFileAction(pendingSceneFileAction, pendingScenePath);
            }
            pendingSceneFileAction = SceneFileAction::None;
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(100, 0)))
        {
            ImGui::CloseCurrentPopup();
            pendingSceneFileAction = SceneFileAction::None;
        }
        ImGui::EndPopup();
    }

    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (ImGui::BeginPopupModal("Open Scene##Scene", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        std::vector<std::string> scenes;
        if (std::filesystem::exists(scenesDir))
        {
            for (const auto& entry : std::filesystem::directory_iterator(scenesDir))
            {
                if (entry.is_regular_file() && entry.path().extension() == ".scene")
                {
                    scenes.push_back(entry.path().generic_string());
                }
            }
        }

        if (scenes.empty())
        {
            ImGui::TextDisabled("No scenes found in %s/", scenesDir.c_str());
        }
        for (const std::string& scene : scenes)
        {
            if (ImGui::Selectable(std::filesystem::path(scene).stem().string().c_str(), false, 0, ImVec2(260, 0)))
            {
                ImGui::CloseCurrentPopup();
                RequestSceneFileAction(SceneFileAction::OpenScene, scene);
            }
        }

        ImGui::Spacing();
        if (ImGui::Button("Cancel", ImVec2(100, 0)))
        {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

void ModuleEditor::StartPlay()
{
    if (!App || !App->time || !App->scene || App->time->IsPlaying()) return;

    App->scene->BeginPlay();
    App->time->Play();
}

void ModuleEditor::StopPlay()
{
    if (!App || !App->time || !App->scene || !App->time->IsPlaying()) return;

    App->time->Stop();
    // Commands point to GameObjects that are about to be replaced
    ClearHistory();
    App->scene->EndPlay();
}

void ModuleEditor::DrawPlayToolbar()
{
    if (!App || !App->time) return;
    ModuleTime* time = App->time;

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(6.0f, 4.0f));
    ImGui::BeginChild("PlayToolbar", ImVec2(0.0f, ImGui::GetFrameHeight() + 8.0f), ImGuiChildFlags_AlwaysUseWindowPadding);

    const bool playing = time->IsPlaying();
    const float buttonW = 60.0f;
    ImGui::SetCursorPosX((std::max)(6.0f, (ImGui::GetWindowWidth() - buttonW * 3.0f) * 0.5f - 120.0f));

    if (ImGui::Button(playing ? "Stop" : "Play", ImVec2(buttonW, 0.0f)))
    {
        if (playing) StopPlay();
        else StartPlay();
    }
    ImGui::SameLine();

    ImGui::BeginDisabled(!playing);
    if (ImGui::Button(time->IsPaused() ? "Resume" : "Pause", ImVec2(buttonW, 0.0f)))
    {
        if (time->IsPaused()) time->Resume();
        else time->Pause();
    }
    ImGui::SameLine();
    if (ImGui::Button("Step", ImVec2(buttonW, 0.0f)))
    {
        time->Step();
    }
    ImGui::EndDisabled();

    ImGui::SameLine();
    float scale = time->GetTimeScale();
    ImGui::SetNextItemWidth(120.0f);
    if (ImGui::SliderFloat("Speed", &scale, ModuleTime::MinTimeScale, ModuleTime::MaxTimeScale, "%.2fx"))
    {
        time->SetTimeScale(scale);
    }

    ImGui::SameLine();
    ImGui::Text("Game time: %.2f s", time->GetTime());

    ImGui::EndChild();
    ImGui::PopStyleVar();
}

void ModuleEditor::DrawImportModelModal()
{
    if (showImportModelModal)
    {
        ImGui::OpenPopup("Import 3D Model##Modal");
    }

    ImVec2 center = ImGui::GetMainViewport()->GetCenter();
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));

    if (ImGui::BeginPopupModal("Import 3D Model##Modal", &showImportModelModal, ImGuiWindowFlags_AlwaysAutoResize))
    {
        size_t lastSlash = pendingDroppedModelPath.find_last_of("/\\");
        std::string filename = (lastSlash != std::string::npos) ? pendingDroppedModelPath.substr(lastSlash + 1) : pendingDroppedModelPath;

        ImGui::Text("Model: %s", filename.c_str());
        ImGui::Separator();
        ImGui::Spacing();
        ImGui::Text("A 3D model was dragged into the engine.\nHow would you like to load it into the scene?\n\n");

        if (ImGui::Button("Replace Scene (Delete Previous)", ImVec2(240, 0)))
        {
            ClearSceneAndLoadModel(pendingDroppedModelPath);
            pendingDroppedModelPath.clear();
            showImportModelModal = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Add as New Object", ImVec2(160, 0)))
        {
            LoadModelDirect(pendingDroppedModelPath);
            pendingDroppedModelPath.clear();
            showImportModelModal = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(90, 0)))
        {
            pendingDroppedModelPath.clear();
            showImportModelModal = false;
            ImGui::CloseCurrentPopup();
        }

        ImGui::Spacing();
        ImGui::Separator();
        int currentAction = static_cast<int>(dragDropAction);
        const char* actions[] = { "Ask each time", "Always replace scene", "Always add to scene" };
        if (ImGui::Combo("On Drag & Drop", &currentAction, actions, IM_ARRAYSIZE(actions)))
        {
            dragDropAction = static_cast<DragDropAction>(currentAction);
        }

        ImGui::EndPopup();
    }
}

void ModuleEditor::DeleteSelectedGameObject()
{
    GameObject* selected = (App && App->scene) ? App->scene->GetSelectedGameObject() : nullptr;
    if (!selected) return;

    pendingDeleteTarget = selected;
}

void ModuleEditor::DuplicateSelectedGameObject()
{
    GameObject* selected = (App && App->scene) ? App->scene->GetSelectedGameObject() : nullptr;
    if (!selected) return;

    pendingDuplicateTarget = selected;
}

void ModuleEditor::CopySelectedGameObject()
{
    GameObject* selected = (App && App->scene) ? App->scene->GetSelectedGameObject() : nullptr;
    if (!selected) return;

    if (clipboardGameObject)
    {
        delete clipboardGameObject;
        clipboardGameObject = nullptr;
    }

    clipboardGameObject = selected->Clone(nullptr, false, false);
    LOG("[Clipboard] Copied '%s'", selected->GetName().c_str());
}

void ModuleEditor::PasteGameObject()
{
    if (!clipboardGameObject) return;

    pendingPaste = true;
    pendingPasteTarget = (App && App->scene) ? App->scene->GetSelectedGameObject() : nullptr;
}

void ModuleEditor::CutSelectedGameObject()
{
    CopySelectedGameObject();
    DeleteSelectedGameObject();
}

GameObject* ModuleEditor::CreatePrimitive(const std::string& type, GameObject* parent)
{
    if (!App || !App->scene) return nullptr;
    GameObject* go = App->scene->CreatePrimitive(type, parent);
    if (go)
    {
        ExecuteCommand(new CreateGameObjectCommand(go, parent), false);
    }
    return go;
}

GameObject* ModuleEditor::CreateEmptyGameObject(GameObject* parent)
{
    if (!App || !App->scene) return nullptr;
    std::string name = "GameObject " + std::to_string(App->scene->GetGameObjects().size() + 1);
    GameObject* go = App->scene->CreateGameObject(name, parent);
    if (go)
    {
        ExecuteCommand(new CreateGameObjectCommand(go, parent), false);
    }
    return go;
}

GameObject* ModuleEditor::CreateCameraGameObject(GameObject* parent)
{
    if (!App || !App->scene) return nullptr;
    std::string name = "Camera " + std::to_string(App->scene->GetGameObjects().size() + 1);
    GameObject* go = App->scene->CreateGameObject(name, parent);
    if (go)
    {
        ComponentCamera* cam = static_cast<ComponentCamera*>(go->CreateComponent(ComponentType::CAMERA));
        if (cam && App->camera)
        {
            cam->SetAspectRatio(App->camera->GetAspectRatio());
        }
        ExecuteCommand(new CreateGameObjectCommand(go, parent), false);
    }
    return go;
}

void ModuleEditor::ProcessPendingActions()
{
    if (pendingDeleteTarget)
    {
        ExecuteCommand(new DeleteGameObjectCommand(pendingDeleteTarget));
        pendingDeleteTarget = nullptr;
    }

    if (pendingDuplicateTarget)
    {
        GameObject* parent = pendingDuplicateTarget->GetParent();
        GameObject* clone = pendingDuplicateTarget->Clone(parent, true);
        ComponentTransform* cloneTrans = clone->GetComponent<ComponentTransform>();
        if (cloneTrans)
        {
            cloneTrans->position += glm::vec3(1.0f, 0.0f, 1.0f);
        }
        if (!parent && App && App->scene)
        {
            App->scene->AddGameObject(clone, nullptr);
        }
        ExecuteCommand(new CreateGameObjectCommand(clone, parent), false);
        if (App && App->scene)
        {
            App->scene->SetSelectedGameObject(clone);
        }
        LOG("[Hierarchy] Duplicated GameObject '%s'", clone->GetName().c_str());
        pendingDuplicateTarget = nullptr;
    }

    if (pendingPaste)
    {
        if (clipboardGameObject)
        {
            GameObject* targetParent = pendingPasteTarget ? pendingPasteTarget->GetParent() : nullptr;
            GameObject* clone = clipboardGameObject->Clone(targetParent, true);
            ComponentTransform* cloneTrans = clone->GetComponent<ComponentTransform>();
            if (cloneTrans)
            {
                cloneTrans->position += glm::vec3(1.0f, 0.0f, 1.0f);
            }
            if (!targetParent && App && App->scene)
            {
                App->scene->AddGameObject(clone, nullptr);
            }
            ExecuteCommand(new CreateGameObjectCommand(clone, targetParent), false);
            if (App && App->scene)
            {
                App->scene->SetSelectedGameObject(clone);
            }
            LOG("[Hierarchy] Pasted GameObject '%s'", clone->GetName().c_str());
        }
        pendingPaste = false;
        pendingPasteTarget = nullptr;
    }

    if (pendingReparentObject)
    {
        ExecuteCommand(new ReparentGameObjectCommand(pendingReparentObject, pendingReparentParent));
        LOG("[Hierarchy] '%s' moved to '%s'", pendingReparentObject->GetName().c_str(),
            pendingReparentParent ? pendingReparentParent->GetName().c_str() : "Scene root");
        pendingReparentObject = nullptr;
        pendingReparentParent = nullptr;
    }
}

void ModuleEditor::RequestReparent(GameObject* go, GameObject* newParent)
{
    if (!go || go == newParent || go->GetParent() == newParent) return;

    // A GameObject cannot become a child of one of its own descendants
    if (newParent && App && App->scene && App->scene->IsDescendantOf(newParent, go))
    {
        LOG("[Hierarchy] Cannot move '%s' inside one of its children", go->GetName().c_str());
        return;
    }

    pendingReparentObject = go;
    pendingReparentParent = newParent;
}

static void DrawAssetsModelsMenu(ModuleEditor* editor)
{
    namespace fs = std::filesystem;
    std::vector<fs::path> modelPaths;

    std::error_code ec;
    if (fs::exists("assets", ec) && fs::is_directory("assets", ec))
    {
        for (const auto& entry : fs::directory_iterator("assets", ec))
        {
            if (entry.is_regular_file(ec))
            {
                std::string ext = entry.path().extension().string();
                std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
                if (ext == ".fbx" || ext == ".obj" || ext == ".dae" || ext == ".gltf" || ext == ".glb")
                {
                    modelPaths.push_back(entry.path());
                }
            }
        }
    }

    std::sort(modelPaths.begin(), modelPaths.end(), [](const fs::path& a, const fs::path& b) {
        return a.filename().string() < b.filename().string();
    });

    if (modelPaths.empty())
    {
        ImGui::TextDisabled("No 3D models in assets/");
    }
    else
    {
        for (const auto& p : modelPaths)
        {
            std::string label = p.stem().string();
            std::string fullPath = p.string();
            if (ImGui::MenuItem(label.c_str()))
            {
                editor->PromptLoadModel(fullPath);
            }
        }
    }
}

void ModuleEditor::DrawMainMenuBar()
{
    if (ImGui::BeginMainMenuBar())
    {
        if (ImGui::BeginMenu("File"))
        {
            if (ImGui::MenuItem("New Scene", "Ctrl+N"))
            {
                RequestSceneFileAction(SceneFileAction::NewScene);
            }
            if (ImGui::MenuItem("Open Scene..."))
            {
                openOpenScenePopup = true;
            }
            if (ImGui::MenuItem("Save Scene", "Ctrl+S"))
            {
                SaveCurrentScene();
            }
            if (ImGui::MenuItem("Save Scene As...", nullptr, false, !(App && App->time && App->time->IsPlaying())))
            {
                pendingSceneFileAction = SceneFileAction::None;
                openSaveAsPopup = true;
            }
            ImGui::Separator();
            if (ImGui::BeginMenu("Load 3D Model"))
            {
                DrawAssetsModelsMenu(this);
                ImGui::EndMenu();
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Exit", "Alt+F4"))
            {
                SDL_Event quit_event;
                quit_event.type = SDL_EVENT_QUIT;
                SDL_PushEvent(&quit_event);
            }
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Edit"))
        {
            std::string undoLabel = "Undo";
            if (CanUndo()) undoLabel += " (" + GetUndoCommandName() + ")";
            if (ImGui::MenuItem(undoLabel.c_str(), "Ctrl+Z", false, CanUndo()))
            {
                Undo();
            }

            std::string redoLabel = "Redo";
            if (CanRedo()) redoLabel += " (" + GetRedoCommandName() + ")";
            if (ImGui::MenuItem(redoLabel.c_str(), "Ctrl+Y", false, CanRedo()))
            {
                Redo();
            }

            ImGui::Separator();

            GameObject* sel = (App && App->scene) ? App->scene->GetSelectedGameObject() : nullptr;
            bool hasSel = (sel != nullptr);

            if (ImGui::MenuItem("Cut", "Ctrl+X", false, hasSel))
            {
                CutSelectedGameObject();
            }
            if (ImGui::MenuItem("Copy", "Ctrl+C", false, hasSel))
            {
                CopySelectedGameObject();
            }
            if (ImGui::MenuItem("Paste", "Ctrl+V", false, clipboardGameObject != nullptr))
            {
                PasteGameObject();
            }
            if (ImGui::MenuItem("Duplicate", "Ctrl+D", false, hasSel))
            {
                DuplicateSelectedGameObject();
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Delete", "Delete", false, hasSel))
            {
                DeleteSelectedGameObject();
            }

            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Create"))
        {
            if (ImGui::MenuItem("Cube")) CreatePrimitive("Cube");
            if (ImGui::MenuItem("Plane / Quad")) CreatePrimitive("Plane");
            if (ImGui::MenuItem("Sphere")) CreatePrimitive("Sphere");
            if (ImGui::MenuItem("Cylinder")) CreatePrimitive("Cylinder");
            if (ImGui::MenuItem("Pyramid")) CreatePrimitive("Pyramid");
            if (ImGui::MenuItem("Triangle")) CreatePrimitive("Triangle");
            ImGui::Separator();
            if (ImGui::BeginMenu("3D Models"))
            {
                DrawAssetsModelsMenu(this);
                ImGui::EndMenu();
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Empty GameObject")) CreateEmptyGameObject();
            if (ImGui::MenuItem("Camera")) CreateCameraGameObject();
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("View"))
        {
            ImGui::MenuItem("Scene Viewport", NULL, &showSceneWindow);
            if (App && App->renderer)
            {
                ImGui::MenuItem("3D Grid", NULL, &App->renderer->showGrid);
                ImGui::MenuItem("Checker Texture (Global)", NULL, &App->renderer->showCheckerTexture);
                ImGui::Separator();
            }
            ImGui::MenuItem("Configuration", NULL, &showConfigWindow);
            ImGui::MenuItem("Console", NULL, &showConsoleWindow);
            ImGui::MenuItem("Hierarchy", NULL, &showHierarchyWindow);
            ImGui::MenuItem("Inspector", NULL, &showInspectorWindow);
            ImGui::MenuItem("Assets", NULL, &showAssetsWindow);
            ImGui::MenuItem("Resources & References", NULL, &showResourcesWindow);
            ImGui::Separator();
            if (ImGui::MenuItem("Reset Window Layout", "Ctrl+Shift+R"))
            {
                ResetWindowLayout();
            }
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Help"))
        {
            if (ImGui::MenuItem("Documentation"))
            {
                SDL_OpenURL("https://github.com/MarcPladellorensPerez/Game-Engine-3D-Group-5/blob/main/README.md");
            }
            if (ImGui::MenuItem("Report a bug"))
            {
                SDL_OpenURL("https://github.com/MarcPladellorensPerez/Game-Engine-3D-Group-5/issues");
            }
            if (ImGui::MenuItem("Download latest"))
            {
                SDL_OpenURL("https://github.com/MarcPladellorensPerez/Game-Engine-3D-Group-5/releases");
            }
            ImGui::Separator();
            ImGui::MenuItem("About", NULL, &showAboutWindow);
            ImGui::EndMenu();
        }
        ImGui::EndMainMenuBar();
    }
}

static void GetEditorLayout(float& leftW, float& rightW, float& topH, float& posY, float& bottomH,
                            float& consoleX, float& consoleW, float& consoleH,
                            float& menuH, float& margin, float& displayW, float& displayH)
{
    ImGuiIO& io = ImGui::GetIO();
    displayW = io.DisplaySize.x > 0.0f ? io.DisplaySize.x : 1280.0f;
    displayH = io.DisplaySize.y > 0.0f ? io.DisplaySize.y : 720.0f;
    menuH = ImGui::GetFrameHeight();
    if (menuH < 18.0f) menuH = 22.0f;
    margin = 0.0f; // No gap between panels

    leftW = (displayW >= 1400.0f) ? 230.0f : ((displayW >= 1000.0f) ? 210.0f : (std::max)(170.0f, displayW * 0.18f));
    rightW = (displayW >= 1400.0f) ? 310.0f : ((displayW >= 1000.0f) ? 280.0f : (std::max)(200.0f, displayW * 0.24f));

    // Bottom area: Assets window on the left, console on the right
    consoleH = std::clamp(displayH * 0.25f, 160.0f, 220.0f);
    consoleX = (std::max)(300.0f, displayW * 0.55f);
    consoleW = displayW - consoleX;

    // Left panels (Hierarchy + Configuration) fill height above the console
    float usableH = displayH - menuH - consoleH;
    topH = usableH * 0.40f;
    posY = menuH + topH;
    bottomH = usableH - topH;
}

void ModuleEditor::DrawSceneWindow()
{
    float leftW, rightW, topH, posY, bottomH, consoleX, consoleW, consoleH, menuH, margin, displayW, displayH;
    GetEditorLayout(leftW, rightW, topH, posY, bottomH, consoleX, consoleW, consoleH, menuH, margin, displayW, displayH);

    float sceneX = leftW;
    float sceneY = menuH;
    float sceneW = (std::max)(100.0f, displayW - leftW - rightW);
    float sceneH = (std::max)(100.0f, displayH - menuH - consoleH);

    ImGuiCond cond = needResetLayout ? ImGuiCond_Always : ImGuiCond_FirstUseEver;
    ImGui::SetNextWindowPos(ImVec2(sceneX, sceneY), cond);
    ImGui::SetNextWindowSize(ImVec2(sceneW, sceneH), cond);
    ImGui::SetNextWindowCollapsed(false, cond);

    ImGuiWindowFlags sceneFlags = ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
    if (wasUsingGizmo || ImGuizmo::IsUsing() || ImGuizmo::IsOver())
    {
        sceneFlags |= ImGuiWindowFlags_NoMove;
    }

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    if (!ImGui::Begin("Scene", &showSceneWindow, sceneFlags))
    {
        isSceneWindowHovered = false;
        isSceneWindowFocused = false;
        ImGui::End();
        ImGui::PopStyleVar();
        return;
    }

    isSceneWindowHovered = ImGui::IsWindowHovered();
    isSceneWindowFocused = ImGui::IsWindowFocused();

    DrawPlayToolbar();

    ImVec2 viewSize = ImGui::GetContentRegionAvail();
    if (viewSize.x > 1.0f && viewSize.y > 1.0f)
    {
        int w = static_cast<int>(viewSize.x);
        int h = static_cast<int>(viewSize.y);
        if (App && App->renderer)
        {
            if (w != App->renderer->GetSceneWidth() || h != App->renderer->GetSceneHeight())
            {
                App->renderer->CreateSceneFBO(w, h);
            }
            if (App->camera)
            {
                App->camera->SetAspectRatio(viewSize.x / viewSize.y);
            }
            ImTextureID texID = (ImTextureID)(intptr_t)App->renderer->GetSceneTextureID();
            ImGui::Image(texID, viewSize, ImVec2(0, 1), ImVec2(1, 0));

            ImVec2 imageMin = ImGui::GetItemRectMin();
            ImVec2 imageMax = ImGui::GetItemRectMax();
            ImGuiIO& io = ImGui::GetIO();
            bool imageHovered = ImGui::IsItemHovered();
            float imgW = imageMax.x - imageMin.x;
            float imgH = imageMax.y - imageMin.y;

            // Assets dragged from the Assets window (must immediately follow ImGui::Image)
            if (ImGui::BeginDragDropTarget())
            {
                if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("ASSET_PATH"))
                {
                    const std::string path = static_cast<const char*>(payload->Data);
                    const AssetType type = MetaManager::DetectAssetType(path);
                    if (type == AssetType::TEXTURE) App->scene->ApplyTextureToSelected(path);
                    else OpenAsset(path, type);
                }
                ImGui::EndDragDropTarget();
            }

            // Coloured frame so it is clear the game is running
            if (App->time && App->time->IsPlaying())
            {
                const ImU32 color = App->time->IsPaused() ? IM_COL32(230, 180, 40, 255) : IM_COL32(60, 160, 255, 255);
                ImGui::GetWindowDrawList()->AddRect(imageMin, imageMax, color, 0.0f, 0, 3.0f);
            }

            // Gizmo manipulation on selected GameObject
            GameObject* selected = (App && App->scene) ? App->scene->GetSelectedGameObject() : nullptr;
            ComponentTransform* selectedTrans = selected ? selected->GetComponent<ComponentTransform>() : nullptr;
            if (selected && selectedTrans && App->camera && imgW > 1.0f && imgH > 1.0f)
            {
                ImGuizmo::SetOrthographic(false);
                ImGuizmo::SetDrawlist();
                ImGuizmo::SetRect(imageMin.x, imageMin.y, imgW, imgH);

                glm::mat4 view = App->camera->GetViewMatrix();
                glm::mat4 projection = App->camera->GetProjectionMatrix();
                glm::mat4 worldMatrix = selectedTrans->GetGlobalMatrix();

                ImGuizmo::OPERATION op = static_cast<ImGuizmo::OPERATION>(gizmoOperation);
                ImGuizmo::MODE mode = (op == ImGuizmo::SCALE)
                    ? ImGuizmo::LOCAL
                    : (gizmoWorldMode ? ImGuizmo::WORLD : ImGuizmo::LOCAL);

                ImGuizmo::Manipulate(&view[0][0], &projection[0][0], op, mode, &worldMatrix[0][0]);

                bool usingNow = ImGuizmo::IsUsing();
                if (usingNow || ImGuizmo::IsOver())
                {
                    ImGui::SetNextFrameWantCaptureMouse(true);
                }
                if (!wasUsingGizmo && usingNow)
                {
                    gizmoTargetGO = selected;
                    gizmoStartPos = selectedTrans->position;
                    gizmoStartRot = selectedTrans->rotation;
                    gizmoStartScale = selectedTrans->scale;
                }

                if (usingNow)
                {
                    glm::mat4 localMatrix = worldMatrix;
                    if (selected->GetParent())
                    {
                        if (const ComponentTransform* parentTrans = selected->GetParent()->GetComponent<ComponentTransform>())
                        {
                            localMatrix = glm::inverse(parentTrans->GetGlobalMatrix()) * worldMatrix;
                        }
                    }
                    selectedTrans->SetFromLocalMatrix(localMatrix);
                }

                if (wasUsingGizmo && !usingNow && gizmoTargetGO == selected)
                {
                    if (glm::length(gizmoStartPos - selectedTrans->position) > 0.0001f ||
                        glm::length(gizmoStartRot - selectedTrans->rotation) > 0.0001f ||
                        glm::length(gizmoStartScale - selectedTrans->scale) > 0.0001f)
                    {
                        ExecuteCommand(new TransformCommand(selected,
                                                            gizmoStartPos, gizmoStartRot, gizmoStartScale,
                                                            selectedTrans->position,
                                                            selectedTrans->rotation,
                                                            selectedTrans->scale), false);
                    }
                    gizmoTargetGO = nullptr;
                }

                wasUsingGizmo = usingNow;
            }
            else
            {
                wasUsingGizmo = false;
                gizmoTargetGO = nullptr;
            }

            // Compact overlay toolbar for gizmo mode
            bool toolbarHovered = false;
            ImGui::SetCursorScreenPos(ImVec2(imageMin.x + 8.0f, imageMin.y + 8.0f));
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6.0f, 3.0f));
            auto drawGizmoBtn = [&](const char* label, int opVal) {
                bool activeOp = (gizmoOperation == opVal);
                if (activeOp)
                {
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.25f, 0.55f, 0.85f, 0.9f));
                }
                if (ImGui::Button(label))
                {
                    gizmoOperation = opVal;
                }
                if (ImGui::IsItemHovered()) toolbarHovered = true;
                if (activeOp)
                {
                    ImGui::PopStyleColor();
                }
            };
            drawGizmoBtn("W", ImGuizmo::TRANSLATE);
            ImGui::SameLine();
            drawGizmoBtn("E", ImGuizmo::ROTATE);
            ImGui::SameLine();
            drawGizmoBtn("R", ImGuizmo::SCALE);
            ImGui::SameLine();
            if (ImGui::Button(gizmoWorldMode ? "World" : "Local"))
            {
                gizmoWorldMode = !gizmoWorldMode;
            }
            if (ImGui::IsItemHovered()) toolbarHovered = true;
            ImGui::PopStyleVar();

            if (imageHovered &&
                !toolbarHovered &&
                !ImGuizmo::IsOver() &&
                !ImGuizmo::IsUsing() &&
                ImGui::IsMouseClicked(ImGuiMouseButton_Left) &&
                !io.KeyAlt &&
                App->camera &&
                !App->camera->IsNavigating())
            {
                if (imgW > 1.0f && imgH > 1.0f)
                {
                    float u = (io.MousePos.x - imageMin.x) / imgW;
                    float v = (io.MousePos.y - imageMin.y) / imgH;
                    if (u >= 0.0f && u <= 1.0f && v >= 0.0f && v <= 1.0f)
                    {
                        float ndcX = u * 2.0f - 1.0f;
                        float ndcY = 1.0f - v * 2.0f;

                        glm::mat4 invVP = glm::inverse(App->camera->GetProjectionMatrix() * App->camera->GetViewMatrix());
                        glm::vec4 nearPt = invVP * glm::vec4(ndcX, ndcY, -1.0f, 1.0f);
                        glm::vec4 farPt = invVP * glm::vec4(ndcX, ndcY, 1.0f, 1.0f);
                        if (glm::abs(nearPt.w) > 1e-6f) nearPt /= nearPt.w;
                        if (glm::abs(farPt.w) > 1e-6f) farPt /= farPt.w;

                        Ray ray(glm::vec3(nearPt), glm::normalize(glm::vec3(farPt - nearPt)));
                        GameObject* picked = App->renderer->PickGameObject(ray);
                        if (picked)
                        {
                            pendingRevealInHierarchy = picked;
                        }
                    }
                }
            }
        }
    }

    ImGui::End();
    ImGui::PopStyleVar();
}

void ModuleEditor::DrawHierarchyWindow()
{
    float leftW, rightW, topH, posY, bottomH, consoleX, consoleW, consoleH, menuH, margin, displayW, displayH;
    GetEditorLayout(leftW, rightW, topH, posY, bottomH, consoleX, consoleW, consoleH, menuH, margin, displayW, displayH);

    ImGuiCond cond = needResetLayout ? ImGuiCond_Always : ImGuiCond_FirstUseEver;
    ImGui::SetNextWindowPos(ImVec2(0.0f, menuH), cond);
    ImGui::SetNextWindowSize(ImVec2(leftW, topH), cond);
    ImGui::SetNextWindowCollapsed(false, cond);

    if (!ImGui::Begin("Hierarchy", &showHierarchyWindow))
    {
        ImGui::End();
        return;
    }

    if (App && App->scene)
    {
        const std::string& scenePath = App->scene->GetCurrentScenePath();
        const std::string sceneName = scenePath.empty() ? "Untitled" : std::filesystem::path(scenePath).stem().string();
        ImGui::TextDisabled("Scene: %s%s", sceneName.c_str(), App->scene->HasUnsavedChanges() ? " *" : "");
        ImGui::Separator();

        const auto& gos = App->scene->GetGameObjects();
        for (GameObject* go : gos)
        {
            DrawGameObjectNode(go);
        }
    }
    pendingRevealInHierarchy = nullptr;

    // Dropping a GameObject on the empty area below the tree moves it to the scene root
    const ImVec2 dropMin = ImGui::GetCursorScreenPos();
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    const ImRect rootDropRect(dropMin, ImVec2(dropMin.x + avail.x, dropMin.y + (std::max)(avail.y, 20.0f)));
    if (ImGui::BeginDragDropTargetCustom(rootDropRect, ImGui::GetID("HierarchyRootDrop")))
    {
        if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("GAMEOBJECT"))
        {
            RequestReparent(*static_cast<GameObject* const*>(payload->Data), nullptr);
        }
        ImGui::EndDragDropTarget();
    }

    if (ImGui::BeginPopupContextWindow(nullptr, ImGuiPopupFlags_MouseButtonRight | ImGuiPopupFlags_NoOpenOverItems))
    {
        if (ImGui::MenuItem("Paste", "Ctrl+V", false, clipboardGameObject != nullptr))
        {
            PasteGameObject();
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Create Empty GameObject"))
        {
            CreateEmptyGameObject(nullptr);
        }
        if (ImGui::MenuItem("Create Camera"))
        {
            CreateCameraGameObject(nullptr);
        }
        if (ImGui::BeginMenu("Create 3D Object"))
        {
            if (ImGui::MenuItem("Cube")) CreatePrimitive("Cube", nullptr);
            if (ImGui::MenuItem("Plane")) CreatePrimitive("Plane", nullptr);
            if (ImGui::MenuItem("Sphere")) CreatePrimitive("Sphere", nullptr);
            if (ImGui::MenuItem("Cylinder")) CreatePrimitive("Cylinder", nullptr);
            if (ImGui::MenuItem("Pyramid")) CreatePrimitive("Pyramid", nullptr);
            if (ImGui::MenuItem("Triangle")) CreatePrimitive("Triangle", nullptr);
            ImGui::Separator();
            if (ImGui::BeginMenu("3D Models"))
            {
                DrawAssetsModelsMenu(this);
                ImGui::EndMenu();
            }
            ImGui::EndMenu();
        }
        ImGui::Separator();
        bool hasObjects = App && App->scene && !App->scene->GetGameObjects().empty();
        if (ImGui::MenuItem("Clear Scene", "Ctrl+N", false, hasObjects))
        {
            ClearScene();
        }
        ImGui::EndPopup();
    }

    if (ImGui::IsWindowHovered() && ImGui::IsMouseClicked(0) && !ImGui::IsAnyItemHovered())
    {
        if (App && App->scene)
        {
            App->scene->SetSelectedGameObject(nullptr);
        }
    }

    ImGui::End();
}

void ModuleEditor::DrawGameObjectNode(GameObject* go)
{
    if (!go) return;

    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_OpenOnDoubleClick | ImGuiTreeNodeFlags_DefaultOpen;
    if (App && App->scene && go == App->scene->GetSelectedGameObject())
        flags |= ImGuiTreeNodeFlags_Selected;

    if (go->GetChildren().empty())
        flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;

    if (pendingRevealInHierarchy && App && App->scene && App->scene->IsDescendantOf(pendingRevealInHierarchy, go))
    {
        ImGui::SetNextItemOpen(true, ImGuiCond_Always);
    }

    bool nodeOpen = ImGui::TreeNodeEx(reinterpret_cast<void*>(go), flags, "%s", go->GetName().c_str());
    if (ImGui::IsItemClicked(0))
    {
        if (App && App->scene)
        {
            App->scene->SetSelectedGameObject(go);
        }
    }

    if (ImGui::BeginDragDropSource())
    {
        ImGui::SetDragDropPayload("GAMEOBJECT", &go, sizeof(GameObject*));
        ImGui::Text("%s", go->GetName().c_str());
        ImGui::EndDragDropSource();
    }

    if (ImGui::BeginDragDropTarget())
    {
        if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("GAMEOBJECT"))
        {
            RequestReparent(*static_cast<GameObject* const*>(payload->Data), go);
        }
        ImGui::EndDragDropTarget();
    }

    if (ImGui::BeginPopupContextItem())
    {
        if (App && App->scene)
        {
            App->scene->SetSelectedGameObject(go);
        }

        if (ImGui::MenuItem("Copy", "Ctrl+C"))
        {
            CopySelectedGameObject();
        }
        if (ImGui::MenuItem("Paste", "Ctrl+V", false, clipboardGameObject != nullptr))
        {
            PasteGameObject();
        }
        if (ImGui::MenuItem("Duplicate", "Ctrl+D"))
        {
            DuplicateSelectedGameObject();
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Delete", "Delete"))
        {
            pendingDeleteTarget = go;
        }
        if (ImGui::MenuItem("Move to Root", nullptr, false, go->GetParent() != nullptr))
        {
            RequestReparent(go, nullptr);
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Create Empty Child"))
        {
            CreateEmptyGameObject(go);
        }
        if (ImGui::MenuItem("Create Camera Child"))
        {
            CreateCameraGameObject(go);
        }
        if (ImGui::BeginMenu("Create 3D Object"))
        {
            if (ImGui::MenuItem("Cube")) CreatePrimitive("Cube", go);
            if (ImGui::MenuItem("Plane")) CreatePrimitive("Plane", go);
            if (ImGui::MenuItem("Sphere")) CreatePrimitive("Sphere", go);
            if (ImGui::MenuItem("Cylinder")) CreatePrimitive("Cylinder", go);
            if (ImGui::MenuItem("Pyramid")) CreatePrimitive("Pyramid", go);
            if (ImGui::MenuItem("Triangle")) CreatePrimitive("Triangle", go);
            ImGui::EndMenu();
        }
        ImGui::EndPopup();
    }

    if (nodeOpen && !go->GetChildren().empty())
    {
        for (GameObject* child : go->GetChildren())
        {
            DrawGameObjectNode(child);
        }
        ImGui::TreePop();
    }
}

void ModuleEditor::DrawInspectorWindow()
{
    float leftW, rightW, topH, posY, bottomH, consoleX, consoleW, consoleH, menuH, margin, displayW, displayH;
    GetEditorLayout(leftW, rightW, topH, posY, bottomH, consoleX, consoleW, consoleH, menuH, margin, displayW, displayH);

    ImGuiCond cond = needResetLayout ? ImGuiCond_Always : ImGuiCond_FirstUseEver;
    ImGui::SetNextWindowPos(ImVec2(displayW - rightW, menuH), cond);
    ImGui::SetNextWindowSize(ImVec2(rightW, displayH - menuH - consoleH), cond);
    ImGui::SetNextWindowCollapsed(false, cond);

    if (!ImGui::Begin("Inspector", &showInspectorWindow))
    {
        ImGui::End();
        return;
    }

    GameObject* selected = (App && App->scene) ? App->scene->GetSelectedGameObject() : nullptr;

    if (selected)
    {
        char nameBuffer[128];
        strncpy(nameBuffer, selected->GetName().c_str(), sizeof(nameBuffer) - 1);
        nameBuffer[sizeof(nameBuffer) - 1] = '\0';
        if (ImGui::InputText("Name", nameBuffer, sizeof(nameBuffer)))
        {
            selected->SetName(nameBuffer);
        }

        bool active = selected->IsActive();
        if (ImGui::Checkbox("Active", &active))
        {
            selected->SetActive(active);
        }

        ImGui::SameLine();
        bool isStatic = selected->IsStatic();
        if (ImGui::Checkbox("Static", &isStatic))
        {
            selected->SetStatic(isStatic);
        }

        ImGui::SameLine();
        if (ImGui::Button("Duplicate"))
        {
            DuplicateSelectedGameObject();
        }
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.7f, 0.2f, 0.2f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.9f, 0.25f, 0.25f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.5f, 0.15f, 0.15f, 1.0f));
        if (ImGui::Button("Delete"))
        {
            DeleteSelectedGameObject();
        }
        ImGui::PopStyleColor(3);

        ImGui::Separator();

        ComponentTransform* trans = selected->GetComponent<ComponentTransform>();
        if (trans && ImGui::CollapsingHeader("Transform", ImGuiTreeNodeFlags_DefaultOpen))
        {
            static glm::vec3 startPos, startRot, startScale;
            static bool transformDragging = false;
            static GameObject* dragGO = nullptr;

            if (!transformDragging || dragGO != selected)
            {
                startPos = trans->position;
                startRot = trans->rotation;
                startScale = trans->scale;
                dragGO = selected;
            }

            bool changedPos = ImGui::DragFloat3("Position", &trans->position.x, 0.1f);
            bool actPos = ImGui::IsItemActivated();
            bool deactPos = ImGui::IsItemDeactivatedAfterEdit();

            bool changedRot = ImGui::DragFloat3("Rotation", &trans->rotation.x, 1.0f);
            bool actRot = ImGui::IsItemActivated();
            bool deactRot = ImGui::IsItemDeactivatedAfterEdit();

            bool changedScale = ImGui::DragFloat3("Scale", &trans->scale.x, 0.1f);
            bool actScale = ImGui::IsItemActivated();
            bool deactScale = ImGui::IsItemDeactivatedAfterEdit();

            if (changedPos || changedRot || changedScale)
            {
                trans->MarkDirty();
            }

            if (actPos || actRot || actScale)
            {
                transformDragging = true;
            }

            if (deactPos || deactRot || deactScale)
            {
                if (glm::length(startPos - trans->position) > 0.0001f ||
                    glm::length(startRot - trans->rotation) > 0.0001f ||
                    glm::length(startScale - trans->scale) > 0.0001f)
                {
                    ExecuteCommand(new TransformCommand(selected, startPos, startRot, startScale,
                                                        trans->position,
                                                        trans->rotation,
                                                        trans->scale), false);
                }
                transformDragging = false;
            }
        }

        auto extractAssetPathPayload = [](const ImGuiPayload* payload) -> std::string {
            if (!payload || !payload->Data) return "";
            return std::string(static_cast<const char*>(payload->Data));
        };

        auto assignTextureAssetToGO = [&](GameObject* targetGO, const std::string& assetPath) {
            if (!targetGO || !App || !App->resources) return;
            if (MetaManager::DetectAssetType(assetPath) != AssetType::TEXTURE) return;
            uint64_t texUid = App->resources->Find(assetPath);
            if (texUid == 0)
            {
                texUid = App->resources->ImportFile(assetPath);
            }
            if (texUid == 0) return;

            ComponentTexture* t = targetGO->GetComponent<ComponentTexture>();
            if (!t)
            {
                t = static_cast<ComponentTexture*>(targetGO->CreateComponent(ComponentType::TEXTURE));
            }
            if (t)
            {
                t->SetResourceTexture(texUid);
            }
        };

        static GameObject* pendingSubMeshTarget = nullptr;
        static std::vector<SubResourceMeta> pendingSubMeshes;

        ComponentMesh* compMesh = selected->GetComponent<ComponentMesh>();
        if (compMesh && ImGui::CollapsingHeader("Mesh", ImGuiTreeNodeFlags_DefaultOpen))
        {
            std::string currentMeshLabel = "None";
            if (compMesh->GetMeshUID() != 0 && App && App->resources)
            {
                Resource* res = App->resources->GetResource(compMesh->GetMeshUID());
                currentMeshLabel = res ? res->name : compMesh->meshName;
            }
            else if (compMesh->GetVertexCount() > 0 && !compMesh->meshName.empty() && compMesh->meshName != "None")
            {
                currentMeshLabel = compMesh->meshName;
            }

            if (ImGui::BeginCombo("Mesh##MeshResourceCombo", currentMeshLabel.c_str()))
            {
                bool noneSelected = (compMesh->GetMeshUID() == 0 && compMesh->GetVertexCount() == 0);
                if (ImGui::Selectable("None", noneSelected))
                {
                    compMesh->SetResourceMesh(static_cast<uint64_t>(0));
                }
                if (noneSelected) ImGui::SetItemDefaultFocus();

                if (App && App->resources)
                {
                    for (const auto& [uid, res] : App->resources->GetAllResources())
                    {
                        if (!res || res->type != ResourceType::MESH) continue;
                        bool isSel = (compMesh->GetMeshUID() == uid);
                        std::string itemLabel = res->name + "##" + std::to_string(uid);
                        if (ImGui::Selectable(itemLabel.c_str(), isSel))
                        {
                            compMesh->SetResourceMesh(uid);
                        }
                        if (isSel) ImGui::SetItemDefaultFocus();
                    }
                }
                ImGui::EndCombo();
            }

            if (ImGui::BeginDragDropTarget())
            {
                const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("ASSET_PATH");
                if (!payload) payload = ImGui::AcceptDragDropPayload("ASSET_MODEL");
                if (payload)
                {
                    std::string droppedAsset = extractAssetPathPayload(payload);
                    if (MetaManager::DetectAssetType(droppedAsset) == AssetType::MODEL)
                    {
                        AssetMetadata modelMeta;
                        MetaManager::CreateOrLoadMeta(droppedAsset, modelMeta);
                        if (modelMeta.meshes.size() == 1)
                        {
                            compMesh->SetResourceMesh(modelMeta.meshes[0].uid);
                        }
                        else if (modelMeta.meshes.size() > 1)
                        {
                            pendingSubMeshTarget = selected;
                            pendingSubMeshes = modelMeta.meshes;
                            ImGui::OpenPopup("SelectSubMeshPopup");
                        }
                    }
                }
                ImGui::EndDragDropTarget();
            }

            if (ImGui::BeginPopup("SelectSubMeshPopup"))
            {
                ImGui::TextUnformatted("Select Mesh");
                ImGui::Separator();
                if (pendingSubMeshTarget == selected)
                {
                    for (const auto& sub : pendingSubMeshes)
                    {
                        std::string subLabel = sub.name + "##" + std::to_string(sub.uid);
                        if (ImGui::Selectable(subLabel.c_str()))
                        {
                            compMesh->SetResourceMesh(sub.uid);
                            ImGui::CloseCurrentPopup();
                        }
                    }
                }
                ImGui::EndPopup();
            }

            if (compMesh->GetMeshUID() != 0 && App && App->resources)
            {
                Resource* res = App->resources->GetResource(compMesh->GetMeshUID());
                ImGui::TextColored(ImVec4(0.4f, 0.8f, 1.0f, 1.0f), "Resource UID: %llu", (unsigned long long)compMesh->GetMeshUID());
                if (res)
                {
                    ImGui::TextColored(ImVec4(0.2f, 1.0f, 0.2f, 1.0f), "References: %u", res->referenceCount);
                }
            }
            else
            {
                ImGui::TextDisabled("Resource UID: 0 (None / Primitive)");
            }
            ImGui::Text("Vertices: %zu", compMesh->GetVertexCount());
            ImGui::Text("Triangles: %zu", compMesh->GetTriangleCount());
            ImGui::Text("Indices: %zu", compMesh->GetIndexCount());
            const AABB& globalAABB = selected->GetGlobalAABB();
            if (globalAABB.IsValid())
            {
                const glm::vec3 aabbSize = globalAABB.Size();
                ImGui::Text("AABB Size: (%.2f, %.2f, %.2f)", aabbSize.x, aabbSize.y, aabbSize.z);
            }

            ImGui::Checkbox("Show Normals (Per Face)", &compMesh->showNormalsPerFace);
            ImGui::Checkbox("Show Normals (Per Vertex / Triangle)", &compMesh->showNormalsPerVertex);

            ImGui::Spacing();
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.7f, 0.2f, 0.2f, 0.8f));
            if (ImGui::Button("Remove Mesh Component"))
            {
                selected->RemoveComponent(compMesh);
                compMesh = nullptr;
            }
            ImGui::PopStyleColor();
        }

        ComponentTexture* compTex = selected->GetComponent<ComponentTexture>();
        if (compTex && ImGui::CollapsingHeader("Texture", ImGuiTreeNodeFlags_DefaultOpen))
        {
            std::string currentTexLabel = "None";
            if (compTex->GetTextureUID() != 0 && App && App->resources)
            {
                Resource* res = App->resources->GetResource(compTex->GetTextureUID());
                currentTexLabel = res ? res->name : compTex->GetPath();
            }
            else if (!compTex->GetPath().empty() && compTex->GetPath() != "None")
            {
                currentTexLabel = std::filesystem::path(compTex->GetPath()).filename().string();
            }

            if (ImGui::BeginCombo("Texture##TexResourceCombo", currentTexLabel.c_str()))
            {
                bool noneSelected = (compTex->GetTextureUID() == 0);
                if (ImGui::Selectable("None", noneSelected))
                {
                    compTex->SetResourceTexture(static_cast<uint64_t>(0));
                }
                if (noneSelected) ImGui::SetItemDefaultFocus();

                if (App && App->resources)
                {
                    for (const auto& [uid, res] : App->resources->GetAllResources())
                    {
                        if (!res || res->type != ResourceType::TEXTURE) continue;
                        bool isSel = (compTex->GetTextureUID() == uid);
                        std::string itemLabel = res->name + "##" + std::to_string(uid);
                        if (ImGui::Selectable(itemLabel.c_str(), isSel))
                        {
                            compTex->SetResourceTexture(uid);
                        }
                        if (isSel) ImGui::SetItemDefaultFocus();
                    }
                }
                ImGui::EndCombo();
            }

            if (ImGui::BeginDragDropTarget())
            {
                const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("ASSET_PATH");
                if (!payload) payload = ImGui::AcceptDragDropPayload("ASSET_TEXTURE");
                if (payload)
                {
                    assignTextureAssetToGO(selected, extractAssetPathPayload(payload));
                }
                ImGui::EndDragDropTarget();
            }

            if (compTex->GetTextureUID() != 0 && App && App->resources)
            {
                Resource* res = App->resources->GetResource(compTex->GetTextureUID());
                ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.4f, 1.0f), "Resource UID: %llu", (unsigned long long)compTex->GetTextureUID());
                if (res)
                {
                    ImGui::TextColored(ImVec4(0.2f, 1.0f, 0.2f, 1.0f), "References: %u", res->referenceCount);
                }
            }
            else
            {
                ImGui::TextDisabled("Resource UID: 0 (None)");
            }
            ImGui::Text("Size: %d x %d (%d channels)",
                        compTex->GetWidth(),
                        compTex->GetHeight(),
                        compTex->GetChannels());
            ImGui::Text("Texture ID: %u", compTex->GetTextureID());

            if (compTex->GetTextureID() != 0)
            {
                ImGui::Image((ImTextureID)(intptr_t)compTex->GetTextureID(), ImVec2(96.0f, 96.0f));
                if (ImGui::BeginDragDropTarget())
                {
                    const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("ASSET_PATH");
                    if (!payload) payload = ImGui::AcceptDragDropPayload("ASSET_TEXTURE");
                    if (payload)
                    {
                        assignTextureAssetToGO(selected, extractAssetPathPayload(payload));
                    }
                    ImGui::EndDragDropTarget();
                }
            }

            ImGui::Checkbox("Checker Texture (White & Black)", &compTex->showChecker);

            ImGui::Spacing();
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.7f, 0.2f, 0.2f, 0.8f));
            if (ImGui::Button("Remove Texture Component"))
            {
                selected->RemoveComponent(compTex);
                compTex = nullptr;
            }
            ImGui::PopStyleColor();
        }
        else if (!compTex)
        {
            ImGui::Spacing();
            ImGui::Button("Drop Texture Asset Here to Add Texture", ImVec2(-1, 0));
            if (ImGui::BeginDragDropTarget())
            {
                const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("ASSET_PATH");
                if (!payload) payload = ImGui::AcceptDragDropPayload("ASSET_TEXTURE");
                if (payload)
                {
                    assignTextureAssetToGO(selected, extractAssetPathPayload(payload));
                    compTex = selected->GetComponent<ComponentTexture>();
                }
                ImGui::EndDragDropTarget();
            }
        }

        ComponentCamera* compCam = selected->GetComponent<ComponentCamera>();
        if (compCam && ImGui::CollapsingHeader("Camera", ImGuiTreeNodeFlags_DefaultOpen))
        {
            float vFov = compCam->GetVerticalFOV();
            if (ImGui::SliderFloat("Vertical FOV", &vFov, 5.0f, 160.0f, "%.1f deg"))
            {
                compCam->SetVerticalFOV(vFov);
            }
            ImGui::Text("Horizontal FOV (HOR+): %.1f deg", compCam->GetHorizontalFOV());

            float nearP = compCam->GetNearPlane();
            float farP = compCam->GetFarPlane();
            if (ImGui::DragFloat("Near Plane", &nearP, 0.05f, 0.01f, 100.0f))
            {
                compCam->SetPlanes(nearP, farP);
            }
            if (ImGui::DragFloat("Far Plane", &farP, 1.0f, 0.2f, 5000.0f))
            {
                compCam->SetPlanes(nearP, farP);
            }
            ImGui::Text("Aspect Ratio: %.3f", compCam->GetAspectRatio());

            glm::vec4 bg = compCam->GetBackgroundColor();
            if (ImGui::ColorEdit4("Background Color", &bg.x))
            {
                compCam->SetBackgroundColor(bg);
            }

            bool isMain = compCam->IsMainCamera();
            if (ImGui::Checkbox("Main Camera", &isMain))
            {
                if (isMain && App && App->scene)
                {
                    std::function<void(GameObject*)> clearMain = [&](GameObject* go) {
                        if (!go) return;
                        if (ComponentCamera* other = go->GetComponent<ComponentCamera>())
                        {
                            other->SetMainCamera(false);
                        }
                        for (GameObject* child : go->GetChildren()) clearMain(child);
                    };
                    for (GameObject* rootGo : App->scene->GetGameObjects()) clearMain(rootGo);
                }
                compCam->SetMainCamera(isMain);
            }

            bool culling = compCam->IsFrustumCullingEnabled();
            if (ImGui::Checkbox("Frustum Culling", &culling))
            {
                compCam->SetFrustumCullingEnabled(culling);
            }

            ImGui::Spacing();
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.7f, 0.2f, 0.2f, 0.8f));
            if (ImGui::Button("Remove Camera Component"))
            {
                selected->RemoveComponent(compCam);
                compCam = nullptr;
            }
            ImGui::PopStyleColor();
        }

        ImGui::Spacing();
        ImGui::Separator();
        if (ImGui::Button("Add Component...", ImVec2(-1, 0)))
        {
            ImGui::OpenPopup("AddComponentPopup");
        }
        if (ImGui::BeginPopup("AddComponentPopup"))
        {
            bool hasMesh = (compMesh != nullptr);
            bool hasTex = (compTex != nullptr);
            bool hasCam = (compCam != nullptr);

            if (ImGui::BeginMenu("Mesh Component", !hasMesh))
            {
                if (ImGui::MenuItem("Cube"))
                {
                    ComponentMesh* newM = static_cast<ComponentMesh*>(selected->CreateComponent(ComponentType::MESH));
                    if (newM) { newM->CreateCube(); newM->meshName = "Cube"; }
                }
                if (ImGui::MenuItem("Plane"))
                {
                    ComponentMesh* newM = static_cast<ComponentMesh*>(selected->CreateComponent(ComponentType::MESH));
                    if (newM) { newM->CreatePlane(); newM->meshName = "Plane"; }
                }
                if (ImGui::MenuItem("Sphere"))
                {
                    ComponentMesh* newM = static_cast<ComponentMesh*>(selected->CreateComponent(ComponentType::MESH));
                    if (newM) { newM->CreateSphere(); newM->meshName = "Sphere"; }
                }
                if (ImGui::MenuItem("Cylinder"))
                {
                    ComponentMesh* newM = static_cast<ComponentMesh*>(selected->CreateComponent(ComponentType::MESH));
                    if (newM) { newM->CreateCylinder(); newM->meshName = "Cylinder"; }
                }
                if (ImGui::MenuItem("Pyramid"))
                {
                    ComponentMesh* newM = static_cast<ComponentMesh*>(selected->CreateComponent(ComponentType::MESH));
                    if (newM) { newM->CreatePyramid(); newM->meshName = "Pyramid"; }
                }
                if (ImGui::MenuItem("Triangle"))
                {
                    ComponentMesh* newM = static_cast<ComponentMesh*>(selected->CreateComponent(ComponentType::MESH));
                    if (newM) { newM->CreateTriangle(); newM->meshName = "Triangle"; }
                }
                ImGui::EndMenu();
            }
            if (ImGui::MenuItem("Texture Component", nullptr, false, !hasTex))
            {
                selected->CreateComponent(ComponentType::TEXTURE);
            }
            if (ImGui::MenuItem("Camera Component", nullptr, false, !hasCam))
            {
                ComponentCamera* newCam = static_cast<ComponentCamera*>(selected->CreateComponent(ComponentType::CAMERA));
                if (newCam && App && App->camera)
                {
                    newCam->SetAspectRatio(App->camera->GetAspectRatio());
                }
            }
            ImGui::EndPopup();
        }
    }
    else if (!selectedAssetPath.empty() && std::filesystem::exists(selectedAssetPath))
    {
        DrawAssetInspector();
    }
    else
    {
        ImGui::TextDisabled("No GameObject or Asset selected.");
    }

    ImGui::End();
}

void ModuleEditor::DrawConsoleWindow()
{
    float leftW, rightW, topH, posY, bottomH, consoleX, consoleW, consoleH, menuH, margin, displayW, displayH;
    GetEditorLayout(leftW, rightW, topH, posY, bottomH, consoleX, consoleW, consoleH, menuH, margin, displayW, displayH);

    ImGuiCond cond = needResetLayout ? ImGuiCond_Always : ImGuiCond_FirstUseEver;
    ImGui::SetNextWindowPos(ImVec2(consoleX, displayH - consoleH), cond);
    ImGui::SetNextWindowSize(ImVec2(consoleW, consoleH), cond);
    ImGui::SetNextWindowCollapsed(false, cond);

    if (!ImGui::Begin("Console", &showConsoleWindow))
    {
        ImGui::End();
        return;
    }

    if (ImGui::Button("Clear")) ClearLog();
    ImGui::SameLine();
    bool copy_to_clipboard = ImGui::Button("Copy");
    ImGui::SameLine();
    ImGui::Checkbox("Auto-scroll", &logAutoScroll);
    ImGui::SameLine();
    ImGui::Text("Filter:");
    ImGui::SameLine();
    logFilter.Draw("##Filter", 180.0f);

    ImGui::Separator();

    ImGui::BeginChild("ScrollingRegion", ImVec2(0, 0), false, ImGuiWindowFlags_HorizontalScrollbar);

    if (copy_to_clipboard)
        ImGui::LogToClipboard();

    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4, 1));
    const char* buf_begin = logBuffer.begin();
    const char* buf_end = logBuffer.end();

    if (logFilter.IsActive())
    {
        for (int line_no = 0; line_no < logLineOffsets.Size; line_no++)
        {
            const char* line_start = buf_begin + logLineOffsets[line_no];
            const char* line_end = (line_no + 1 < logLineOffsets.Size) ? (buf_begin + logLineOffsets[line_no + 1] - 1) : buf_end;
            if (logFilter.PassFilter(line_start, line_end))
            {
                bool isError = false;
                bool isWarning = false;
                for (const char* p = line_start; p + 4 <= line_end; ++p)
                {
                    if ((p[0] == 'E' || p[0] == 'e') && (p[1] == 'r' || p[1] == 'R') && (p[2] == 'r' || p[2] == 'R') && (p[3] == 'o' || p[3] == 'O') && (p[4] == 'r' || p[4] == 'R'))
                        isError = true;
                    else if ((p[0] == 'W' || p[0] == 'w') && (p[1] == 'a' || p[1] == 'A') && (p[2] == 'r' || p[2] == 'R') && (p[3] == 'n' || p[3] == 'N'))
                        isWarning = true;
                }

                if (isError)
                    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.4f, 0.4f, 1.0f));
                else if (isWarning)
                    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.8f, 0.3f, 1.0f));
                else
                    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.9f, 0.9f, 0.9f, 1.0f));

                ImGui::TextUnformatted(line_start, line_end);
                ImGui::PopStyleColor();
            }
        }
    }
    else
    {
        ImGuiListClipper clipper;
        clipper.Begin(logLineOffsets.Size);
        while (clipper.Step())
        {
            for (int line_no = clipper.DisplayStart; line_no < clipper.DisplayEnd; line_no++)
            {
                const char* line_start = buf_begin + logLineOffsets[line_no];
                const char* line_end = (line_no + 1 < logLineOffsets.Size) ? (buf_begin + logLineOffsets[line_no + 1] - 1) : buf_end;

                bool isError = false;
                bool isWarning = false;
                for (const char* p = line_start; p + 4 <= line_end; ++p)
                {
                    if ((p[0] == 'E' || p[0] == 'e') && (p[1] == 'r' || p[1] == 'R') && (p[2] == 'r' || p[2] == 'R') && (p[3] == 'o' || p[3] == 'O') && (p[4] == 'r' || p[4] == 'R'))
                        isError = true;
                    else if ((p[0] == 'W' || p[0] == 'w') && (p[1] == 'a' || p[1] == 'A') && (p[2] == 'r' || p[2] == 'R') && (p[3] == 'n' || p[3] == 'N'))
                        isWarning = true;
                }

                if (isError)
                    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.4f, 0.4f, 1.0f));
                else if (isWarning)
                    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.8f, 0.3f, 1.0f));
                else
                    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.9f, 0.9f, 0.9f, 1.0f));

                ImGui::TextUnformatted(line_start, line_end);
                ImGui::PopStyleColor();
            }
        }
        clipper.End();
    }
    ImGui::PopStyleVar();

    if (logAutoScroll && ImGui::GetScrollY() >= ImGui::GetScrollMaxY())
        ImGui::SetScrollHereY(1.0f);

    ImGui::EndChild();
    ImGui::End();
}

void ModuleEditor::DrawConfigurationWindow()
{
    float leftW, rightW, topH, posY, bottomH, consoleX, consoleW, consoleH, menuH, margin, displayW, displayH;
    GetEditorLayout(leftW, rightW, topH, posY, bottomH, consoleX, consoleW, consoleH, menuH, margin, displayW, displayH);

    ImGuiCond cond = needResetLayout ? ImGuiCond_Always : ImGuiCond_FirstUseEver;
    ImGui::SetNextWindowPos(ImVec2(0.0f, posY), cond);
    ImGui::SetNextWindowSize(ImVec2(leftW, displayH - posY - consoleH), cond);
    ImGui::SetNextWindowCollapsed(false, cond);

    if (!ImGui::Begin("Configuration", &showConfigWindow))
    {
        ImGui::End();
        return;
    }

    if (ImGui::CollapsingHeader("Application", ImGuiTreeNodeFlags_DefaultOpen))
    {
        char fpsTitle[32];
        float currentFPS = fpsLog.empty() ? 0.0f : fpsLog.back();
        snprintf(fpsTitle, sizeof(fpsTitle), "Framerate %.1f", currentFPS);
        ImGui::PlotHistogram("##framerate", fpsLog.data(), static_cast<int>(fpsLog.size()), 0, fpsTitle, 0.0f, 120.0f, ImVec2(0, 80));

        char msTitle[32];
        float currentMS = msLog.empty() ? 0.0f : msLog.back();
        snprintf(msTitle, sizeof(msTitle), "Milliseconds %.1f ms", currentMS);
        ImGui::PlotHistogram("##milliseconds", msLog.data(), static_cast<int>(msLog.size()), 0, msTitle, 0.0f, 40.0f, ImVec2(0, 80));
    }

    if (ImGui::CollapsingHeader("Time") && App && App->time)
    {
        const ModuleTime* time = App->time;
        ImGui::Text("State: %s", !time->IsPlaying() ? "Editor" : (time->IsPaused() ? "Paused" : "Playing"));
        ImGui::Text("Frame Count: %llu", static_cast<unsigned long long>(time->GetFrameCount()));
        ImGui::Separator();
        ImGui::Text("Game Clock");
        ImGui::BulletText("Time: %.3f s", time->GetTime());
        ImGui::BulletText("Delta Time: %.4f s", time->GetDeltaTime());
        ImGui::BulletText("Time Scale: %.2fx", time->GetTimeScale());
        ImGui::Text("Real Time Clock");
        ImGui::BulletText("Real Time Since Startup: %.3f s", time->GetRealTimeSinceStartup());
        ImGui::BulletText("Real Delta Time: %.4f s", time->GetRealDeltaTime());
    }

    if (ImGui::CollapsingHeader("Window"))
    {
        if (App && App->window)
        {
            bool fullscreen = App->window->IsFullscreen();
            if (ImGui::Checkbox("Fullscreen", &fullscreen))
            {
                App->window->SetFullscreen(fullscreen);
            }

            bool resizable = App->window->IsResizable();
            if (ImGui::Checkbox("Resizable", &resizable))
            {
                App->window->SetResizable(resizable);
            }

            int w = App->window->GetWidth();
            int h = App->window->GetHeight();
            if (ImGui::SliderInt("Width", &w, 640, 2560) || ImGui::SliderInt("Height", &h, 480, 1440))
            {
                App->window->SetSize(w, h);
            }
        }
    }

    if (ImGui::CollapsingHeader("Renderer"))
    {
        if (App && App->renderer)
        {
            if (ImGui::Checkbox("VSync", &App->renderer->vsync))
            {
                SDL_GL_SetSwapInterval(App->renderer->vsync ? 1 : 0);
            }

            ImGui::Checkbox("Wireframe Mode", &App->renderer->wireframe);
            ImGui::Checkbox("Depth Test", &App->renderer->depthTest);
            ImGui::Checkbox("Cull Face", &App->renderer->cullFace);
            ImGui::Checkbox("Draw AABB", &App->renderer->drawAABB);
            ImGui::Checkbox("Draw OBB", &App->renderer->drawOBB);
            ImGui::Checkbox("Draw Camera Frustums", &App->renderer->drawCameraFrustums);
            ImGui::Checkbox("Frustum Culling", &App->renderer->enableFrustumCulling);
            ImGui::Checkbox("Use Octree", &App->renderer->useOctree);
            ImGui::Checkbox("Draw Octree", &App->renderer->drawOctree);
            ImGui::Checkbox("Draw Picking Ray", &App->renderer->drawPickingRay);
            ImGui::Checkbox("Selection Highlight", &App->renderer->enableSelectionHighlight);
            if (App->renderer->enableSelectionHighlight)
            {
                ImGui::ColorEdit3("Outline Color", &App->renderer->outlineColor.x);
                ImGui::SliderFloat("Outline Width", &App->renderer->outlineWidth, 0.005f, 0.25f, "%.3f");
            }
            ImGui::Text("Rendered: %d | Culled: %d",
                        App->renderer->renderedObjectsCount,
                        App->renderer->culledObjectsCount);
            ImGui::Text("Frustum Tests: %d (Static: %zu | Dynamic: %zu)",
                        App->renderer->frustumTestsCount,
                        App->renderer->staticObjectsCount,
                        App->renderer->dynamicObjectsCount);

            ImGui::Separator();
            ImGui::Checkbox("Show 3D Grid", &App->renderer->showGrid);
            if (App->renderer->showGrid)
            {
                ImGui::SameLine();
                ImGui::Checkbox("Show Axes", &App->renderer->showGridAxes);
                if (ImGui::DragFloat("Grid Size", &App->renderer->gridSize, 1.0f, 10.0f, 200.0f, "%.0f"))
                {
                    App->renderer->CreateGridBuffers();
                }
            }

            ImGui::Separator();
            if (ImGui::ColorEdit4("Clear Color", App->renderer->clearColor) && App && App->camera)
            {
                App->camera->SetBackgroundColor(glm::vec4(
                    App->renderer->clearColor[0],
                    App->renderer->clearColor[1],
                    App->renderer->clearColor[2],
                    App->renderer->clearColor[3]));
            }
        }
    }

    if (ImGui::CollapsingHeader("Scene & Import", ImGuiTreeNodeFlags_DefaultOpen))
    {
        const char* actions[] = { "Ask each time", "Always replace scene", "Always add to scene" };
        int actIdx = static_cast<int>(dragDropAction);
        if (ImGui::Combo("On Drag & Drop 3D Model", &actIdx, actions, IM_ARRAYSIZE(actions)))
        {
            dragDropAction = static_cast<DragDropAction>(actIdx);
        }

        if (ImGui::Button("Clear Current Scene"))
        {
            ClearScene();
        }
    }

    if (ImGui::CollapsingHeader("Camera", ImGuiTreeNodeFlags_DefaultOpen))
    {
        if (App && App->camera)
        {
            if (ImGui::DragFloat3("Position", &App->camera->Position[0], 0.1f))
            {
                App->camera->CalculateViewMatrix();
            }
            if (ImGui::DragFloat3("Reference", &App->camera->Reference[0], 0.1f))
            {
                App->camera->LookAt(App->camera->Reference);
            }

            float fov = App->camera->GetFOV();
            if (ImGui::SliderFloat("Field of View", &fov, 10.0f, 120.0f, "%.1f deg"))
            {
                App->camera->SetFOV(fov);
            }

            float nearP = App->camera->GetNearPlane();
            float farP = App->camera->GetFarPlane();
            if (ImGui::DragFloat("Near Plane", &nearP, 0.05f, 0.01f, 10.0f))
            {
                App->camera->SetPlanes(nearP, farP);
            }
            if (ImGui::DragFloat("Far Plane", &farP, 1.0f, 10.0f, 5000.0f))
            {
                App->camera->SetPlanes(nearP, farP);
            }

            ImGui::DragFloat("Speed", &App->camera->speed, 0.2f, 0.1f, 50.0f);
            ImGui::DragFloat("Sensitivity", &App->camera->sensitivity, 0.01f, 0.01f, 2.0f);

            ImGui::Separator();
            if (ImGui::Button("Focus on Model (F)"))
            {
                App->camera->FocusOnModel();
            }
            ImGui::SameLine();
            if (ImGui::Button("Reset Camera"))
            {
                App->camera->Reset();
            }

            ImGui::Separator();
            ImGui::TextDisabled("Controls Help:");
            ImGui::BulletText("Hold RMB + WASD: Fly Camera (Shift = Sprint)");
            ImGui::BulletText("Hold RMB + Q/E: Move Down / Up");
            ImGui::BulletText("Alt + LMB Drag: Orbit around model/reference");
            ImGui::BulletText("MMB Drag: Pan camera");
            ImGui::BulletText("Mouse Wheel / Alt + RMB: Zoom in / out");
            ImGui::BulletText("F: Focus camera on model");
        }
    }

    if (ImGui::CollapsingHeader("Input"))
    {
        if (App && App->camera)
        {
            ImGui::SeparatorText("Mouse");
            ImGui::SliderFloat("Mouse Sensitivity", &App->camera->sensitivity,     0.01f, 2.0f,  "%.2f");
            ImGui::SliderFloat("Zoom Speed",        &App->camera->zoomSpeed,        0.1f, 10.0f, "%.1f");
            ImGui::SliderFloat("Pan Speed",         &App->camera->panSpeed,         0.5f, 30.0f, "%.1f");
            ImGui::Checkbox("Invert X Axis", &App->camera->invertX);
            ImGui::SameLine();
            ImGui::Checkbox("Invert Y Axis", &App->camera->invertY);

            ImGui::SeparatorText("Movement");
            ImGui::SliderFloat("Move Speed",        &App->camera->speed,            0.5f, 50.0f, "%.1f");
            ImGui::SliderFloat("Sprint Multiplier", &App->camera->sprintMultiplier, 1.0f, 10.0f, "%.1f");

            ImGui::SeparatorText("Live State");
            ImGuiIO& io = ImGui::GetIO();
            ImGui::Text("Mouse Pos: (%.1f, %.1f)", io.MousePos.x, io.MousePos.y);
            ImGui::Text("Mouse Delta: (%.1f, %.1f)", io.MouseDelta.x, io.MouseDelta.y);
            ImGui::Text("Mouse Wheel: %.1f", io.MouseWheel);
            ImGui::Text("Buttons: [L:%s] [R:%s] [M:%s]",
                io.MouseDown[0] ? "DOWN" : "UP",
                io.MouseDown[1] ? "DOWN" : "UP",
                io.MouseDown[2] ? "DOWN" : "UP");
            ImGui::Text("Modifiers: [Shift:%s] [Ctrl:%s] [Alt:%s]",
                io.KeyShift ? "YES" : "NO",
                io.KeyCtrl ? "YES" : "NO",
                io.KeyAlt ? "YES" : "NO");
        }
    }

    if (ImGui::CollapsingHeader("Textures"))
    {
        GLint maxTexSize = 0;
        glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maxTexSize);
        ImGui::Text("GPU Max Texture Size: %d x %d", maxTexSize, maxTexSize);

        ImGui::Separator();
        ImGui::Text("Loaded Textures:");

        int count = 0;
        std::function<void(GameObject*)> countWalk = [&](GameObject* go) {
            if (!go) return;
            ComponentTexture* t = go->GetComponent<ComponentTexture>();
            if (t && t->GetTextureID() != 0)
            {
                ++count;
                ImGui::BulletText("%s (%dx%d, %dch)",
                    t->GetPath().c_str(),
                    t->GetWidth(), t->GetHeight(),
                    t->GetChannels());
            }
            for (auto* child : go->GetChildren()) countWalk(child);
        };
        if (App && App->scene)
            for (auto* go : App->scene->GetGameObjects()) countWalk(go);
        if (count == 0)
            ImGui::TextDisabled("No textures loaded.");
    }

    if (ImGui::CollapsingHeader("Hardware & Software", ImGuiTreeNodeFlags_DefaultOpen))
    {
        int sdlVer = SDL_GetVersion();
        ImGui::Text("SDL Version: %d.%d.%d", SDL_VERSIONNUM_MAJOR(sdlVer), SDL_VERSIONNUM_MINOR(sdlVer), SDL_VERSIONNUM_MICRO(sdlVer));

        ImGui::Text("DevIL Version: %s", TextureImporter::GetVersionString().c_str());
        ImGui::Separator();

        ImGui::Text("CPUs: %d Cores", SDL_GetNumLogicalCPUCores());
        ImGui::Text("CPU Cache Line: %d bytes", SDL_GetCPUCacheLineSize());
        ImGui::Text("System RAM: %d MB", SDL_GetSystemRAM());

#if defined(_WIN32)
        PROCESS_MEMORY_COUNTERS pmc;
        if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc)))
        {
            ImGui::Text("Process RAM: %.2f MB", pmc.WorkingSetSize / (1024.0f * 1024.0f));
        }
#elif defined(__linux__)
        struct rusage usage;
        if (getrusage(RUSAGE_SELF, &usage) == 0)
        {
            ImGui::Text("Process RAM: %.2f MB", usage.ru_maxrss / 1024.0f);
        }
#endif
        ImGui::Separator();

        const char* glVendor = (const char*)glGetString(GL_VENDOR);
        const char* glRenderer = (const char*)glGetString(GL_RENDERER);
        const char* glVersion = (const char*)glGetString(GL_VERSION);
        const char* glslVersion = (const char*)glGetString(GL_SHADING_LANGUAGE_VERSION);

        ImGui::Text("GPU: %s", glRenderer ? glRenderer : "Unknown");
        ImGui::Text("Brand: %s", glVendor ? glVendor : "Unknown");
        ImGui::Text("OpenGL: %s", glVersion ? glVersion : "Unknown");
        ImGui::Text("GLSL Version: %s", glslVersion ? glslVersion : "Unknown");
    }

    ImGui::End();
}

void ModuleEditor::DrawAboutWindow()
{
    if (!ImGui::Begin("About", &showAboutWindow))
    {
        ImGui::End();
        return;
    }

    ImGui::Text("MotorVJ - Editor del motor (Entrega 2)");
    ImGui::Text("Un motor y editor 3D desarrollado para la asignatura de Motores de Videojuegos.");
    ImGui::Separator();

    ImGui::Text("Miembros del equipo:");
    ImGui::BulletText("Marc Pladellorens (Editor, escenas, Play/Stop y ventana de Assets)");
    ImGui::BulletText("Montse Medina (Camara, frustum culling, octree y picking)");
    ImGui::BulletText("Aidan Albero (Importado, formato propio y gestion de recursos)");
    ImGui::Separator();

    int sdlVer = SDL_GetVersion();
    ImGui::Text("Librerias utilizadas:");
    ImGui::BulletText("SDL3 v%d.%d.%d", SDL_VERSIONNUM_MAJOR(sdlVer), SDL_VERSIONNUM_MINOR(sdlVer), SDL_VERSIONNUM_MICRO(sdlVer));
    ImGui::BulletText("OpenGL 4.6 (glad)");
    ImGui::BulletText("Dear ImGui %s", IMGUI_VERSION);
    ImGui::BulletText("ImGuizmo");
    ImGui::BulletText("%s (Developer's Image Library)", TextureImporter::GetVersionString().c_str());
    ImGui::BulletText("Assimp (Open Asset Import Library)");
    ImGui::BulletText("GLM (OpenGL Mathematics)");
    ImGui::BulletText("RapidJSON %s", RAPIDJSON_VERSION_STRING);
    ImGui::Separator();

    ImGui::Text("Licencia:");
    ImGui::TextWrapped("Este proyecto esta bajo la Licencia MIT. Consulta el repositorio para mas detalles.");
    if (ImGui::Button("Ver Licencia en GitHub"))
    {
        SDL_OpenURL("https://github.com/MarcPladellorensPerez/Game-Engine-3D-Group-5/blob/main/LICENCE.md");
    }

    ImGui::End();
}

void ModuleEditor::ResetWindowLayout()
{
    needResetLayout = true;
    showSceneWindow = true;
    showHierarchyWindow = true;
    showInspectorWindow = true;
    showConfigWindow = true;
    showConsoleWindow = true;
    showResourcesWindow = false;
    showAssetsWindow = true;
}

static void SyncGameObjectResourcesRecursive(GameObject* go)
{
    if (!go) return;
    if (ComponentMesh* mesh = go->GetComponent<ComponentMesh>())
    {
        mesh->SyncWithResource();
    }
    if (ComponentTexture* tex = go->GetComponent<ComponentTexture>())
    {
        tex->SyncWithResource();
    }
    for (GameObject* child : go->GetChildren())
    {
        SyncGameObjectResourcesRecursive(child);
    }
}

void ModuleEditor::SyncSceneComponentsWithResources()
{
    RefreshAssetsWindow();
    if (!App || !App->scene) return;
    for (GameObject* go : App->scene->GetGameObjects())
    {
        SyncGameObjectResourcesRecursive(go);
    }
}

void ModuleEditor::DrawAssetImportSettingsUI(const std::string& assetPath, bool isModal, bool* modalOpenFlag)
{
    static AssetMetadata currentMeta;
    static std::string loadedForPath = "";
    if (loadedForPath != assetPath)
    {
        currentMeta = AssetMetadata{};
        MetaManager::CreateOrLoadMeta(assetPath, currentMeta);
        loadedForPath = assetPath;
    }

    ImGui::Text("Asset: %s", assetPath.c_str());
    ImGui::Text("UID: %llu", (unsigned long long)currentMeta.uid);
    ImGui::Separator();

    if (currentMeta.type == AssetType::TEXTURE)
    {
        ImGui::Text("Texture Import Options:");
        ImGui::Checkbox("Flip Y (DirectX / OpenGL flip)", &currentMeta.texOptions.flipY);
        ImGui::Checkbox("Flip X", &currentMeta.texOptions.flipX);

        const char* filterNames[] = { "Linear", "Nearest" };
        ImGui::Combo("Filter Mode", &currentMeta.texOptions.filterMode, filterNames, IM_ARRAYSIZE(filterNames));

        const char* wrapNames[] = { "Repeat", "Clamp" };
        ImGui::Combo("Wrap Mode", &currentMeta.texOptions.wrapMode, wrapNames, IM_ARRAYSIZE(wrapNames));
    }
    else if (currentMeta.type == AssetType::MODEL)
    {
        ImGui::Text("Mesh / Model Import Options:");
        ImGui::DragFloat("Global Scale", &currentMeta.meshOptions.globalScale, 0.01f, 0.001f, 100.0f, "%.3f");

        const char* axisNames[] = { "Default", "Y-Up", "Z-Up" };
        ImGui::Combo("Axis Conversion", &currentMeta.meshOptions.axisConversion, axisNames, IM_ARRAYSIZE(axisNames));

        ImGui::Checkbox("Ignore Cameras", &currentMeta.meshOptions.ignoreCameras);
        ImGui::Checkbox("Ignore Lights", &currentMeta.meshOptions.ignoreLights);
    }
    else
    {
        ImGui::TextDisabled("No import settings available for this file type.");
        return;
    }

    ImGui::Separator();
    if (ImGui::Button("Apply", ImVec2(90, 0)))
    {
        currentMeta.optionsHash = currentMeta.GetOptionsHash();
        currentMeta.SaveToFile(MetaManager::GetMetaPath(assetPath));
        if (MetaManager::ImportAssetToLibrary(assetPath, currentMeta) && App && App->resources)
        {
            App->resources->ReloadResourcesForAsset(assetPath);
            SyncSceneComponentsWithResources();
        }
        if (assetPath == selectedAssetPath)
        {
            auto refreshed = std::make_unique<AssetMetadata>();
            if (refreshed->LoadFromFile(MetaManager::GetMetaPath(assetPath)))
            {
                selectedAssetMeta = std::move(refreshed);
            }
        }
        if (isModal && modalOpenFlag)
        {
            *modalOpenFlag = false;
            loadedForPath.clear();
            ImGui::CloseCurrentPopup();
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Revert", ImVec2(90, 0)))
    {
        currentMeta = AssetMetadata{};
        MetaManager::CreateOrLoadMeta(assetPath, currentMeta);
    }
    if (isModal && modalOpenFlag)
    {
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(90, 0)))
        {
            *modalOpenFlag = false;
            loadedForPath.clear();
            ImGui::CloseCurrentPopup();
        }
    }
}

void ModuleEditor::DrawResourcesWindow()
{
    float leftW, rightW, topH, posY, bottomH, consoleX, consoleW, consoleH, menuH, margin, displayW, displayH;
    GetEditorLayout(leftW, rightW, topH, posY, bottomH, consoleX, consoleW, consoleH, menuH, margin, displayW, displayH);

    ImGuiCond cond = needResetLayout ? ImGuiCond_Always : ImGuiCond_FirstUseEver;
    ImGui::SetNextWindowPos(ImVec2(leftW, posY), cond);
    ImGui::SetNextWindowSize(ImVec2((std::max)(400.0f, displayW - leftW - rightW), (std::max)(220.0f, bottomH)), cond);

    if (!ImGui::Begin("Resources & Reference Counting", &showResourcesWindow))
    {
        ImGui::End();
        return;
    }

    ImGui::Text("Resource Manager - Reference Counting & Memory Tracker");
    ImGui::Separator();

    if (!App || !App->resources)
    {
        ImGui::End();
        return;
    }

    const auto& resMap = App->resources->GetAllResources();
    size_t loadedCount = 0;
    for (const auto& pair : resMap)
    {
        if (pair.second && pair.second->isLoaded) loadedCount++;
    }
    ImGui::Text("Total Registered Resources: %zu  |  Loaded in VRAM: %zu", resMap.size(), loadedCount);

    if (ImGui::Button("Sync Assets & Library"))
    {
        MetaManager::ScanAssetsAndSyncLibrary();
    }
    ImGui::SameLine();
    if (ImGui::Button("Regenerate Library"))
    {
        MetaManager::RegenerateLibrary();
    }

    ImGui::Separator();

    static ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollY;
    if (ImGui::BeginTable("ResourcesTable", 6, flags, ImVec2(0, 250)))
    {
        ImGui::TableSetupColumn("Type", ImGuiTableColumnFlags_WidthFixed, 70.0f);
        ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthFixed, 140.0f);
        ImGui::TableSetupColumn("Ref Count", ImGuiTableColumnFlags_WidthFixed, 80.0f);
        ImGui::TableSetupColumn("Status", ImGuiTableColumnFlags_WidthFixed, 80.0f);
        ImGui::TableSetupColumn("UID", ImGuiTableColumnFlags_WidthFixed, 150.0f);
        ImGui::TableSetupColumn("Library Path", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableHeadersRow();

        for (const auto& pair : resMap)
        {
            const auto& res = pair.second;
            if (!res) continue;

            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            if (res->type == ResourceType::MESH) ImGui::TextColored(ImVec4(0.4f, 0.8f, 1.0f, 1.0f), "Mesh");
            else if (res->type == ResourceType::TEXTURE) ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.4f, 1.0f), "Texture");
            else ImGui::Text("Other");

            ImGui::TableNextColumn();
            ImGui::Text("%s", res->name.c_str());

            ImGui::TableNextColumn();
            if (res->referenceCount > 0)
                ImGui::TextColored(ImVec4(0.2f, 1.0f, 0.2f, 1.0f), "%u", res->referenceCount);
            else
                ImGui::TextColored(ImVec4(0.7f, 0.7f, 0.7f, 1.0f), "0");

            ImGui::TableNextColumn();
            if (res->isLoaded)
                ImGui::TextColored(ImVec4(0.2f, 1.0f, 0.2f, 1.0f), "In VRAM");
            else
                ImGui::TextColored(ImVec4(0.5f, 0.5f, 0.5f, 1.0f), "Unloaded");

            ImGui::TableNextColumn();
            ImGui::Text("%llu", (unsigned long long)res->uid);

            ImGui::TableNextColumn();
            ImGui::Text("%s", res->libraryPath.c_str());
        }
        ImGui::EndTable();
    }

    ImGui::End();
}

void ModuleEditor::DrawAssetsWindow()
{
    float leftW, rightW, topH, posY, bottomH, consoleX, consoleW, consoleH, menuH, margin, displayW, displayH;
    GetEditorLayout(leftW, rightW, topH, posY, bottomH, consoleX, consoleW, consoleH, menuH, margin, displayW, displayH);

    ImGuiCond cond = needResetLayout ? ImGuiCond_Always : ImGuiCond_FirstUseEver;
    ImGui::SetNextWindowPos(ImVec2(0.0f, displayH - consoleH), cond);
    ImGui::SetNextWindowSize(ImVec2(consoleX, consoleH), cond);
    ImGui::SetNextWindowCollapsed(false, cond);

    if (!ImGui::Begin("Assets", &showAssetsWindow))
    {
        isAssetsWindowFocused = false;
        ImGui::End();
        return;
    }
    isAssetsWindowFocused = ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows);

    if (!std::filesystem::is_directory(currentAssetsFolder))
    {
        currentAssetsFolder = "assets";
        assetsDirty = true;
    }
    if (assetsDirty) RefreshAssetEntries();

    if (ImGui::Button("Refresh")) assetsDirty = true;
    ImGui::SameLine();
    ImGui::TextDisabled("%s", currentAssetsFolder.c_str());

    // Left: folder tree
    const float treeW = (std::max)(120.0f, ImGui::GetContentRegionAvail().x * 0.25f);
    ImGui::BeginChild("AssetFolders", ImVec2(treeW, 0.0f), ImGuiChildFlags_Borders);
    DrawAssetFolderNode("assets");
    ImGui::EndChild();

    ImGui::SameLine();

    // Right: contents of the open folder
    ImGui::BeginChild("AssetFiles", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders);
    if (currentAssetsFolder != "assets")
    {
        if (ImGui::Selectable("[..]", false, ImGuiSelectableFlags_AllowDoubleClick) && ImGui::IsMouseDoubleClicked(0))
        {
            currentAssetsFolder = std::filesystem::path(currentAssetsFolder).parent_path().generic_string();
            assetsDirty = true;
        }
    }

    std::string folderToOpen;
    for (const AssetEntry& entry : assetEntries)
    {
        const char* tag = "[FILE]";
        if (entry.isDirectory) tag = "[DIR]";
        else if (entry.type == AssetType::MODEL) tag = "[MODEL]";
        else if (entry.type == AssetType::TEXTURE) tag = "[TEX]";
        else if (entry.type == AssetType::SCENE) tag = "[SCENE]";

        const std::string label = std::string(tag) + " " + entry.name + "##" + entry.path;
        if (ImGui::Selectable(label.c_str(), entry.path == selectedAssetPath, ImGuiSelectableFlags_AllowDoubleClick))
        {
            if (ImGui::IsMouseDoubleClicked(0))
            {
                if (entry.isDirectory) folderToOpen = entry.path;
                else OpenAsset(entry.path, entry.type);
            }
            else
            {
                SelectAsset(entry.path);
            }
        }

        if (!entry.isDirectory && ImGui::BeginDragDropSource())
        {
            ImGui::SetDragDropPayload("ASSET_PATH", entry.path.c_str(), entry.path.size() + 1);
            ImGui::Text("%s", entry.name.c_str());
            ImGui::EndDragDropSource();
        }

        if (!entry.isDirectory && ImGui::BeginPopupContextItem())
        {
            SelectAsset(entry.path);
            if (ImGui::MenuItem("Open")) OpenAsset(entry.path, entry.type);
            if (ImGui::MenuItem("Delete", "Delete"))
            {
                pendingDeleteAssetPath = entry.path;
                openDeleteAssetPopup = true;
            }
            ImGui::EndPopup();
        }
    }

    if (assetEntries.empty())
    {
        ImGui::TextDisabled("Empty folder");
    }
    ImGui::EndChild();

    if (!folderToOpen.empty())
    {
        currentAssetsFolder = folderToOpen;
        assetsDirty = true;
    }

    ImGui::End();
}

void ModuleEditor::DrawAssetFolderNode(const std::string& folder)
{
    const auto it = assetSubfolders.find(folder);
    const bool hasChildren = it != assetSubfolders.end() && !it->second.empty();

    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth;
    if (folder == "assets") flags |= ImGuiTreeNodeFlags_DefaultOpen;
    if (folder == currentAssetsFolder) flags |= ImGuiTreeNodeFlags_Selected;
    if (!hasChildren) flags |= ImGuiTreeNodeFlags_Leaf;

    const bool open = ImGui::TreeNodeEx(folder.c_str(), flags, "%s", std::filesystem::path(folder).filename().string().c_str());
    if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen() && folder != currentAssetsFolder)
    {
        currentAssetsFolder = folder;
        assetsDirty = true;
    }

    if (open)
    {
        if (hasChildren)
        {
            for (const std::string& child : it->second)
            {
                DrawAssetFolderNode(child);
            }
        }
        ImGui::TreePop();
    }
}

void ModuleEditor::RefreshAssetEntries()
{
    namespace fs = std::filesystem;
    assetsDirty = false;
    assetEntries.clear();
    assetSubfolders.clear();

    if (!fs::is_directory("assets")) return;

    std::error_code ec;
    for (const auto& entry : fs::recursive_directory_iterator("assets", ec))
    {
        if (entry.is_directory())
        {
            assetSubfolders[entry.path().parent_path().generic_string()].push_back(entry.path().generic_string());
        }
    }
    for (auto& [folder, children] : assetSubfolders)
    {
        std::sort(children.begin(), children.end());
    }

    for (const auto& entry : fs::directory_iterator(currentAssetsFolder, ec))
    {
        const std::string path = entry.path().generic_string();
        if (!entry.is_directory() && entry.path().extension() == ".meta") continue;

        AssetEntry asset;
        asset.path = path;
        asset.name = entry.path().filename().string();
        asset.isDirectory = entry.is_directory();
        asset.type = asset.isDirectory ? AssetType::UNKNOWN : MetaManager::DetectAssetType(path);
        assetEntries.push_back(std::move(asset));
    }

    // Folders first, then files by name
    std::sort(assetEntries.begin(), assetEntries.end(), [](const AssetEntry& a, const AssetEntry& b) {
        if (a.isDirectory != b.isDirectory) return a.isDirectory;
        return a.name < b.name;
    });

    if (!selectedAssetPath.empty() && !fs::exists(selectedAssetPath))
    {
        SelectAsset("");
    }
}

void ModuleEditor::SelectAsset(const std::string& path)
{
    selectedAssetPath = path;
    selectedAssetMeta.reset();

    if (path.empty()) return;

    // The inspector shows the asset while no GameObject is selected
    if (App && App->scene) App->scene->SetSelectedGameObject(nullptr);

    auto meta = std::make_unique<AssetMetadata>();
    if (meta->LoadFromFile(MetaManager::GetMetaPath(path)))
    {
        selectedAssetMeta = std::move(meta);
    }
}

void ModuleEditor::OpenAsset(const std::string& path, AssetType type)
{
    if (!App || !App->scene) return;

    switch (type)
    {
    case AssetType::MODEL:
        LoadModelDirect(path);
        break;
    case AssetType::SCENE:
        RequestSceneFileAction(SceneFileAction::OpenScene, path);
        break;
    case AssetType::TEXTURE:
        App->scene->ApplyTextureToSelected(path);
        break;
    default:
        LOG("[Assets] '%s' cannot be opened in the editor", path.c_str());
        break;
    }
}

bool ModuleEditor::IsAssetInUse(const std::string& path) const
{
    const std::string normalized = std::filesystem::path(path).lexically_normal().generic_string();
    if (!App || !App->resources) return false;
    for (const auto& [uid, res] : App->resources->GetAllResources())
    {
        if (!res || res->referenceCount == 0 || res->assetsPath.empty()) continue;
        if (std::filesystem::path(res->assetsPath).lexically_normal().generic_string() == normalized) return true;
    }
    return false;
}

void ModuleEditor::DrawAssetInspector()
{
    namespace fs = std::filesystem;
    const fs::path path(selectedAssetPath);

    ImGui::Text("%s", path.filename().string().c_str());
    ImGui::Separator();

    if (ImGui::CollapsingHeader("Asset", ImGuiTreeNodeFlags_DefaultOpen))
    {
        const AssetType type = MetaManager::DetectAssetType(selectedAssetPath);
        const char* typeName = "Other";
        if (type == AssetType::MODEL) typeName = "Model";
        else if (type == AssetType::TEXTURE) typeName = "Texture";
        else if (type == AssetType::SCENE) typeName = "Scene";

        std::error_code ec;
        const uintmax_t size = fs::file_size(path, ec);

        ImGui::Text("Path: %s", selectedAssetPath.c_str());
        ImGui::Text("Type: %s", typeName);
        if (!ec) ImGui::Text("Size: %.1f KB", static_cast<double>(size) / 1024.0);
        ImGui::Text("In use: %s", IsAssetInUse(selectedAssetPath) ? "Yes" : "No");
    }

    if (selectedAssetMeta && ImGui::CollapsingHeader("Library", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::Text("UID: %llu", static_cast<unsigned long long>(selectedAssetMeta->uid));
        ImGui::Text("Generated files:");
        for (const std::string& file : selectedAssetMeta->generatedFiles)
        {
            ImGui::BulletText("%s", file.c_str());
        }
    }

    if (ImGui::CollapsingHeader("Import Settings", ImGuiTreeNodeFlags_DefaultOpen))
    {
        DrawAssetImportSettingsUI(selectedAssetPath, false);
    }
}

void ModuleEditor::DrawDeleteAssetModal()
{
    if (openDeleteAssetPopup)
    {
        ImGui::OpenPopup("Delete Asset##Assets");
        openDeleteAssetPopup = false;
    }

    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (ImGui::BeginPopupModal("Delete Asset##Assets", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        const bool inUse = IsAssetInUse(pendingDeleteAssetPath);
        ImGui::Text("Delete '%s'?", pendingDeleteAssetPath.c_str());
        ImGui::Text("The file, its .meta and its Library files will be removed. This cannot be undone.");
        if (inUse)
        {
            ImGui::TextColored(ImVec4(1.0f, 0.5f, 0.3f, 1.0f), "The asset is used in the scene. Remove it from the scene first.");
        }
        ImGui::Spacing();

        ImGui::BeginDisabled(inUse);
        if (ImGui::Button("Delete", ImVec2(100, 0)))
        {
            MetaManager::DeleteAsset(pendingDeleteAssetPath);
            if (pendingDeleteAssetPath == selectedAssetPath) SelectAsset("");
            pendingDeleteAssetPath.clear();
            assetsDirty = true;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(100, 0)))
        {
            pendingDeleteAssetPath.clear();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}
