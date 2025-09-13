#pragma once

#include "LutTypes.h"
#include <string>
#include <vector>

class ExrLoader
{
public:
    // Load an EXR into a dynamic LUT grid, returns actual dimensions
    static bool load(const std::string& path,
                     LUTGrid& outLut,
                     LUTDimensions& outDimensions);
    static bool loadFromMemory(const std::vector<char>& buffer, LUTGrid& lut, LUTDimensions& dimensions);
};
