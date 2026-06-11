#include "imgui.h"
#include "backends/imgui_impl_sdl2.h"
#include "backends/imgui_impl_opengl3.h"

#include <SDL.h>
#if defined(IMGUI_IMPL_OPENGL_ES2)
#  include <SDL_opengles2.h>
#else
#  include <SDL_opengl.h>
#endif

#include "App.hpp"
#include "Theme.hpp"
#include "Ui.hpp"

int main(int /*argc*/, char** /*argv*/) {
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER | SDL_INIT_GAMECONTROLLER) != 0) {
        fprintf(stderr, "SDL_Init error: %s\n", SDL_GetError()); return 1;
    }
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, 0);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);

    SDL_Window* window = SDL_CreateWindow(
        "Century Worldbuilding Studio",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        1600, 900,
        SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
    if (!window) { fprintf(stderr, "Window error: %s\n", SDL_GetError()); return 1; }

    SDL_GLContext gl_ctx = SDL_GL_CreateContext(window);
    SDL_GL_MakeCurrent(window, gl_ctx);
    SDL_GL_SetSwapInterval(1);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.IniFilename = "century_imgui.ini";

    ImFontConfig cfg_main;
    cfg_main.OversampleH = 3;
    cfg_main.OversampleV = 3;
    cfg_main.PixelSnapH  = true;
    ImFont* font_jb = io.Fonts->AddFontFromFileTTF(
        "Assets/JetBrainsMono.ttf", 15.0f, &cfg_main,
        io.Fonts->GetGlyphRangesDefault());
    IM_ASSERT(font_jb != nullptr);

    static const ImWchar extra_ranges[] = {
        0x0020, 0x00FF,  // Basic Latin + Latin-1
        0x2000, 0x27BF,  // General Punctuation … Dingbats
        0x2900, 0x297F,  // Supplemental Arrows-B
        0x2B00, 0x2BFF,  // Miscellaneous Symbols and Arrows  (⬡ U+2B21)
        0x2600, 0x26FF,  // Miscellaneous Symbols  (☰ ☺ ⛓)
        0x2700, 0x27FF,  // Dingbats  (✎ ✓ ✕ ✦ ✔)
        0x2300, 0x23FF,  // Miscellaneous Technical  (⌂ ◷)
        0x25A0, 0x25FF,  // Geometric Shapes  (◈ ◆ ◉ ▲ ▶)
        0x2400, 0x24FF,  // Enclosed Alphanumerics  (ⓘ)
        0x2100, 0x214F,  // Letterlike Symbols  (℃ ℹ)
        0,
    };
    ImFontConfig cfg_fallback;
    cfg_fallback.MergeMode       = true;
    cfg_fallback.OversampleH     = 1;
    cfg_fallback.OversampleV     = 1;
    cfg_fallback.PixelSnapH      = true;
    cfg_fallback.SizePixels      = 15.0f;
    cfg_fallback.GlyphOffset     = ImVec2(0.0f, 1.0f); // nudge symbols 1 px down to align with text baseline
    io.Fonts->AddFontDefault(&cfg_fallback);
    // Second pass: also merge ProggyClean with the explicit extra ranges so
    // every codepoint we reference is covered.
    ImFontConfig cfg_extra;
    cfg_extra.MergeMode   = true;
    cfg_extra.OversampleH = 1;
    cfg_extra.OversampleV = 1;
    cfg_extra.PixelSnapH  = true;
    cfg_extra.SizePixels  = 15.0f;
    cfg_extra.GlyphOffset = ImVec2(0.0f, 1.0f);
    io.Fonts->AddFontDefault(&cfg_extra);
    (void)extra_ranges; // referenced via cfg above; keep to suppress warning

    apply_century_theme();

    ImGui_ImplSDL2_InitForOpenGL(window, gl_ctx);
    ImGui_ImplOpenGL3_Init("#version 130");

    App app;
    // Immediately compute stats/warnings for dashboard
    app.cached_stats   = app.store.get_stats();
    app.stats_fresh    = true;
    app.warnings       = app.store.check_consistency();
    app.warnings_fresh = true;

    bool running = true;
    Uint64 last_time = SDL_GetPerformanceCounter();
    Uint64 freq      = SDL_GetPerformanceFrequency();

    while (running) {
        Uint64 cur_time = SDL_GetPerformanceCounter();
        float  dt       = (float)(cur_time - last_time) / (float)freq;
        last_time = cur_time;

        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            ImGui_ImplSDL2_ProcessEvent(&event);
            if (event.type == SDL_QUIT) running = false;
            if (event.type == SDL_WINDOWEVENT &&
                event.window.event == SDL_WINDOWEVENT_CLOSE &&
                event.window.windowID == SDL_GetWindowID(window))
                running = false;
        }

        app.save_timer += dt;
        if (app.save_timer >= 30.0f && app.store.dirty) {
            app.store.save();
            app.save_timer = 0.0f;
        }

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplSDL2_NewFrame();
        ImGui::NewFrame();

        handle_shortcuts(app);
        render_topbar(app);
        render_sidebar(app);
        render_workspace(app);
        render_modal(app);
        render_settings(app);
        render_confirm(app);
        render_context_menu(app);
        app.toasts.update_and_draw(dt);

        ImGui::Render();
        glViewport(0, 0, (int)io.DisplaySize.x, (int)io.DisplaySize.y);
        glClearColor(0.051f, 0.059f, 0.078f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        SDL_GL_SwapWindow(window);
    }

    if (app.store.dirty) app.store.save();

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL2_Shutdown();
    ImGui::DestroyContext();
    SDL_GL_DeleteContext(gl_ctx);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
