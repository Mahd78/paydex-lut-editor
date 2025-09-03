#include "ExrWriter.h"

#include <ImfRgbaFile.h>
#include <ImfArray.h>
#include <iostream>
#include <exception>

bool ExrWriter::save(const std::string& path,
                     const LUTGrid& lut,
                     const LUTDimensions& dimensions)
{
    try
    {
        // Validate input
        if (lut.empty() || dimensions.rows <= 0 || dimensions.cols <= 0)
        {
            std::cerr << "Invalid LUT data for EXR export" << std::endl;
            return false;
        }

        // Verify LUT dimensions match expected size
        if (static_cast<int>(lut.size()) != dimensions.rows)
        {
            std::cerr << "LUT row count mismatch: expected " << dimensions.rows 
                      << ", got " << lut.size() << std::endl;
            return false;
        }

        for (int row = 0; row < dimensions.rows; row++)
        {
            if (static_cast<int>(lut[row].size()) != dimensions.cols)
            {
                std::cerr << "LUT column count mismatch at row " << row 
                          << ": expected " << dimensions.cols 
                          << ", got " << lut[row].size() << std::endl;
                return false;
            }
        }

        std::cout << "Saving EXR with dimensions: " << dimensions.cols << "x" << dimensions.rows << std::endl;

        // Create pixel buffer
        Imf::Array2D<Imf::Rgba> pixels;
        pixels.resizeErase(dimensions.rows, dimensions.cols);

        // Copy LUT data to pixel buffer
        for (int row = 0; row < dimensions.rows; row++)
        {
            for (int col = 0; col < dimensions.cols; col++)
            {
                const LUTEntry& entry = lut[row][col];
                Imf::Rgba& pixel = pixels[row][col];
                
                pixel.r = entry.r;
                pixel.g = entry.g;
                pixel.b = entry.b;
                pixel.a = entry.a;
            }
        }

        // Create EXR file
        Imf::RgbaOutputFile file(path.c_str(), dimensions.cols, dimensions.rows, Imf::WRITE_RGBA);
        
        // Set frame buffer and write pixels
        file.setFrameBuffer(&pixels[0][0], 1, dimensions.cols);
        file.writePixels(dimensions.rows);

        std::cout << "Successfully saved EXR: " << path << std::endl;
        return true;
    }
    catch (const std::exception& e)
    {
        std::cerr << "Error saving EXR: " << e.what() << std::endl;
        return false;
    }
}
