#pragma once
#include "Module.h"
#include <vector>
#include <string>
#include <memory>
#include <map>
#include <glm/glm.hpp>
#include <imgui.h>

class EditorCommand;
class GameObject;
struct AssetMetadata;
enum class AssetType;

class ModuleEditor : public Module
{
public:
    ModuleEditor();
    virtual ~ModuleEditor();

    bool Init() override;
    UpdateStatus PreUpdate() override;
    UpdateStatus Update() override;
    UpdateStatus PostUpdate() override;
    bool CleanUp() override;

    void AddLog(const char* fmt, ...);
    void ClearLog();

    void ExecuteCommand(EditorCommand* cmd, bool execute = true);
    bool Undo();
    bool Redo();
    bool CanUndo() const;
    bool CanRedo() const;
    std::string GetUndoCommandName() const;
    std::string GetRedoCommandName() const;
    void ClearHistory();

    void DeleteSelectedGameObject();
    void DuplicateSelectedGameObject();
    void CopySelectedGameObject();
    void PasteGameObject();
    void CutSelectedGameObject();
    GameObject* CreatePrimitive(const std::string& type, GameObject* parent = nullptr);
    GameObject* CreateEmptyGameObject(GameObject* parent = nullptr);
    GameObject* CreateCameraGameObject(GameObject* parent = nullptr);

    // Drag & Drop / Model Import
    enum class DragDropAction { Ask, Replace, Add };
    DragDropAction dragDropAction = DragDropAction::Ask;

    void PromptLoadModel(const std::string& path);
    void LoadModelDirect(const std::string& path);
    void ClearSceneAndLoadModel(const std::string& path);
    void ClearScene();
    void ResetWindowLayout();
    void SyncSceneComponentsWithResources();

    // Scene files. Actions that would discard unsaved changes ask first
    enum class SceneFileAction { None, NewScene, OpenScene, Quit };
    void RequestSceneFileAction(SceneFileAction action, const std::string& path = "");
    void SaveCurrentScene();
    bool RequestQuit();

    // Play mode
    void StartPlay();
    void StopPlay();

    // Assets window
    const std::string& GetSelectedAssetPath() const { return selectedAssetPath; }
    const std::string& GetCurrentAssetsFolder() const { return currentAssetsFolder; }
    void RefreshAssetsWindow() { assetsDirty = true; }

    bool IsSceneWindowHovered() const { return isSceneWindowHovered; }
    bool IsSceneWindowFocused() const { return isSceneWindowFocused; }
    bool IsSceneWindowOpen() const { return showSceneWindow; }

private:
    void HandleShortcuts();
    void ProcessPendingActions();

    void DrawMainMenuBar();
    void DrawSceneWindow();
    void DrawConfigurationWindow();
    void DrawConsoleWindow();
    void DrawHierarchyWindow();
    void DrawInspectorWindow();
    void DrawResourcesWindow();
    void DrawAboutWindow();
    void DrawImportModelModal();
    void DrawSceneFileModals();
    void DrawPlayToolbar();
    void DrawAssetsWindow();
    void DrawAssetFolderNode(const std::string& folder);
    void DrawAssetInspector();
    void DrawAssetImportSettingsUI(const std::string& assetPath, bool isModal, bool* modalOpenFlag = nullptr);
    void DrawDeleteAssetModal();
    void RefreshAssetEntries();
    void SelectAsset(const std::string& path);
    void OpenAsset(const std::string& path, AssetType type);
    bool IsAssetInUse(const std::string& path) const;
    void RunSceneFileAction(SceneFileAction action, const std::string& path);

    bool showSceneWindow = true;
    bool isSceneWindowHovered = false;
    bool isSceneWindowFocused = false;
    bool showConfigWindow = true;
    bool showAboutWindow = false;
    bool needResetLayout = true;
    bool showConsoleWindow = true;
    bool showHierarchyWindow = true;
    bool showInspectorWindow = true;
    bool showResourcesWindow = false;
    bool showAssetsWindow = true;
    bool isAssetsWindowFocused = false;

    // Track display size to auto-relayout on window resize
    float lastDisplayW = 0.0f;
    float lastDisplayH = 0.0f;

    // Drag & Drop Modal state
    std::string pendingDroppedModelPath = "";
    bool showImportModelModal = false;

    // Scene file popups
    SceneFileAction pendingSceneFileAction = SceneFileAction::None;
    std::string pendingScenePath;
    bool openUnsavedChangesPopup = false;
    bool openSaveAsPopup = false;
    bool openOpenScenePopup = false;
    bool quitConfirmed = false;
    char saveAsName[128] = "NewScene";

    // Assets window state. Directory contents are cached and only re-read when something changes
    struct AssetEntry
    {
        std::string path;
        std::string name;
        bool isDirectory = false;
        AssetType type;
    };
    std::string currentAssetsFolder = "assets";
    std::string selectedAssetPath;
    std::vector<AssetEntry> assetEntries;
    std::map<std::string, std::vector<std::string>> assetSubfolders;
    bool assetsDirty = true;
    std::unique_ptr<AssetMetadata> selectedAssetMeta;
    std::string pendingDeleteAssetPath;
    bool openDeleteAssetPopup = false;

    // Hierarchy & Inspector
    void DrawGameObjectNode(GameObject* go);
    void RequestReparent(GameObject* go, GameObject* newParent);

    std::vector<std::unique_ptr<EditorCommand>> undoStack;
    std::vector<std::unique_ptr<EditorCommand>> redoStack;
    size_t maxHistorySize = 50;

    GameObject* clipboardGameObject = nullptr;
    GameObject* pendingDeleteTarget = nullptr;
    GameObject* pendingDuplicateTarget = nullptr;
    bool pendingPaste = false;
    GameObject* pendingPasteTarget = nullptr;
    GameObject* pendingReparentObject = nullptr;
    GameObject* pendingReparentParent = nullptr;
    GameObject* pendingRevealInHierarchy = nullptr;

    // Scene transform gizmo state
    int gizmoOperation = 7; // ImGuizmo::TRANSLATE
    bool gizmoWorldMode = false;
    bool wasUsingGizmo = false;
    GameObject* gizmoTargetGO = nullptr;
    glm::vec3 gizmoStartPos{0.0f};
    glm::vec3 gizmoStartRot{0.0f};
    glm::vec3 gizmoStartScale{1.0f};

    // Configuration / Performance stats
    std::vector<float> fpsLog;
    std::vector<float> msLog;

    // Console
    ImGuiTextBuffer logBuffer;
    ImVector<int> logLineOffsets;
    ImGuiTextFilter logFilter;
    bool logAutoScroll = true;
};
