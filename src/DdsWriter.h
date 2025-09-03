#pragma once

#include "LutTypes.h"
#include <string>

class DdsWriter
{
public:
    // Save dynamic LUT grid as DDS
    static bool save(const std::string& path,
                     const LUTGrid& lut,
                     const LUTDimensions& dimensions);
};
