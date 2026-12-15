#include "ModuleTime.h"
#include <SDL3/SDL.h>
#include <algorithm>

ModuleTime::ModuleTime() {}
ModuleTime::~ModuleTime() {}

bool ModuleTime::Init()
{
    lastCounter = SDL_GetPerformanceCounter();
    return true;
}

UpdateStatus ModuleTime::PreUpdate()
{
    const uint64_t now = SDL_GetPerformanceCounter();
    realDeltaTime = static_cast<float>(now - lastCounter) / static_cast<float>(SDL_GetPerformanceFrequency());
    lastCounter = now;

    // Avoid huge jumps after a breakpoint or a window drag
    realDeltaTime = (std::min)(realDeltaTime, 0.1f);
    realTime += realDeltaTime;
    ++frameCount;

    gameDeltaTime = 0.0f;
    if (playing && (!paused || stepRequested))
    {
        gameDeltaTime = realDeltaTime * timeScale;
        gameTime += gameDeltaTime;
        stepRequested = false;
    }

    return UPDATE_CONTINUE;
}

void ModuleTime::Play()
{
    playing = true;
    paused = false;
    gameTime = 0.0f;
    LOG("[Time] Play");
}

void ModuleTime::Pause()
{
    if (!playing) return;
    paused = true;
    LOG("[Time] Pause");
}

void ModuleTime::Resume()
{
    if (!playing) return;
    paused = false;
    LOG("[Time] Resume");
}

void ModuleTime::Stop()
{
    playing = false;
    paused = false;
    stepRequested = false;
    gameTime = 0.0f;
    gameDeltaTime = 0.0f;
    LOG("[Time] Stop");
}

void ModuleTime::Step()
{
    // Advances a single frame and stays paused
    if (!playing) return;
    paused = true;
    stepRequested = true;
}

void ModuleTime::SetTimeScale(float scale)
{
    timeScale = std::clamp(scale, MinTimeScale, MaxTimeScale);
}
