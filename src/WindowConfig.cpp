#include "WindowConfig.h"
#include "Logger.h"
#include <nlohmann/json.hpp>
#include <fstream>
#include <iostream>

#ifdef _WIN32
#include <windows.h>
#include <shlobj.h>
#else
#include <unistd.h>
#include <sys/types.h>
#include <pwd.h>
#endif

// ------------------------------------------------------------
// Load window state from config file
// ------------------------------------------------------------
WindowState WindowConfig::loadWindowState()
{
    std::string configPath = getWindowConfigFilePath();
    
    std::ifstream file(configPath);
    if (!file.is_open())
    {
        LOG_INFO("No window config file found, creating a default one: " + configPath);
        
        // Create and write the default configuration
        std::ofstream outFile(configPath);
        if (outFile.is_open())
        {
            nlohmann::json defaultConfig = {
                {"fontSize", 22.0},
                {"height", 805},
                {"maximized", false},
                {"showPixelGrid", true},
                {"showRowPresets", true},
                {"showScratchPixel", true},
                {"width", 1746},
                {"x", 525},
                {"y", 346}
            };
            outFile << defaultConfig.dump(4);
            outFile.close();
        }
        else
        {
            LOG_ERROR("Failed to create default window config file.");
        }
        
        // Re-open the file to read the newly created defaults
        file.open(configPath);
        if (!file.is_open())
        {
            LOG_ERROR("Failed to open the newly created config file. Using hardcoded defaults.");
            return getDefaultWindowState();
        }
    }
    
    try
    {
        nlohmann::json j;
        file >> j;
        
        WindowState state;
        state.x = j.value("x", SDL_WINDOWPOS_CENTERED);
        state.y = j.value("y", SDL_WINDOWPOS_CENTERED);
        state.width = j.value("width", 1280);
        state.height = j.value("height", 720);
        state.maximized = j.value("maximized", false);
        state.fontSize = j.value("fontSize", 22.0f);
        state.showPixelGrid = j.value("showPixelGrid", true);
        state.showRowPresets = j.value("showRowPresets", true);
        state.showScratchPixel = j.value("showScratchPixel", true);
        
        // Validate dimensions
        if (state.width < 400) state.width = 400;
        if (state.height < 300) state.height = 300;
        if (state.width > 4096) state.width = 4096;
        if (state.height > 2160) state.height = 2160;
        
        LOG_INFO("Loaded window state: " + std::to_string(state.x) + "," + 
                 std::to_string(state.y) + " " + std::to_string(state.width) + "x" + 
                 std::to_string(state.height) + (state.maximized ? " (maximized)" : ""));
        
        return state;
    }
    catch (const std::exception& e)
    {
        LOG_WARNING("Failed to parse window config: " + std::string(e.what()) + ", using defaults");
        return getDefaultWindowState();
    }
}

// ------------------------------------------------------------
// Save window state to config file
// ------------------------------------------------------------
void WindowConfig::saveWindowState(const WindowState& state)
{
    std::string configPath = getWindowConfigFilePath();
    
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
        
        std::ofstream file(configPath);
        if (file.is_open())
        {
            file << j.dump(4);  // Pretty print with 4 spaces
            LOG_INFO("Saved window state: " + std::to_string(state.x) + "," + 
                     std::to_string(state.y) + " " + std::to_string(state.width) + "x" + 
                     std::to_string(state.height) + (state.maximized ? " (maximized)" : ""));
        }
        else
        {
            LOG_ERROR("Failed to open window config file for writing: " + configPath);
        }
    }
    catch (const std::exception& e)
    {
        LOG_ERROR("Failed to save window config: " + std::string(e.what()));
    }
}

// ------------------------------------------------------------
// Get current window state from SDL window
// ------------------------------------------------------------
WindowState WindowConfig::getCurrentWindowState(SDL_Window* window)
{
    WindowState state;
    
    if (window == nullptr)
    {
        LOG_WARNING("Cannot get window state from null window");
        return getDefaultWindowState();
    }
    
    // Check if window is maximized
    Uint32 flags = SDL_GetWindowFlags(window);
    state.maximized = (flags & SDL_WINDOW_MAXIMIZED) != 0;
    
    if (!state.maximized)
    {
        // Only get position and size if not maximized
        SDL_GetWindowPosition(window, &state.x, &state.y);
        SDL_GetWindowSize(window, &state.width, &state.height);
    }
    else
    {
        // For maximized windows, we'll keep the last known normal size
        // This will be handled by the caller who should track the last normal state
        state.x = SDL_WINDOWPOS_CENTERED;
        state.y = SDL_WINDOWPOS_CENTERED;
        state.width = 1280;
        state.height = 720;
    }
    
    return state;
}

// ------------------------------------------------------------
// Apply window state to SDL window
// ------------------------------------------------------------
void WindowConfig::applyWindowState(SDL_Window* window, const WindowState& state)
{
    if (window == nullptr)
    {
        LOG_WARNING("Cannot apply window state to null window");
        return;
    }
    
    // First set the window to normal state
    SDL_RestoreWindow(window);
    
    // Set position and size
    SDL_SetWindowPosition(window, state.x, state.y);
    SDL_SetWindowSize(window, state.width, state.height);
    
    // Apply maximized state if needed
    if (state.maximized)
    {
        SDL_MaximizeWindow(window);
    }
    
    LOG_INFO("Applied window state: " + std::to_string(state.x) + "," + 
             std::to_string(state.y) + " " + std::to_string(state.width) + "x" + 
             std::to_string(state.height) + (state.maximized ? " (maximized)" : ""));
}

// ------------------------------------------------------------
// Get config directory path
// ------------------------------------------------------------
std::string WindowConfig::getConfigDirPath()
{
#ifdef _WIN32
    // Use AppData/Local for Windows
    char* appDataPath = nullptr;
    size_t len = 0;
    if (_dupenv_s(&appDataPath, &len, "LOCALAPPDATA") == 0 && appDataPath != nullptr)
    {
        std::string configDir = std::string(appDataPath) + "\\PaydexLutEditor";
        free(appDataPath);
        
        // Create directory if it doesn't exist
        CreateDirectoryA(configDir.c_str(), nullptr);
        
        return configDir;
    }
    else
    {
        // Fallback to current directory
        return ".";
    }
#else
    // Use ~/.config for Linux/Mac
    const char* homeDir = getenv("HOME");
    if (homeDir == nullptr)
    {
        struct passwd* pw = getpwuid(getuid());
        homeDir = pw->pw_dir;
    }
    
    if (homeDir != nullptr)
    {
        std::string configDir = std::string(homeDir) + "/.config/PaydexLutEditor";
        
        // Create directory if it doesn't exist (simplified, should use mkdir -p equivalent)
        system(("mkdir -p " + configDir).c_str());
        
        return configDir;
    }
    else
    {
        // Fallback to current directory
        return ".";
    }
#endif
}


// ------------------------------------------------------------
// Get window config file path
// ------------------------------------------------------------
std::string WindowConfig::getWindowConfigFilePath()
{
    return getConfigDirPath() + "/window_config.json";
}

// ------------------------------------------------------------
// Get row presets config file path
// ------------------------------------------------------------
std::string WindowConfig::getRowPresetsConfigFilePath()
{
    return getConfigDirPath() + "/row_presets.json";
}

// ------------------------------------------------------------
// Get default window state
// ------------------------------------------------------------
WindowState WindowConfig::getDefaultWindowState()
{
    return WindowState(); // Uses default values from struct
}
