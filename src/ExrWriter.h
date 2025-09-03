#pragma once

#include "LutTypes.h"
#include <string>

class ExrWriter
{
public:
    // Save a LUT grid to an EXR file
    static bool save(const std::string& path,
                     const LUTGrid& lut,
                     const LUTDimensions& dimensions);
};
