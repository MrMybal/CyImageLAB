#include "desktop.hpp"
#include <cyimagelab/ui/workspace.hpp>
#include <cyimagelab/version.hpp>
#include <cyui/CyUI.h>
#include <SDL.h>
#include <SDL_opengl.h>
#include <imgui_impl_sdl2.h>
#include <imgui_impl_opengl3.h>
#include <iostream>

namespace app = cyimagelab::app;
namespace fs = std::filesystem;

int main(int argc, char** argv) {
    SDL_Window* window = nullptr;
    SDL_GLContext context = nullptr;
    bool imgui = false, backend_window = false, backend_renderer = false;
    const auto cleanup = [&] {
        if (backend_renderer) ImGui_ImplOpenGL3_Shutdown();
        if (backend_window) ImGui_ImplSDL2_Shutdown();
        if (imgui) ImGui::DestroyContext();
        if (context) SDL_GL_DeleteContext(context);
        if (window) SDL_DestroyWindow(window);
        SDL_Quit();
    };
    try {
        fs::path config, source;
        std::string updated_from;
        bool smoke = false;
        for (int i = 1; i < argc; ++i) {
            const std::string_view argument = argv[i];
            if (argument == "--version") { std::cout << "CyImageLab " CYIMAGELAB_VERSION "\n"; return 0; }
            if (argument == "--config" && i + 1 < argc) config = app::utf8_path(argv[++i]);
            else if (argument == "--cy-updated-from" && i + 1 < argc) updated_from = argv[++i];
            else if (argument == "--smoke-test") smoke = true;
            else if (!argument.starts_with("--") && source.empty()) source = app::utf8_path(argument);
            else throw std::runtime_error("Usage: CyImageLab [--config FILE] [--cy-updated-from VERSION] [--smoke-test] [IMAGE]");
        }
        app::Installer installer;
        auto startup = installer.startup();
        if (startup && startup->code == 103 && installer.show_window(true, startup->message)) return 0;
        const auto configuration = app::load_config(config);
        if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) != 0) throw std::runtime_error(SDL_GetError());
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
        SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
        window = SDL_CreateWindow("CyImageLab", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 1440, 900,
                                  SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
        if (!window) throw std::runtime_error(SDL_GetError());
        SDL_SetWindowMinimumSize(window, 620, 500);
        context = SDL_GL_CreateContext(window);
        if (!context) throw std::runtime_error(SDL_GetError());
        SDL_GL_MakeCurrent(window, context);
        SDL_GL_SetSwapInterval(smoke ? 0 : 1);
        IMGUI_CHECKVERSION();
        ImGui::CreateContext(); imgui = true;
        ImGui::GetIO().IniFilename = nullptr;
        backend_window = ImGui_ImplSDL2_InitForOpenGL(window, context);
        backend_renderer = ImGui_ImplOpenGL3_Init("#version 330 core");
        if (!backend_window || !backend_renderer) throw std::runtime_error("Could not initialize the SDL/OpenGL viewer.");
        cyui::Config style;
        cyui::apply(style);
        cyui::loadFonts();
        cyimagelab::ui::register_translations();
        {
            // Textures must be destroyed while their OpenGL context is still alive.
            app::Desktop desktop(window, nullptr, configuration, installer, std::move(startup), std::move(updated_from));
            if (!source.empty()) desktop.open(source);
            bool done = false;
            unsigned frames = 0;
            while (!done) {
                SDL_Event event;
                while (SDL_PollEvent(&event)) {
                    ImGui_ImplSDL2_ProcessEvent(&event);
                    if (event.type == SDL_QUIT || (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_CLOSE))
                        done = desktop.prepare_close();
                    if (event.type == SDL_DROPFILE) {
                        const fs::path dropped = app::utf8_path(event.drop.file);
                        SDL_free(event.drop.file);
                        desktop.open(dropped);
                    }
                }
                if (done) break;
                ImGui_ImplOpenGL3_NewFrame();
                ImGui_ImplSDL2_NewFrame();
                ImGui::NewFrame();
                desktop.draw();
                cyui::renderNotifications();
                ImGui::Render();
                int width = 0, height = 0;
                SDL_GL_GetDrawableSize(window, &width, &height);
                glViewport(0, 0, width, height);
                const auto background = ImGui::ColorConvertU32ToFloat4(cyui::palette().bg0);
                glClearColor(background.x, background.y, background.z, 1);
                glClear(GL_COLOR_BUFFER_BIT);
                ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
                SDL_GL_SwapWindow(window);
                desktop.poll_installer();
                if (smoke && ++frames >= 120) done = true;
            }
            if (smoke) std::cout << "CyImageLab " CYIMAGELAB_VERSION ": 120 frames rendered with SDL2/OpenGL.\n";
        }
        cleanup();
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        cleanup();
        return 1;
    }
}
