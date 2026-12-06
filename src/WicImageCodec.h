#pragma once

#include "LutTypes.h"
#include <string>

class WicImageCodec
{
public:
    static bool load(const std::string& path, LUTGrid& pixels, LUTDimensions& dimensions);
    static bool savePng(const std::string& path, const LUTGrid& pixels, const LUTDimensions& dimensions);
    static bool saveTga(const std::string& path, const LUTGrid& pixels, const LUTDimensions& dimensions);
};
