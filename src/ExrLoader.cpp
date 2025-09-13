#include "ExrLoader.h"
#include "Logger.h"

#include <ImfRgbaFile.h>
#include <ImfArray.h>
#include <iostream>
#include <exception>
#include <ImfIO.h>
#include <Iex.h>
#include <stdexcept>

class MemoryIStream : public Imf::IStream {
public:
    MemoryIStream(const std::vector<char>& buffer)
        : IStream("MemoryIStream"), _buffer(buffer.data()), _pos(0), _size(buffer.size()) {}

    bool read(char c[], int n) override {
        if (_pos + n > _size) {
            return false;
        }
        memcpy(c, _buffer + _pos, n);
        _pos += n;
        return true;
    }

    uint64_t tellg() override { return _pos; }
    void seekg(uint64_t pos) override { _pos = pos; }

private:
    const char* _buffer;
    uint64_t _pos;
    uint64_t _size;
};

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

bool ExrLoader::loadFromMemory(const std::vector<char>& buffer, LUTGrid& lut, LUTDimensions& dimensions)
{
    if (buffer.empty()) {
        return false;
    }

    try {
        MemoryIStream stream(buffer);
        Imf::RgbaInputFile file(stream);
        Imath::Box2i dw = file.dataWindow();

        dimensions.cols = dw.max.x - dw.min.x + 1;
        dimensions.rows = dw.max.y - dw.min.y + 1;

        std::vector<Imf::Rgba> pixels(dimensions.cols * dimensions.rows);
        file.setFrameBuffer(&pixels[0] - dw.min.x - dw.min.y * dimensions.cols, 1, dimensions.cols);
        file.readPixels(dw.min.y, dw.max.y);

        lut.assign(dimensions.rows, std::vector<LUTEntry>(dimensions.cols));
        for (int row = 0; row < dimensions.rows; ++row) {
            for (int col = 0; col < dimensions.cols; ++col) {
                const Imf::Rgba& pixel = pixels[row * dimensions.cols + col];
                lut[row][col] = {pixel.r, pixel.g, pixel.b, pixel.a};
            }
        }
    } catch (const std::exception& e) {
        LOG_ERROR("Failed to load EXR from memory: " + std::string(e.what()));
        return false;
    }

    return true;
}
