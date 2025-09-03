#include "LutEditor.h"
#include "Logger.h"
#include "WindowConfig.h"

#include <SDL.h>
#include <SDL_opengl.h>
#include "../external/imgui/imgui.h"
#include "../external/imgui/backends/imgui_impl_sdl2.h"
#include "../external/imgui/backends/imgui_impl_opengl3.h"

#include <iostream>

#ifdef _WIN32
#include <windows.h>
#include <io.h>
#include <fcntl.h>
#endif

int main(int argc, char* argv[])
{
#ifdef _WIN32
    // Temporarily allocate a console for debugging
    if (AllocConsole()) {
        freopen_s((FILE**)stdout, "CONOUT$", "w", stdout);
        freopen_s((FILE**)stderr, "CONOUT$", "w", stderr);
        freopen_s((FILE**)stdin, "CONIN$", "r", stdin);
        std::cout.clear();
        std::cerr.clear();
        std::cin.clear();
    }
#endif

    std::cout << "Starting LUT Editor..." << std::endl;

    try {
        // -----------------------------
        // Initialize Logger
        // -----------------------------
        Logger::getInstance().initialize("lut_editor.log");
        LOG_INFO("LUT Editor application starting");
        std::cout << "Logger initialized successfully" << std::endl;

        // -----------------------------
        // SDL + OpenGL init
        // -----------------------------
        std::cout << "Initializing SDL..." << std::endl;
        if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER | SDL_INIT_GAMECONTROLLER) != 0)
        {
            std::cerr << "SDL Init failed: " << SDL_GetError() << std::endl;
            LOG_ERROR(std::string("SDL Init failed: ") + SDL_GetError());
            return -1;
        }
        std::cout << "SDL initialized successfully" << std::endl;

        // Enable drag and drop events
        SDL_EventState(SDL_DROPFILE, SDL_ENABLE);

        // Set OpenGL attributes
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, 0);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 2);

        // Load window state from config
        std::cout << "Loading window configuration..." << std::endl;
        WindowState windowState = WindowConfig::loadWindowState();
        
        // Create window
        std::cout << "Creating window..." << std::endl;
        SDL_Window* window = SDL_CreateWindow(
            "Paydex LUT Editor",
            windowState.x,
            windowState.y,
            windowState.width,
            windowState.height,
            SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI
        );

        if (window == nullptr)
        {
            std::cerr << "Window creation failed: " << SDL_GetError() << std::endl;
            LOG_ERROR(std::string("Window creation failed: ") + SDL_GetError());
            SDL_Quit();
            return -1;
        }
        
        // Apply window state (including maximized state if needed)
        WindowConfig::applyWindowState(window, windowState);
        std::cout << "Window created successfully" << std::endl;

        std::cout << "Creating OpenGL context..." << std::endl;
        SDL_GLContext gl_context = SDL_GL_CreateContext(window);
        if (gl_context == nullptr)
        {
            std::cerr << "OpenGL context creation failed: " << SDL_GetError() << std::endl;
            LOG_ERROR(std::string("OpenGL context creation failed: ") + SDL_GetError());
            SDL_DestroyWindow(window);
            SDL_Quit();
            return -1;
        }
        SDL_GL_MakeCurrent(window, gl_context);
        SDL_GL_SetSwapInterval(1); // Enable vsync
        std::cout << "OpenGL context created successfully" << std::endl;

        // -----------------------------
        // ImGui init
        // -----------------------------
        std::cout << "Initializing ImGui..." << std::endl;
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO(); (void)io;
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard; // Enable keyboard controls
        // Note: Docking and Viewports require ImGui docking branch - commenting out for now
        // io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;     // Enable docking
        // io.ConfigFlags |= ImGuiConfigFlags_ViewportsEnable;   // Multi-viewport

        ImGui::StyleColorsDark();

        // Setup Platform/Renderer bindings
        ImGui_ImplSDL2_InitForOpenGL(window, gl_context);
        ImGui_ImplOpenGL3_Init("#version 150");
        std::cout << "ImGui initialized successfully" << std::endl;

        // -----------------------------
        // LUT Editor setup
        // -----------------------------
        std::cout << "Initializing LUT Editor..." << std::endl;
        LutEditor editor;
        if (argc > 1)
        {
            editor.loadEXR(argv[1]);  // load EXR if given as argument
        }
        std::cout << "LUT Editor initialized successfully" << std::endl;

        // -----------------------------
        // Main loop
        // -----------------------------
        std::cout << "Starting main loop..." << std::endl;
        bool running = true;
        WindowState lastNormalState = windowState; // Track last normal (non-maximized) state
        
        while (running)
        {
            SDL_Event event;
            while (SDL_PollEvent(&event))
            {
                ImGui_ImplSDL2_ProcessEvent(&event);
                
                if (event.type == SDL_QUIT)
                    running = false;
                else if (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_CLOSE &&
                    event.window.windowID == SDL_GetWindowID(window))
                    running = false;
                else if (event.type == SDL_WINDOWEVENT)
                {
                    // Handle window events for state tracking
                    if (event.window.windowID == SDL_GetWindowID(window))
                    {
                        switch (event.window.event)
                        {
                            case SDL_WINDOWEVENT_MOVED:
                            case SDL_WINDOWEVENT_RESIZED:
                            {
                                // Update window state when moved or resized
                                WindowState currentState = WindowConfig::getCurrentWindowState(window);
                                if (!currentState.maximized)
                                {
                                    lastNormalState = currentState;
                                }
                                break;
                            }
                            case SDL_WINDOWEVENT_MAXIMIZED:
                            case SDL_WINDOWEVENT_RESTORED:
                            {
                                // Update maximized state
                                WindowState currentState = WindowConfig::getCurrentWindowState(window);
                                if (!currentState.maximized)
                                {
                                    lastNormalState = currentState;
                                }
                                break;
                            }
                        }
                    }
                }
                else if (event.type == SDL_DROPFILE)
                {
                    // Handle drag and drop
                    char* droppedFile = event.drop.file;
                    if (droppedFile != nullptr)
                    {
                        LOG_INFO(std::string("File dropped: ") + droppedFile);
                        editor.handleDroppedFile(std::string(droppedFile));
                        SDL_free(droppedFile);  // Free the memory allocated by SDL
                    }
                }
            }

            // Start new ImGui frame
            ImGui_ImplOpenGL3_NewFrame();
            ImGui_ImplSDL2_NewFrame();
            ImGui::NewFrame();

            // Draw editor
            editor.draw();

            // Rendering
            ImGui::Render();
            glViewport(0, 0, (int)io.DisplaySize.x, (int)io.DisplaySize.y);
            glClearColor(0.1f, 0.1f, 0.1f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT);
            ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

            // Multi-viewport support disabled for now
            // if (io.ConfigFlags & ImGuiConfigFlags_ViewportsEnable)
            // {
            //     SDL_Window* backup_current_window = SDL_GL_GetCurrentWindow();
            //     SDL_GLContext backup_current_context = SDL_GL_GetCurrentContext();
            //     ImGui::UpdatePlatformWindows();
            //     ImGui::RenderPlatformWindowsDefault();
            //     SDL_GL_MakeCurrent(backup_current_window, backup_current_context);
            // }

            SDL_GL_SwapWindow(window);
        }

        // -----------------------------
        // Save window state before cleanup
        // -----------------------------
        std::cout << "Saving window configuration..." << std::endl;
        WindowState finalState = WindowConfig::getCurrentWindowState(window);
        
        // If window is maximized, save the last normal state with maximized flag
        if (finalState.maximized)
        {
            finalState.x = lastNormalState.x;
            finalState.y = lastNormalState.y;
            finalState.width = lastNormalState.width;
            finalState.height = lastNormalState.height;
        }
        
        WindowConfig::saveWindowState(finalState);
        
        // -----------------------------
        // Cleanup
        // -----------------------------
        std::cout << "Cleaning up..." << std::endl;
        ImGui_ImplOpenGL3_Shutdown();
        ImGui_ImplSDL2_Shutdown();
        ImGui::DestroyContext();

        SDL_GL_DeleteContext(gl_context);
        SDL_DestroyWindow(window);
        SDL_Quit();

        std::cout << "Application finished successfully" << std::endl;
        LOG_INFO("LUT Editor application finished successfully");

#ifdef _WIN32
        // Keep console open for debugging
        std::cout << "Press Enter to close..." << std::endl;
        std::cin.get();
        FreeConsole();
#endif

        return 0;
    }
    catch (const std::exception& e)
    {
        std::cerr << "Exception caught: " << e.what() << std::endl;
        LOG_ERROR(std::string("Exception caught: ") + e.what());
        
#ifdef _WIN32
        std::cout << "Press Enter to close..." << std::endl;
        std::cin.get();
        FreeConsole();
#endif
        return -1;
    }
    catch (...)
    {
        std::cerr << "Unknown exception caught" << std::endl;
        LOG_ERROR("Unknown exception caught");
        
#ifdef _WIN32
        std::cout << "Press Enter to close..." << std::endl;
        std::cin.get();
        FreeConsole();
#endif
        return -1;
    }
}
