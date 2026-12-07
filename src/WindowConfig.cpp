#include "WindowConfig.h"
#include "Logger.h"
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>

#ifdef _WIN32
#include <windows.h>
#include <shlobj.h>
#undef min
#undef max
#else
#include <pwd.h>
#include <sys/types.h>
#include <unistd.h>
#endif

WindowState WindowConfig::loadWindowState()
{
    std::string configPath = getWindowConfigFilePath();
    std::ifstream file(configPath);
    if (!file.is_open())
    {
        std::ofstream outFile(configPath);
        if (outFile.is_open())
        {
            nlohmann::json defaultConfig = {
                {"fontSize", 20.0},
                {"height", 820},
                {"maximized", false},
                {"showPixelGrid", true},
                {"showRowPresets", true},
                {"showScratchPixel", true},
                {"width", 1440},
                {"x", 100},
                {"y", 80}
            };
            outFile << defaultConfig.dump(4);
        }
        file.open(configPath);
        if (!file.is_open()) return getDefaultWindowState();
    }

    try
    {
        nlohmann::json j;
        file >> j;
        WindowState state;
        state.x = j.value("x", SDL_WINDOWPOS_CENTERED);
        state.y = j.value("y", SDL_WINDOWPOS_CENTERED);
        state.width = std::max(400, std::min(4096, j.value("width", 1440)));
        state.height = std::max(300, std::min(2160, j.value("height", 820)));
        state.maximized = j.value("maximized", false);
        state.fontSize = j.value("fontSize", 20.0f);
        state.showPixelGrid = j.value("showPixelGrid", true);
        state.showRowPresets = j.value("showRowPresets", true);
        state.showScratchPixel = j.value("showScratchPixel", true);
        return state;
    }
    catch (...)
    {
        return getDefaultWindowState();
    }
}

void WindowConfig::saveWindowState(const WindowState& state)
{
    try
    {
        nlohmann::json j;
        j["x"] = state.x;
        j["y"] = state.y;
        j["width"] = state.width;
        j["height"] = state.height;
        j["maximized"] = state.maximized;
        j["fontSize"] = state.fontSize;
        j["showPixelGrid"] = state.showPixelGrid;
        j["showRowPresets"] = state.showRowPresets;
        j["showScratchPixel"] = state.showScratchPixel;
        std::ofstream file(getWindowConfigFilePath());
        if (file.is_open()) file << j.dump(4);
    }
    catch (...) {}
}

WindowState WindowConfig::getCurrentWindowState(SDL_Window* window)
{
    if (window == nullptr) return getDefaultWindowState();
    WindowState state;
    Uint32 flags = SDL_GetWindowFlags(window);
    state.maximized = (flags & SDL_WINDOW_MAXIMIZED) != 0;
    if (!state.maximized)
    {
        SDL_GetWindowPosition(window, &state.x, &state.y);
        SDL_GetWindowSize(window, &state.width, &state.height);
    }
    else
    {
        state.x = SDL_WINDOWPOS_CENTERED;
        state.y = SDL_WINDOWPOS_CENTERED;
        state.width = 1440;
        state.height = 820;
    }
    return state;
}

void WindowConfig::applyWindowState(SDL_Window* window, const WindowState& state)
{
    if (window == nullptr) return;
    SDL_RestoreWindow(window);
    SDL_SetWindowPosition(window, state.x, state.y);
    SDL_SetWindowSize(window, state.width, state.height);
    if (state.maximized) SDL_MaximizeWindow(window);
}

std::string WindowConfig::getConfigDirPath()
{
#ifdef _WIN32
    char* appDataPath = nullptr;
    size_t len = 0;
    if (_dupenv_s(&appDataPath, &len, "LOCALAPPDATA") == 0 && appDataPath != nullptr)
    {
        std::filesystem::path dir = std::filesystem::path(appDataPath) / "PaydexLutEditor";
        free(appDataPath);
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);
        return dir.string();
    }
    return ".";
#else
    const char* homeDir = getenv("HOME");
    if (!homeDir) { struct passwd* pw = getpwuid(getuid()); if (pw) homeDir = pw->pw_dir; }
    if (homeDir)
    {
        std::filesystem::path dir = std::filesystem::path(homeDir) / ".config" / "PaydexLutEditor";
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);
        return dir.string();
    }
    return ".";
#endif
}

std::string WindowConfig::getWindowConfigFilePath()
{
    return (std::filesystem::path(getConfigDirPath()) / "window_config.json").string();
}

std::string WindowConfig::getRowPresetsConfigFilePath()
{
    return (std::filesystem::path(getConfigDirPath()) / "row_presets.json").string();
}

WindowState WindowConfig::getDefaultWindowState() { return WindowState(); }
