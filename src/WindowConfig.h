#pragma once

#include <string>
#include <SDL.h>

struct WindowState
{
    int x = SDL_WINDOWPOS_CENTERED;
    int y = SDL_WINDOWPOS_CENTERED;
    int width = 1280;
    int height = 720;
    bool maximized = false;
    float fontSize = 22.0f;
    bool showPixelGrid = true;
    bool showRowPresets = true;
    bool showScratchPixel = true;

    // Default constructor with sensible defaults
    WindowState() = default;

    WindowState(int x, int y, int width, int height, bool maximized = false, float fontSize = 22.0f,
                bool showPixelGrid = true, bool showRowPresets = true, bool showScratchPixel = true)
        : x(x), y(y), width(width), height(height), maximized(maximized), fontSize(fontSize),
          showPixelGrid(showPixelGrid), showRowPresets(showRowPresets), showScratchPixel(showScratchPixel) {}
};

class WindowConfig
{
public:
    // Load window state from config file
    static WindowState loadWindowState();
    
    // Save window state to config file
    static void saveWindowState(const WindowState& state);
    
    // Get current window state from SDL window
    static WindowState getCurrentWindowState(SDL_Window* window);
    
    // Apply window state to SDL window
    static void applyWindowState(SDL_Window* window, const WindowState& state);

    static std::string getConfigDirPath();
    static std::string getWindowConfigFilePath();
    static std::string getRowPresetsConfigFilePath();

private:
    static WindowState getDefaultWindowState();
};