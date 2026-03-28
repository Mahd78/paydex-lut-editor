#include "LutEditor.h"
#include "Logger.h"
#include "WindowConfig.h"
#include <string>
#include <ShlObj.h> // For SHGetFolderPathA

#include <SDL.h>
#include <SDL_opengl.h>
#include "../external/imgui/imgui.h"
#include "../external/imgui/backends/imgui_impl_sdl2.h"
#include "../external/imgui/backends/imgui_impl_opengl3.h"

#include <iostream>
#include <filesystem>

#ifdef _WIN32
#include <windows.h>
#include <io.h>
#include <fcntl.h>
#include <shellapi.h>
#endif

// Function to get the directory where the executable is located
std::string getExecutableDir()
{
    char buffer[MAX_PATH];
    GetModuleFileNameA(nullptr, buffer, MAX_PATH);
    return std::filesystem::path(buffer).parent_path().string();
}

void SetupImGuiConfig()
{
    static char ini_path[MAX_PATH];
    if (SUCCEEDED(SHGetFolderPathA(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, ini_path)))
    {
        LOG_INFO(std::string("1. Initial local appdata path: ") + ini_path);

        strcat_s(ini_path, "\\PaydexLutEditor");
        LOG_INFO(std::string("2. Appending folder name: ") + ini_path);

        if (CreateDirectoryA(ini_path, NULL) || GetLastError() == ERROR_ALREADY_EXISTS)
        {
            LOG_INFO("3. Directory created or already exists.");
            strcat_s(ini_path, "\\imgui.ini");
            LOG_INFO(std::string("4. Appending file name: ") + ini_path);
            ImGui::GetIO().IniFilename = ini_path;

            // Check if imgui.ini exists, if not, create it from a template
            std::ifstream f(ini_path);
            if (!f.good()) {
                LOG_INFO("imgui.ini not found. Creating a template.");
                std::ofstream templateFile(ini_path);
                if (templateFile.is_open()) {
                    templateFile << "[Window][Debug##Default]\n";
                    templateFile << "Pos=60,60\n";
                    templateFile << "Size=400,400\n\n";
                    templateFile << "[Window][Value Editor]\n";
                    templateFile << "Pos=0,1\n";
                    templateFile << "Size=509,802\n\n";
                    templateFile << "[Window][Options]\n";
                    templateFile << "Pos=509,362\n";
                    templateFile << "Size=552,441\n\n";
                    templateFile << "[Window][Row Presets]\n";
                    templateFile << "Pos=1061,362\n";
                    templateFile << "Size=318,441\n\n";
                    templateFile << "[Window][Scratch Pixel]\n";
                    templateFile << "Pos=1379,1\n";
                    templateFile << "Size=368,554\n\n";
                    templateFile << "[Window][Pixel Grid]\n";
                    templateFile << "Pos=509,1\n";
                    templateFile << "Size=870,361\n";
                    templateFile.close();
                    LOG_INFO("Template imgui.ini created successfully.");
                } else {
                    LOG_ERROR("Failed to create template imgui.ini.");
                }
            }
        }
        else
        {
            LOG_ERROR(std::string("3. Error creating directory: ") + std::to_string(GetLastError()));
        }
    }
    else
    {
        LOG_ERROR("Error getting local appdata path.");
    }
    LOG_INFO(std::string("5. Final IniFilename set to: ") + (ImGui::GetIO().IniFilename ? ImGui::GetIO().IniFilename : "nullptr"));
}

