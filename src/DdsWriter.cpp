#include "DdsWriter.h"

#include <iostream>
#include <fstream>
#include <exception>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <cstring>

// DDS header structures matching the Go implementation
#pragma pack(push, 1)

struct DDSPixelFormat {
    uint32_t size;
    uint32_t flags;
    uint32_t fourCC;
    uint32_t rgbBitCount;
    uint32_t rBitMask;
    uint32_t gBitMask;
    uint32_t bBitMask;
    uint32_t aBitMask;
};

struct DDSHeader {
    uint32_t size;
    uint32_t flags;
    uint32_t width;
    uint32_t height;
    uint32_t pitchOrLinearSize;
    uint32_t depth;
    uint32_t mipMapCount;
    uint32_t reserved[11];
    DDSPixelFormat pixelFormat;
    uint32_t caps;
    uint32_t caps2;
    uint32_t caps3;
    uint32_t caps4;
    uint32_t reserved2;
};

struct DXT10Header {
    uint32_t dxgiFormat;
    uint32_t resourceDimension;
    uint32_t miscFlag;
    uint32_t arraySize;
    uint32_t miscFlags2;
};

#pragma pack(pop)

// Constants matching Go implementation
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

bool DdsWriter::save(const std::string& path,
                     const LUTGrid& lut,
                     const LUTDimensions& dimensions)
{
    try
    {
        if (dimensions.rows <= 0 || dimensions.cols <= 0 ||
            lut.size() != static_cast<std::size_t>(dimensions.rows))
        {
            std::cerr << "Invalid dimensions or row count for DDS export" << std::endl;
            return false;
        }
        for (const auto& row : lut)
        {
            if (row.size() != static_cast<std::size_t>(dimensions.cols))
            {
                std::cerr << "LUT column count mismatch for DDS export" << std::endl;
                return false;
            }
        }

        const int width = dimensions.cols;
        const int height = dimensions.rows;
        const uint64_t rowPitch = static_cast<uint64_t>(width) * sizeof(float) * 4;
        if (rowPitch > std::numeric_limits<uint32_t>::max())
        {
            std::cerr << "DDS row pitch exceeds the format limit" << std::endl;
            return false;
        }

        std::cout << "Saving DDS with dimensions: " << width << "x" << height << std::endl;

        std::ofstream file(path, std::ios::binary);
        if (!file.is_open())
        {
            std::cerr << "Failed to open file for writing: " << path << std::endl;
            return false;
        }

        // Write DDS magic number
        const char magic[4] = {'D', 'D', 'S', ' '};
        file.write(magic, 4);

        // Create DDS header matching Go implementation
        DDSHeader header = {};
        header.size = 124;
        header.flags = HEADER_FLAG_CAPS | HEADER_FLAG_HEIGHT | HEADER_FLAG_WIDTH |
                      HEADER_FLAG_PITCH |
                      HEADER_FLAG_PIXEL_FORMAT | HEADER_FLAG_MIPMAP_COUNT;
        header.width = static_cast<uint32_t>(width);
        header.height = static_cast<uint32_t>(height);
        header.pitchOrLinearSize = static_cast<uint32_t>(rowPitch);
        header.depth = 0;
        header.mipMapCount = 1;
        
        // Initialize reserved array to zero
        for (int i = 0; i < 11; i++) {
            header.reserved[i] = 0;
        }

        // Pixel format for DX10
        header.pixelFormat.size = 32;
        header.pixelFormat.flags = PIXEL_FORMAT_FLAG_FOURCC;
        header.pixelFormat.fourCC = (('0' << 24) | ('1' << 16) | ('X' << 8) | 'D'); // "DX10"
        header.pixelFormat.rgbBitCount = 0;
        header.pixelFormat.rBitMask = 0;
        header.pixelFormat.gBitMask = 0;
        header.pixelFormat.bBitMask = 0;
        header.pixelFormat.aBitMask = 0;

        header.caps = CAPS_TEXTURE;
        header.caps2 = 0;
        header.caps3 = 0;
        header.caps4 = 0;
        header.reserved2 = 0;

        // Write header
        file.write(reinterpret_cast<const char*>(&header), sizeof(header));

        // Create and write DXT10 header
        DXT10Header dxt10Header = {};
        dxt10Header.dxgiFormat = DXGI_FORMAT_R32G32B32A32_FLOAT;
        dxt10Header.resourceDimension = D3D10_RESOURCE_DIMENSION_TEXTURE2D;
        dxt10Header.miscFlag = 0;
        dxt10Header.arraySize = 1;
        dxt10Header.miscFlags2 = 0;

        file.write(reinterpret_cast<const char*>(&dxt10Header), sizeof(dxt10Header));

        // Write pixel data
        for (int row = 0; row < dimensions.rows; row++)
        {
            for (int col = 0; col < dimensions.cols; col++)
            {
                const LUTEntry& entry = lut[row][col];
                file.write(reinterpret_cast<const char*>(&entry.r), sizeof(float));
                file.write(reinterpret_cast<const char*>(&entry.g), sizeof(float));
                file.write(reinterpret_cast<const char*>(&entry.b), sizeof(float));
                file.write(reinterpret_cast<const char*>(&entry.a), sizeof(float));
            }
        }

        file.close();

        if (file.fail())
        {
            std::cerr << "Failed to write DDS file: " << path << std::endl;
            return false;
        }

        return true;
    }
    catch (const std::exception& e)
    {
        std::cerr << "Error saving DDS: " << e.what() << std::endl;
        return false;
    }
}
