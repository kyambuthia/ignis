#include <SDL3/SDL.h>
#include "renderer.hpp"
#include "water_sim.hpp"
#include "math3d.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iostream>

namespace {

constexpr float kHeightScale = 0.45f;
constexpr float kWaterPlaneY = 0.44f * kHeightScale;

// Intersect a screen-space mouse ray with the horizontal water plane y = kWaterPlaneY.
bool screenToWaterUV(float mouseX, float mouseY, float winW, float winH,
                     const Vec3& eye, const Vec3& target, const Vec3& up,
                     float fovYRad, float aspect,
                     float& outU, float& outV)
{
    if (winW <= 0.0f || winH <= 0.0f) return false;
    float ndcX = (2.0f * mouseX / winW) - 1.0f;
    float ndcY = (2.0f * mouseY / winH) - 1.0f;

    Vec3 fwd   = normalize(target - eye);
    Vec3 right = normalize(cross(fwd, up));
    Vec3 camUp = cross(right, fwd);

    float tanHalf = std::tan(fovYRad * 0.5f);
    // Note: Vulkan screen Y+ is down, so negate ndcY along camUp
    Vec3 rayDir = normalize(fwd + right * (ndcX * aspect * tanHalf) - camUp * (ndcY * tanHalf));

    if (std::abs(rayDir.y) < 1e-5f) return false;
    float t = (kWaterPlaneY - eye.y) / rayDir.y;
    if (t <= 0.0f) return false;

    Vec3 hit = eye + rayDir * t;
    outU = (hit.x / 2.6666667f) + 0.5f;
    outV = (hit.z / 2.0f) + 0.5f;
    return (outU >= 0.0f && outU <= 1.0f && outV >= 0.0f && outV <= 1.0f);
}

Vec3 uvToWorld(float u, float v, float height)
{
    return {(u - 0.5f) * 2.6666667f, height * kHeightScale, (v - 0.5f) * 2.0f};
}

} // namespace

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
    int cameraMode = 0; // 0 = 3D Overview, 1 = 3D Chase Cam, 2 = Top-Down
    float overviewYaw = 0.0f;

    Vec3 chaseEye{0.0f, 1.0f, 1.0f};
    Vec3 chaseTarget{0.0f, 0.2f, 0.0f};
    bool chaseInit = false;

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
                        sim.emitSprayBurst(sim.boat().x, sim.boat().y, sim.boat().heave, 36, 0.55f);
                        break;
                    case SDLK_R:
                        sim.toggleRain();
                        break;
                    case SDLK_V:
                        cameraMode = (cameraMode + 1) % 3;
                        chaseInit = false;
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

        const bool* keys = SDL_GetKeyboardState(nullptr);
        PlayerInput input;
        input.forward  = keys[SDL_SCANCODE_W] || keys[SDL_SCANCODE_UP];
        input.backward = keys[SDL_SCANCODE_S] || keys[SDL_SCANCODE_DOWN];
        input.left     = keys[SDL_SCANCODE_A] || keys[SDL_SCANCODE_LEFT];
        input.right    = keys[SDL_SCANCODE_D] || keys[SDL_SCANCODE_RIGHT];

        sim.step(dt, input);

        int winW = 1, winH = 1;
        SDL_GetWindowSize(window, &winW, &winH);
        int pixW = WIDTH, pixH = HEIGHT;
        SDL_GetWindowSizeInPixels(window, &pixW, &pixH);
        float aspect = static_cast<float>(pixW) / static_cast<float>(std::max(pixH, 1));
        constexpr float fovYRad = 0.78539816f; // 45 deg

        const BoatState& b = sim.boat();
        Vec3 boatWorld = uvToWorld(b.x, b.y, b.heave);

        Vec3 camEye, camTarget, camUp{0.0f, 1.0f, 0.0f};
        if (keys[SDL_SCANCODE_Q]) overviewYaw -= 1.25f * dt;
        if (keys[SDL_SCANCODE_E]) overviewYaw += 1.25f * dt;

        if (cameraMode == 0) {
            // 3D Overview (orbitable with Q/E)
            camEye    = {1.72f * std::sin(overviewYaw), 1.68f, 1.72f * std::cos(overviewYaw)};
            camTarget = {0.0f, 0.14f, 0.04f};
        } else if (cameraMode == 1) {
            // 3D Chase Cam behind boat
            float fx = std::cos(b.angle);
            float fz = std::sin(b.angle);
            Vec3 desiredEye    = boatWorld - Vec3{fx * 0.65f, -0.34f, fz * 0.65f};
            Vec3 desiredTarget = boatWorld + Vec3{fx * 0.35f,  0.05f, fz * 0.35f};
            if (!chaseInit) {
                chaseEye    = desiredEye;
                chaseTarget = desiredTarget;
                chaseInit   = true;
            } else {
                float camBlend = 1.0f - std::exp(-6.5f * dt);
                chaseEye    = chaseEye + (desiredEye - chaseEye) * camBlend;
                chaseTarget = chaseTarget + (desiredTarget - chaseTarget) * camBlend;
            }
            camEye    = chaseEye;
            camTarget = chaseTarget;
        } else {
            // Top-Down
            camEye    = {0.0f, 2.45f, 0.05f};
            camTarget = {0.0f, 0.15f, 0.0f};
            camUp     = {0.0f, 0.0f, -1.0f};
        }

        Mat4 view = Mat4::lookAt(camEye, camTarget, camUp);
        Mat4 proj = Mat4::perspective(fovYRad, aspect, 0.05f, 20.0f);
        Mat4 viewProj = Mat4::mul(proj, view);

        // Mouse picking onto water plane
        float mouseX = -1.0f, mouseY = -1.0f;
        SDL_MouseButtonFlags mouseButtons = SDL_GetMouseState(&mouseX, &mouseY);
        float cursorU = -1.0f, cursorV = -1.0f;
        bool cursorInside = screenToWaterUV(
            mouseX, mouseY, static_cast<float>(winW), static_cast<float>(winH),
            camEye, camTarget, camUp, fovYRad, aspect, cursorU, cursorV);

        bool shiftHeld = (SDL_GetModState() & SDL_KMOD_SHIFT) != 0;
        BrushTool tool = BrushTool::Splash;
        if (mouseButtons & SDL_BUTTON_RMASK) {
            tool = BrushTool::RaiseTerrain;
        } else if ((mouseButtons & SDL_BUTTON_MMASK) || (shiftHeld && (mouseButtons & SDL_BUTTON_LMASK)) || shiftHeld) {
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

        // Boat 3D transform: Translate * Yaw * Pitch * Roll * Scale
        Mat4 boatModel = Mat4::translate(boatWorld + Vec3{0.0f, 0.008f, 0.0f});
        boatModel = Mat4::mul(boatModel, Mat4::rotateY(-b.angle));
        boatModel = Mat4::mul(boatModel, Mat4::rotateZ(b.pitch));
        boatModel = Mat4::mul(boatModel, Mat4::rotateX(b.roll));
        boatModel = Mat4::mul(boatModel, Mat4::scale(0.048f));

        // Buoy 3D transform
        float buoyH = sim.sampleSurface(sim.buoyX(), sim.buoyY());
        Vec3 buoyWorld = uvToWorld(sim.buoyX(), sim.buoyY(), buoyH);
        Mat4 buoyModel = Mat4::translate(buoyWorld + Vec3{0.0f, 0.006f + 0.004f * std::sin(simTime * 3.5f), 0.0f});
        buoyModel = Mat4::mul(buoyModel, Mat4::rotateZ(0.10f * std::sin(simTime * 2.4f)));
        buoyModel = Mat4::mul(buoyModel, Mat4::rotateX(0.08f * std::cos(simTime * 1.9f)));
        buoyModel = Mat4::mul(buoyModel, Mat4::scale(0.036f));

        // Billboard barge 3D transform
        const BargeState& bg = sim.barge();
        Vec3 bargeWorld = uvToWorld(bg.x, bg.y, bg.heave);
        Mat4 bargeModel = Mat4::translate(bargeWorld + Vec3{0.0f, 0.006f, 0.0f});
        bargeModel = Mat4::mul(bargeModel, Mat4::rotateY(-bg.angle));
        bargeModel = Mat4::mul(bargeModel, Mat4::rotateZ(bg.pitch));
        bargeModel = Mat4::mul(bargeModel, Mat4::rotateX(bg.roll));
        bargeModel = Mat4::mul(bargeModel, Mat4::scale(0.068f));

        // F1 Overhead Gantry Arch positioned across the main channel
        float gx = sim.gantryX();
        float gy = sim.gantryY();
        Vec3 gantryWorld = uvToWorld(gx, gy, kWaterPlaneY / kHeightScale);
        Mat4 gantryModel = Mat4::translate(gantryWorld);
        gantryModel = Mat4::mul(gantryModel, Mat4::rotateY(0.28f));
        gantryModel = Mat4::mul(gantryModel, Mat4::scale(0.072f));

        WaterPushConstants waterPush{};
        waterPush.viewProj      = viewProj;
        waterPush.cursorInfo[0] = cursorInside ? cursorU : -1.0f;
        waterPush.cursorInfo[1] = cursorInside ? cursorV : -1.0f;
        waterPush.cursorInfo[2] = brushRadius;
        waterPush.cursorInfo[3] = static_cast<float>(static_cast<int>(tool));
        waterPush.params[0]     = simTime;
        waterPush.params[1]     = static_cast<float>(WaterSim::GRID_W);
        waterPush.params[2]     = static_cast<float>(WaterSim::GRID_H);
        waterPush.params[3]     = kHeightScale;

        if (nowTicks - lastTitleTicks > 200000000ull) {
            lastTitleTicks = nowTicks;
            const char* camNames[] = {"3D Overview", "3D Chase", "Top-Down"};
            char title[256];
            std::snprintf(
                title, sizeof(title),
                "Ignis 3D | Score: %d | Laps: %d | Map: %s | Cam (V): %s | Q/E: Orbit | Rain (R): %s | WASD: Boat | Space: Splash",
                sim.score(), sim.laps(), sim.presetName(), camNames[cameraMode], sim.isRainEnabled() ? "ON" : "OFF");
            SDL_SetWindowTitle(window, title);
        }

        Vec3 fwd = normalize(camTarget - camEye);
        Vec3 camRight = normalize(cross(fwd, camUp));
        Vec3 camTrueUp = cross(camRight, fwd);
        if (!renderer.draw(sim, waterPush, boatModel, buoyModel, bargeModel, gantryModel, camRight, camTrueUp)) {
            std::cerr << "[Ignis] Renderer stopped: unrecoverable draw failure." << std::endl;
            running = false;
        }
    }

    renderer.destroy();
    SDL_DestroyWindow(window);
    SDL_Quit();

    return 0;
}
