#include "ExrWriter.h"
#include "Logger.h"

#include <ImfArray.h>
#include <ImfRgbaFile.h>
#include <exception>

bool ExrWriter::save(const std::string& path, const LUTGrid& lut, const LUTDimensions& dimensions)
{
    try
    {
        if (lut.empty() || dimensions.rows <= 0 || dimensions.cols <= 0 ||
            static_cast<int>(lut.size()) != dimensions.rows)
        {
            LOG_ERROR("Invalid LUT data for EXR export");
            return false;
        }
        for (int row = 0; row < dimensions.rows; row++)
        {
            if (static_cast<int>(lut[row].size()) != dimensions.cols)
            {
                LOG_ERROR("LUT column count mismatch at row " + std::to_string(row));
                return false;
            }
        }

        Imf::Array2D<Imf::Rgba> pixels;
        pixels.resizeErase(dimensions.rows, dimensions.cols);
        for (int row = 0; row < dimensions.rows; row++)
        {
            for (int col = 0; col < dimensions.cols; col++)
            {
                const LUTEntry& e = lut[row][col];
                pixels[row][col] = Imf::Rgba(e.r, e.g, e.b, e.a);
            }
        }

        Imf::RgbaOutputFile file(path.c_str(), dimensions.cols, dimensions.rows, Imf::WRITE_RGBA);
        file.setFrameBuffer(&pixels[0][0], 1, dimensions.cols);
        file.writePixels(dimensions.rows);
        LOG_INFO("Successfully saved EXR: " + path);
        return true;
    }
    catch (const std::exception& e)
    {
        LOG_ERROR(std::string("Error saving EXR: ") + e.what());
        return false;
    }
}
