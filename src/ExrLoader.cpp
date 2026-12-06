#include "ExrLoader.h"
#include "Logger.h"

#include <Iex.h>
#include <ImfArray.h>
#include <ImfIO.h>
#include <ImfRgbaFile.h>
#include <cstring>
#include <exception>

class MemoryIStream : public Imf::IStream
{
public:
    MemoryIStream(const std::vector<char>& buffer)
        : IStream("MemoryIStream"), _buffer(buffer.data()), _pos(0), _size(buffer.size()) {}

    bool read(char c[], int n) override
    {
        if (n < 0)
            throw Iex::InputExc("Negative read size in EXR memory stream.");
        if (_pos + static_cast<uint64_t>(n) > _size)
            throw Iex::InputExc("Unexpected end of EXR memory stream.");
        if (n > 0)
        {
            std::memcpy(c, _buffer + _pos, static_cast<size_t>(n));
            _pos += static_cast<uint64_t>(n);
        }
        return _pos < _size;
    }

    uint64_t tellg() override { return _pos; }
    void seekg(uint64_t pos) override { _pos = pos; }

private:
    const char* _buffer;
    uint64_t _pos;
    uint64_t _size;
};

bool ExrLoader::load(const std::string& path, LUTGrid& outLut, LUTDimensions& outDimensions)
{
    try
    {
        Imf::RgbaInputFile file(path.c_str());
        Imath::Box2i dw = file.dataWindow();
        const int64_t width64 = static_cast<int64_t>(dw.max.x) - dw.min.x + 1;
        const int64_t height64 = static_cast<int64_t>(dw.max.y) - dw.min.y + 1;
        if (width64 <= 0 || height64 <= 0 ||
            width64 > static_cast<int64_t>(MAX_EDITABLE_PIXEL_COUNT) ||
            height64 > static_cast<int64_t>(MAX_EDITABLE_PIXEL_COUNT) ||
            static_cast<uint64_t>(width64) * static_cast<uint64_t>(height64) > MAX_EDITABLE_PIXEL_COUNT)
        {
            LOG_ERROR("EXR dimensions are invalid or exceed the 16-megapixel editing limit.");
            return false;
        }

        const int width = static_cast<int>(width64);
        const int height = static_cast<int>(height64);
        outDimensions.cols = width;
        outDimensions.rows = height;

        Imf::Array2D<Imf::Rgba> pixels;
        pixels.resizeErase(height, width);
        file.setFrameBuffer(&pixels[0][0] - dw.min.x - dw.min.y * width, 1, width);
        file.readPixels(dw.min.y, dw.max.y);

        outLut.assign(height, std::vector<LUTEntry>(width));
        for (int row = 0; row < height; row++)
            for (int col = 0; col < width; col++)
                outLut[row][col] = {pixels[row][col].r, pixels[row][col].g, pixels[row][col].b, pixels[row][col].a};
        return true;
    }
    catch (const std::exception& e)
    {
        LOG_ERROR(std::string("Error loading EXR: ") + e.what());
        return false;
    }
}

bool ExrLoader::loadFromMemory(const std::vector<char>& buffer, LUTGrid& lut, LUTDimensions& dimensions)
{
    if (buffer.empty()) return false;
    try
    {
        MemoryIStream stream(buffer);
        Imf::RgbaInputFile file(stream);
        Imath::Box2i dw = file.dataWindow();
        const int64_t width64 = static_cast<int64_t>(dw.max.x) - dw.min.x + 1;
        const int64_t height64 = static_cast<int64_t>(dw.max.y) - dw.min.y + 1;
        if (width64 <= 0 || height64 <= 0 ||
            width64 > static_cast<int64_t>(MAX_EDITABLE_PIXEL_COUNT) ||
            height64 > static_cast<int64_t>(MAX_EDITABLE_PIXEL_COUNT) ||
            static_cast<uint64_t>(width64) * static_cast<uint64_t>(height64) > MAX_EDITABLE_PIXEL_COUNT)
            return false;

        dimensions.cols = static_cast<int>(width64);
        dimensions.rows = static_cast<int>(height64);
        std::vector<Imf::Rgba> pixels(static_cast<size_t>(dimensions.cols) * dimensions.rows);
        file.setFrameBuffer(&pixels[0] - dw.min.x - dw.min.y * dimensions.cols, 1, dimensions.cols);
        file.readPixels(dw.min.y, dw.max.y);

        lut.assign(dimensions.rows, std::vector<LUTEntry>(dimensions.cols));
        for (int row = 0; row < dimensions.rows; ++row)
        {
            for (int col = 0; col < dimensions.cols; ++col)
            {
                const Imf::Rgba& p = pixels[static_cast<size_t>(row) * dimensions.cols + col];
                lut[row][col] = {p.r, p.g, p.b, p.a};
            }
        }
        return true;
    }
    catch (const std::exception& e)
    {
        LOG_ERROR("Failed to load EXR from memory: " + std::string(e.what()));
        return false;
    }
}
