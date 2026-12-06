#pragma once

#include <cstdint>
#include <vector>

constexpr std::uint64_t MAX_EDITABLE_PIXEL_COUNT = 16'777'216;

// One texel in the editable RGBA grid.
struct LUTEntry
{
    float r = 0.0f;
    float g = 0.0f;
    float b = 0.0f;
    float a = 0.0f;
};

// Dynamic LUT dimensions
struct LUTDimensions
{
    int rows = 8;
    int cols = 23;
};

// Type alias for dynamic LUT grid
using LUTGrid = std::vector<std::vector<LUTEntry>>;
