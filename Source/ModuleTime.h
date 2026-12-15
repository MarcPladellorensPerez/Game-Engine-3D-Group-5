#pragma once
#include "Module.h"
#include <cstdint>

// Two clocks: the real clock never stops, the game clock only runs while playing
class ModuleTime : public Module
{
public:
    ModuleTime();
    virtual ~ModuleTime();

    bool Init() override;
    UpdateStatus PreUpdate() override;

    void Play();
    void Pause();
    void Resume();
    void Stop();
    void Step();

    bool IsPlaying() const { return playing; }
    bool IsPaused() const { return paused; }

    // Game clock
    uint64_t GetFrameCount() const { return frameCount; }
    float GetTime() const { return gameTime; }
    float GetDeltaTime() const { return gameDeltaTime; }
    float GetTimeScale() const { return timeScale; }
    void SetTimeScale(float scale);

    // Real clock
    float GetRealTimeSinceStartup() const { return realTime; }
    float GetRealDeltaTime() const { return realDeltaTime; }

    static constexpr float MinTimeScale = 0.1f;
    static constexpr float MaxTimeScale = 4.0f;

private:
    uint64_t lastCounter = 0;
    uint64_t frameCount = 0;

    float realTime = 0.0f;
    float realDeltaTime = 0.0f;

    float gameTime = 0.0f;
    float gameDeltaTime = 0.0f;
    float timeScale = 1.0f;

    bool playing = false;
    bool paused = false;
    bool stepRequested = false;
};
