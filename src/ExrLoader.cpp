#include "ExrLoader.h"

#include <ImfRgbaFile.h>
#include <ImfArray.h>
#include <iostream>
#include <exception>

bool ExrLoader::load(const std::string& path,
                     LUTGrid& outLut,
                     LUTDimensions& outDimensions)
{
    try
    {
        // Open EXR file
        Imf::RgbaInputFile file(path.c_str());
        Imath::Box2i dw = file.dataWindow();

        int width  = dw.max.x - dw.min.x + 1;
        int height = dw.max.y - dw.min.y + 1;

        std::cout << "Loading EXR with dimensions: " << width << "x" << height << std::endl;

        // Update dimensions based on actual file size
        outDimensions.cols = width;
        outDimensions.rows = height;

        // Allocate buffer for EXR pixels
        Imf::Array2D<Imf::Rgba> pixels;
        pixels.resizeErase(height, width);

        file.setFrameBuffer(&pixels[0][0] - dw.min.x - dw.min.y * width, 1, width);
        file.readPixels(dw.min.y, dw.max.y);

        // Resize and fill LUT grid with actual dimensions
        outLut.clear();
        outLut.resize(height);
        for (int row = 0; row < height; row++)
        {
            outLut[row].resize(width);
            for (int col = 0; col < width; col++)
            {
                Imf::Rgba& p = pixels[row][col];
                LUTEntry entry;
                entry.r = p.r;
                entry.g = p.g;
                entry.b = p.b;
                entry.a = p.a;

                outLut[row][col] = entry;
            }
        }

        return true;
    }
    catch (const std::exception& e)
    {
        std::cerr << "Error loading EXR: " << e.what() << std::endl;
        return false;
    }
}
