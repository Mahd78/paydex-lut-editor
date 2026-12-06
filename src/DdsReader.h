#pragma once

#include "LutTypes.h"
#include "Logger.h" // Include the logger
#include <string>

class DdsReader
{
public:
    // Load dynamic LUT grid from DDS
    static bool load(const std::string& path,
                     LUTGrid& lut,
                     LUTDimensions& dimensions,
                     bool* isRgba32Float = nullptr);
};