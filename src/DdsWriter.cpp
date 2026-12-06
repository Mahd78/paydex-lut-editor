#include "DdsWriter.h"
#include "Logger.h"

#include <cstddef>
#include <cstdint>
#include <exception>
#include <fstream>
#include <limits>
#include <vector>

#pragma pack(push, 1)
struct DDSPixelFormat {
    uint32_t size, flags, fourCC, rgbBitCount, rBitMask, gBitMask, bBitMask, aBitMask;
};
struct DDSHeader {
    uint32_t size, flags, width, height, pitchOrLinearSize, depth, mipMapCount;
    uint32_t reserved[11];
    DDSPixelFormat pixelFormat;
    uint32_t caps, caps2, caps3, caps4, reserved2;
};
struct DXT10Header {
    uint32_t dxgiFormat, resourceDimension, miscFlag, arraySize, miscFlags2;
};
#pragma pack(pop)

const uint32_t HEADER_FLAG_CAPS = 0x1;
const uint32_t HEADER_FLAG_HEIGHT = 0x2;
const uint32_t HEADER_FLAG_WIDTH = 0x4;
const uint32_t HEADER_FLAG_PITCH = 0x8;
const uint32_t HEADER_FLAG_PIXEL_FORMAT = 0x1000;
const uint32_t HEADER_FLAG_MIPMAP_COUNT = 0x20000;
const uint32_t PIXEL_FORMAT_FLAG_FOURCC = 0x4;
const uint32_t CAPS_TEXTURE = 0x1000;
const uint32_t DXGI_FORMAT_R32G32B32A32_FLOAT = 2;
const uint32_t D3D10_RESOURCE_DIMENSION_TEXTURE2D = 3;

bool DdsWriter::save(const std::string& path, const LUTGrid& lut, const LUTDimensions& dimensions)
{
    try
    {
        if (dimensions.rows <= 0 || dimensions.cols <= 0 || lut.size() != static_cast<std::size_t>(dimensions.rows))
        {
            LOG_ERROR("Invalid dimensions or row count for DDS export");
            return false;
        }
        for (const auto& row : lut)
        {
            if (row.size() != static_cast<std::size_t>(dimensions.cols))
            {
                LOG_ERROR("LUT column count mismatch for DDS export");
                return false;
            }
        }

        const uint64_t rowPitch = static_cast<uint64_t>(dimensions.cols) * sizeof(float) * 4;
        if (rowPitch > std::numeric_limits<uint32_t>::max())
        {
            LOG_ERROR("DDS row pitch exceeds format limit");
            return false;
        }

        std::ofstream file(path, std::ios::binary);
        if (!file.is_open())
        {
            LOG_ERROR("Failed to open DDS file for writing: " + path);
            return false;
        }

        const char magic[4] = {'D', 'D', 'S', ' '};
        file.write(magic, 4);

        DDSHeader header{};
        header.size = 124;
        header.flags = HEADER_FLAG_CAPS | HEADER_FLAG_HEIGHT | HEADER_FLAG_WIDTH |
                       HEADER_FLAG_PITCH | HEADER_FLAG_PIXEL_FORMAT | HEADER_FLAG_MIPMAP_COUNT;
        header.width = static_cast<uint32_t>(dimensions.cols);
        header.height = static_cast<uint32_t>(dimensions.rows);
        header.pitchOrLinearSize = static_cast<uint32_t>(rowPitch);
        header.mipMapCount = 1;
        header.pixelFormat.size = 32;
        header.pixelFormat.flags = PIXEL_FORMAT_FLAG_FOURCC;
        header.pixelFormat.fourCC = (('0' << 24) | ('1' << 16) | ('X' << 8) | 'D');
        header.caps = CAPS_TEXTURE;
        file.write(reinterpret_cast<const char*>(&header), sizeof(header));

        DXT10Header dxt10Header{};
        dxt10Header.dxgiFormat = DXGI_FORMAT_R32G32B32A32_FLOAT;
        dxt10Header.resourceDimension = D3D10_RESOURCE_DIMENSION_TEXTURE2D;
        dxt10Header.arraySize = 1;
        file.write(reinterpret_cast<const char*>(&dxt10Header), sizeof(dxt10Header));

        std::vector<float> rowBuf(static_cast<size_t>(dimensions.cols) * 4);
        for (int row = 0; row < dimensions.rows; row++)
        {
            for (int col = 0; col < dimensions.cols; col++)
            {
                const LUTEntry& e = lut[row][col];
                const size_t i = static_cast<size_t>(col) * 4;
                rowBuf[i + 0] = e.r; rowBuf[i + 1] = e.g; rowBuf[i + 2] = e.b; rowBuf[i + 3] = e.a;
            }
            file.write(reinterpret_cast<const char*>(rowBuf.data()), static_cast<std::streamsize>(rowBuf.size() * sizeof(float)));
        }

        file.close();
        return !file.fail();
    }
    catch (const std::exception& e)
    {
        LOG_ERROR(std::string("Error saving DDS: ") + e.what());
        return false;
    }
}
