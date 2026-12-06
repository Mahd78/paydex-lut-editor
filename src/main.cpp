#include "LutEditor.h"
#include "Logger.h"
#include "WindowConfig.h"

#include <glad/glad.h>
#include <SDL.h>
#include "../external/imgui/imgui.h"
#include "../external/imgui/backends/imgui_impl_sdl2.h"
#include "../external/imgui/backends/imgui_impl_opengl3.h"

#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

#ifdef _WIN32
#include <windows.h>
#include <ShlObj.h>
#include <io.h>
#include <fcntl.h>
#include <shellapi.h>
#endif

std::string getExecutableDir()
{
#ifdef _WIN32
    char buffer[MAX_PATH];
    GetModuleFileNameA(nullptr, buffer, MAX_PATH);
    return std::filesystem::path(buffer).parent_path().string();
#else
    return std::filesystem::current_path().string();
#endif
}

void SetupImGuiConfig()
{
#ifdef _WIN32
    static char ini_path[MAX_PATH];
    if (SUCCEEDED(SHGetFolderPathA(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, ini_path)))
    {
        strcat_s(ini_path, "\\PaydexLutEditor");
        if (CreateDirectoryA(ini_path, NULL) || GetLastError() == ERROR_ALREADY_EXISTS)
        {
            strcat_s(ini_path, "\\imgui.ini");
            ImGui::GetIO().IniFilename = ini_path;

            std::ifstream f(ini_path);
            if (!f.good())
            {
                std::ofstream templateFile(ini_path);
                if (templateFile.is_open())
                {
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
                }
            }
        }
    }
#endif
}

int main(int argc, char* argv[])
{
    try
    {
        std::srand(static_cast<unsigned>(std::time(nullptr)));
        Logger::getInstance().initialize("lut_editor.log");
        LOG_INFO("LUT Editor application starting.");

        if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER | SDL_INIT_GAMECONTROLLER) != 0)
        {
            LOG_ERROR(std::string("SDL Init failed: ") + SDL_GetError());
            return -1;
        }

        SDL_EventState(SDL_DROPFILE, SDL_ENABLE);

        SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, 0);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);

        WindowState windowState = WindowConfig::loadWindowState();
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

        WindowConfig::applyWindowState(window, windowState);

        SDL_GLContext gl_context = SDL_GL_CreateContext(window);
        if (gl_context == nullptr)
        {
            LOG_ERROR(std::string("OpenGL context creation failed: ") + SDL_GetError());
            SDL_DestroyWindow(window);
            SDL_Quit();
            return -1;
        }
        SDL_GL_MakeCurrent(window, gl_context);
        SDL_GL_SetSwapInterval(1);

        if (!gladLoadGLLoader(reinterpret_cast<GLADloadproc>(SDL_GL_GetProcAddress)))
        {
            LOG_ERROR("Failed to initialize GLAD OpenGL loader");
            SDL_GL_DeleteContext(gl_context);
            SDL_DestroyWindow(window);
            SDL_Quit();
            return -1;
        }

        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
        ImGui::StyleColorsDark();

        io.Fonts->Clear();
        const float clampedFont = std::max(12.0f, std::min(48.0f, windowState.fontSize));
        ImFont* font = io.Fonts->AddFontFromFileTTF("C:/Windows/Fonts/segoeui.ttf", clampedFont);
        if (!font)
        {
            io.Fonts->AddFontDefault();
        }

        ImGui_ImplSDL2_InitForOpenGL(window, gl_context);
        ImGui_ImplOpenGL3_Init("#version 150");

        SetupImGuiConfig();

        LutEditor editor;
        editor.initializeGraphics();
        if (argc > 1)
        {
            editor.handleDroppedFile(argv[1]);
        }

        bool running = true;
        WindowState lastNormalState = windowState;

        while (running)
        {
            SDL_Event event;
            while (SDL_PollEvent(&event))
            {
                ImGui_ImplSDL2_ProcessEvent(&event);

                if (event.type == SDL_QUIT)
                {
                    running = false;
                }
                else if (event.type == SDL_WINDOWEVENT && event.window.windowID == SDL_GetWindowID(window))
                {
                    if (event.window.event == SDL_WINDOWEVENT_CLOSE)
                    {
                        running = false;
                    }
                    else if (event.window.event == SDL_WINDOWEVENT_MOVED ||
                             event.window.event == SDL_WINDOWEVENT_RESIZED ||
                             event.window.event == SDL_WINDOWEVENT_MAXIMIZED ||
                             event.window.event == SDL_WINDOWEVENT_RESTORED)
                    {
                        WindowState currentState = WindowConfig::getCurrentWindowState(window);
                        if (!currentState.maximized)
                            lastNormalState = currentState;
                    }
                }
                else if (event.type == SDL_DROPFILE)
                {
                    char* droppedFile = event.drop.file;
                    if (droppedFile != nullptr)
                    {
                        editor.handleDroppedFile(std::string(droppedFile));
                        SDL_free(droppedFile);
                    }
                }
            }

            ImGui_ImplOpenGL3_NewFrame();
            ImGui_ImplSDL2_NewFrame();
            ImGui::NewFrame();

            editor.draw();

            std::string fileName = editor.getCurrentFileName();
            std::string title = fileName.empty() ? "Paydex LUT Editor" : (fileName + " - Paydex");
            SDL_SetWindowTitle(window, title.c_str());

            ImGui::Render();
            glViewport(0, 0, static_cast<int>(io.DisplaySize.x), static_cast<int>(io.DisplaySize.y));
            glClearColor(0.1f, 0.1f, 0.1f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT);
            ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

            SDL_GL_SwapWindow(window);
        }

        WindowState finalState = WindowConfig::getCurrentWindowState(window);
        finalState.fontSize = editor.getFontSize();
        finalState.showPixelGrid = editor.showPixelGridWindow;
        finalState.showRowPresets = editor.showPresetsWindow;
        finalState.showScratchPixel = editor.showScratchPixelWindow;
        if (finalState.maximized)
        {
            finalState.x = lastNormalState.x;
            finalState.y = lastNormalState.y;
            finalState.width = lastNormalState.width;
            finalState.height = lastNormalState.height;
        }
        WindowConfig::saveWindowState(finalState);

        editor.shutdownGraphics();
        ImGui_ImplOpenGL3_Shutdown();
        ImGui_ImplSDL2_Shutdown();
        ImGui::DestroyContext();

        SDL_GL_DeleteContext(gl_context);
        SDL_DestroyWindow(window);
        SDL_Quit();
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
