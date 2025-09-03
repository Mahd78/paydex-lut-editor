#pragma once

#include <string>
#include <array>
#include <vector>

// One cell in the LUT grid (RGBA values + per-channel descriptions)
struct LUTEntry
{
    float r = 0.0f;
    float g = 0.0f;
    float b = 0.0f;
    float a = 0.0f;

    // descriptions[0] = R, [1] = G, [2] = B, [3] = A
    std::array<std::string, 4> descriptions;
};

// Dynamic LUT dimensions
struct LUTDimensions
{
    int rows = 8;
    int cols = 23;
};

// Type alias for dynamic LUT grid
using LUTGrid = std::vector<std::vector<LUTEntry>>;
