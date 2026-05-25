#include <SDL3/SDL.h>
#include "renderer.hpp"

#include <cstdlib>
#include <iostream>

int main()
{
    // --- Init SDL3 ---
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::cerr << "SDL_Init failed: " << SDL_GetError() << std::endl;
        return 1;
    }

    // --- Window ---
    constexpr int WIDTH  = 800;
    constexpr int HEIGHT = 600;

    SDL_Window* window = SDL_CreateWindow(
        "Ignis", WIDTH, HEIGHT,
        SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE);

    if (!window) {
        std::cerr << "SDL_CreateWindow failed: " << SDL_GetError() << std::endl;
        SDL_Quit();
        return 1;
    }

    // --- Renderer ---
    Renderer renderer;
    try {
        renderer.init(window, WIDTH, HEIGHT);
    } catch (const std::exception& e) {
        std::cerr << "Renderer init failed: " << e.what() << std::endl;
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    // --- Main loop ---
    bool running = true;
    while (running) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT) {
                running = false;
            }
            if (event.type == SDL_EVENT_KEY_DOWN) {
                if (event.key.key == SDLK_ESCAPE)
                    running = false;
            }
            if (event.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED) {
                // Swapchain recreation will be triggered in draw()
            }
        }

        if (!renderer.draw()) {
            // Swapchain out of date — recreate (skip this frame)
            continue;
        }
    }

    // --- Cleanup ---
    renderer.destroy();
    SDL_DestroyWindow(window);
    SDL_Quit();

    return 0;
}
