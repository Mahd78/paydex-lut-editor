#pragma once

#include "LutTypes.h"
#include <string>

class ExrLoader
{
public:
    // Load an EXR into a dynamic LUT grid, returns actual dimensions
    static bool load(const std::string& path,
                     LUTGrid& outLut,
                     LUTDimensions& outDimensions);
};
