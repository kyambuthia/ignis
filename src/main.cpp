#include <SDL3/SDL.h>
#include "renderer.hpp"
#include "water_sim.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iostream>

int main()
{
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::cerr << "SDL_Init failed: " << SDL_GetError() << std::endl;
        return 1;
    }

    constexpr int WIDTH  = 960;
    constexpr int HEIGHT = 720;

    SDL_Window* window = SDL_CreateWindow(
        "Ignis Water Sim", WIDTH, HEIGHT,
        SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE);

    if (!window) {
        std::cerr << "SDL_CreateWindow failed: " << SDL_GetError() << std::endl;
        SDL_Quit();
        return 1;
    }

    Renderer renderer;
    try {
        renderer.init(window, WIDTH, HEIGHT);
    } catch (const std::exception& e) {
        std::cerr << "Renderer init failed: " << e.what() << std::endl;
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    WaterSim sim;

    bool running = true;
    float simTime = 0.0f;
    float brushRadius = 0.045f;
    float prevCursorU = -1.0f;
    float prevCursorV = -1.0f;
    uint64_t lastTicks = SDL_GetTicksNS();
    uint64_t lastTitleTicks = 0;

    while (running) {
        uint64_t nowTicks = SDL_GetTicksNS();
        float dt = static_cast<float>(nowTicks - lastTicks) / 1e9f;
        lastTicks = nowTicks;
        dt = std::clamp(dt, 0.001f, 0.05f);
        simTime += dt;

        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT) {
                running = false;
            } else if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) {
                switch (event.key.key) {
                    case SDLK_ESCAPE:
                        running = false;
                        break;
                    case SDLK_SPACE:
                        sim.applySplash(sim.boat().x, sim.boat().y, 0.055f, -0.18f);
                        break;
                    case SDLK_R:
                        sim.toggleRain();
                        break;
                    case SDLK_1:
                        sim.loadPreset(0);
                        break;
                    case SDLK_2:
                        sim.loadPreset(1);
                        break;
                    case SDLK_3:
                        sim.loadPreset(2);
                        break;
                    case SDLK_C:
                        sim.loadPreset(sim.presetIndex() + 1);
                        break;
                    default:
                        break;
                }
            } else if (event.type == SDL_EVENT_MOUSE_WHEEL) {
                brushRadius = std::clamp(brushRadius + event.wheel.y * 0.006f, 0.015f, 0.14f);
            } else if (event.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED) {
                renderer.requestResize();
            }
        }

        // Keyboard boat controls
        const bool* keys = SDL_GetKeyboardState(nullptr);
        PlayerInput input;
        input.forward  = keys[SDL_SCANCODE_W] || keys[SDL_SCANCODE_UP];
        input.backward = keys[SDL_SCANCODE_S] || keys[SDL_SCANCODE_DOWN];
        input.left     = keys[SDL_SCANCODE_A] || keys[SDL_SCANCODE_LEFT];
        input.right    = keys[SDL_SCANCODE_D] || keys[SDL_SCANCODE_RIGHT];

        // Mouse interaction
        int winW = 1, winH = 1;
        SDL_GetWindowSize(window, &winW, &winH);
        float mouseX = -1.0f, mouseY = -1.0f;
        SDL_MouseButtonFlags mouseButtons = SDL_GetMouseState(&mouseX, &mouseY);
        float cursorU = (winW > 0) ? (mouseX / static_cast<float>(winW)) : -1.0f;
        float cursorV = (winH > 0) ? (mouseY / static_cast<float>(winH)) : -1.0f;
        bool cursorInside = (cursorU >= 0.0f && cursorU <= 1.0f && cursorV >= 0.0f && cursorV <= 1.0f);

        bool shiftHeld = (SDL_GetModState() & SDL_KMOD_SHIFT) != 0;
        BrushTool tool = BrushTool::Splash;
        if (mouseButtons & SDL_BUTTON_RMASK) {
            tool = BrushTool::RaiseTerrain;
        } else if ((mouseButtons & SDL_BUTTON_MMASK) || (shiftHeld && (mouseButtons & SDL_BUTTON_LMASK))) {
            tool = BrushTool::CarveTerrain;
        } else if (shiftHeld) {
            tool = BrushTool::CarveTerrain;
        }

        if (cursorInside) {
            if (mouseButtons & SDL_BUTTON_RMASK) {
                sim.sculptTerrain(cursorU, cursorV, brushRadius, 0.75f * dt);
            } else if ((mouseButtons & SDL_BUTTON_MMASK) || (shiftHeld && (mouseButtons & SDL_BUTTON_LMASK))) {
                sim.sculptTerrain(cursorU, cursorV, brushRadius, -0.85f * dt);
            } else if (mouseButtons & SDL_BUTTON_LMASK) {
                if (prevCursorU >= 0.0f) {
                    sim.stirWater(cursorU, cursorV, prevCursorU, prevCursorV, brushRadius);
                } else {
                    sim.applySplash(cursorU, cursorV, brushRadius, -0.06f);
                }
            }
            prevCursorU = cursorU;
            prevCursorV = cursorV;
        } else {
            prevCursorU = -1.0f;
            prevCursorV = -1.0f;
        }

        sim.step(dt, input);

        // Update window title ~5 times/sec
        if (nowTicks - lastTitleTicks > 200000000ull) {
            lastTitleTicks = nowTicks;
            char title[256];
            std::snprintf(
                title, sizeof(title),
                "Ignis Water Sim | Score: %d | Map: %s | Rain: %s | WASD: Boat | LMB: Splash | RMB: Sand | Shift+LMB: Carve | Space: Drop | R: Rain | 1-3: Maps",
                sim.score(), sim.presetName(), sim.isRainEnabled() ? "ON" : "OFF");
            SDL_SetWindowTitle(window, title);
        }

        int pixW = WIDTH, pixH = HEIGHT;
        SDL_GetWindowSizeInPixels(window, &pixW, &pixH);

        const BoatState& b = sim.boat();
        WaterPushConstants push{};
        push.resolution[0] = static_cast<float>(pixW);
        push.resolution[1] = static_cast<float>(pixH);
        push.boatPos[0]    = b.x;
        push.boatPos[1]    = b.y;
        push.boatDir[0]    = std::cos(b.angle);
        push.boatDir[1]    = std::sin(b.angle);
        push.buoyPos[0]    = sim.buoyX();
        push.buoyPos[1]    = sim.buoyY();
        push.cursorPos[0]  = cursorInside ? cursorU : -1.0f;
        push.cursorPos[1]  = cursorInside ? cursorV : -1.0f;
        push.time          = simTime;
        push.boatSpeed     = b.speed;
        push.brushRadius   = brushRadius;
        push.cursorMode    = static_cast<float>(static_cast<int>(tool));

        if (!renderer.draw(sim, push)) {
            std::cerr << "[Ignis] Renderer stopped: unrecoverable draw failure." << std::endl;
            running = false;
        }
    }

    renderer.destroy();
    SDL_DestroyWindow(window);
    SDL_Quit();

    return 0;
}