int main(int argc, char* argv[])
{
    // Note: Console output removed to prevent console window from appearing
    // Use the logger for debugging instead

    try {
        // -----------------------------
        // Initialize Logger
        // -----------------------------
        Logger::getInstance().initialize("lut_editor.log");
        LOG_INFO("LUT Editor application starting. v1.2.2");

        // -----------------------------
        // SDL + OpenGL init
        // -----------------------------
        if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER | SDL_INIT_GAMECONTROLLER) != 0)
        {
            LOG_ERROR(std::string("SDL Init failed: ") + SDL_GetError());
            return -1;
        }
        LOG_INFO("SDL initialized successfully");

        // Enable drag and drop events
        SDL_EventState(SDL_DROPFILE, SDL_ENABLE);

        // Set OpenGL attributes
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, 0);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 2);

        // Load window state from config
        LOG_INFO("Loading window configuration");
        WindowState windowState = WindowConfig::loadWindowState();
        
        // Create window
        LOG_INFO("Creating window");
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
            LOG_ERROR(std::string("Window creation failed: ") + SDL_GetError());
            SDL_Quit();
            return -1;
        }
        
        // Apply window state (including maximized state if needed)
        WindowConfig::applyWindowState(window, windowState);
        LOG_INFO("Window created successfully");

        LOG_INFO("Creating OpenGL context");
        SDL_GLContext gl_context = SDL_GL_CreateContext(window);
        if (gl_context == nullptr)
        {
            LOG_ERROR(std::string("OpenGL context creation failed: ") + SDL_GetError());
            SDL_DestroyWindow(window);
            SDL_Quit();
            return -1;
        }
        SDL_GL_MakeCurrent(window, gl_context);
        SDL_GL_SetSwapInterval(1); // Enable vsync
        LOG_INFO("OpenGL context created successfully");

        // -----------------------------
        // ImGui init
        // -----------------------------
        LOG_INFO("Initializing ImGui");
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO(); (void)io;
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard; // Enable keyboard controls
        // Note: Docking and Viewports require ImGui docking branch - commenting out for now
        // io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;     // Enable docking
        // io.ConfigFlags |= ImGuiConfigFlags_ViewportsEnable;   // Multi-viewport

        ImGui::StyleColorsDark();

        // Clear default fonts
        io.Fonts->Clear();

        // Load Segoe UI
        io.Fonts->AddFontFromFileTTF("C:/Windows/Fonts/segoeui.ttf", windowState.fontSize);

        // Setup Platform/Renderer bindings
        ImGui_ImplSDL2_InitForOpenGL(window, gl_context);
        ImGui_ImplOpenGL3_Init("#version 150");
        LOG_INFO("ImGui initialized successfully");

        // -----------------------------
        // LUT Editor setup
        // -----------------------------
        LOG_INFO("Initializing LUT Editor");
        LutEditor editor;
        if (argc > 1)
        {
            editor.loadEXR(argv[1]);  // load EXR if given as argument
        }
        LOG_INFO("LUT Editor initialized successfully");

        SetupImGuiConfig();

        static char ini_path[MAX_PATH];
        if (SUCCEEDED(SHGetFolderPathA(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, ini_path)))
        {
            LOG_INFO(std::string("1. Initial local appdata path: ") + ini_path);

            strcat_s(ini_path, "\\PaydexLutEditor");
            LOG_INFO(std::string("2. Appending folder name: ") + ini_path);

            if (CreateDirectoryA(ini_path, NULL) || GetLastError() == ERROR_ALREADY_EXISTS)
            {
                LOG_INFO("3. Directory created or already exists.");
                strcat_s(ini_path, "\\imgui.ini");
                LOG_INFO(std::string("4. Appending file name: ") + ini_path);
                io.IniFilename = ini_path;
            }
            else
            {
                LOG_ERROR(std::string("3. Error creating directory: ") + std::to_string(GetLastError()));
            }
        }
        else
        {
            LOG_ERROR("Error getting local appdata path.");
        }
        LOG_INFO(std::string("5. Final IniFilename set to: ") + (io.IniFilename ? io.IniFilename : "nullptr"));

        // -----------------------------
        // Main loop
        // -----------------------------
        LOG_INFO("Starting main loop");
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

            // Change window title
            std::string fileName = editor.getCurrentFileName();
            if (!fileName.empty())
            {
                std::string title = fileName + " - Paydex";
                SDL_SetWindowTitle(window, title.c_str());
            }
            else
            {
                SDL_SetWindowTitle(window, "Paydex LUT Editor");
            }

            // Rendering
            ImGui::Render();
            glViewport(0, 0, (int)io.DisplaySize.x, (int)io.DisplaySize.y);
            glClearColor(0.1f, 0.1f, 0.1f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT);
            ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

            SDL_GL_SwapWindow(window);
        }

        // -----------------------------
        // Save window state before cleanup
        // -----------------------------
        LOG_INFO("Saving window configuration");
        WindowState finalState = WindowConfig::getCurrentWindowState(window);
        finalState.fontSize = editor.getFontSize();
        
        // Get the current toggle states from the editor
        finalState.showPixelGrid = editor.showPixelGridWindow;
        finalState.showRowPresets = editor.showPresetsWindow;
        finalState.showScratchPixel = editor.showScratchPixelWindow;
        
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
        LOG_INFO("Cleaning up");
        ImGui_ImplOpenGL3_Shutdown();
        ImGui_ImplSDL2_Shutdown();
        
        ImGui::DestroyContext();

        SDL_GL_DeleteContext(gl_context);
        SDL_DestroyWindow(window);
        SDL_Quit();

        LOG_INFO("LUT Editor application finished successfully");

        return 0;
    }
    catch (const std::exception& e)
    {
        LOG_ERROR(std::string("Exception caught: ") + e.what());
        return -1;
    }
    catch (...)
    {
        LOG_ERROR("Unknown exception caught");
        return -1;
    }
}
