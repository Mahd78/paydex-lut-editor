#include "DdsReader.h"

#include <iostream>
#include <fstream>
#include <exception>
#include <string>
#include <cstring>

// DDS header structures matching the DdsWriter implementation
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

// Constants matching DdsWriter implementation
const uint32_t PIXEL_FORMAT_FLAG_FOURCC = 0x4;
const uint32_t DXGI_FORMAT_R32G32B32A32_FLOAT = 2;

bool DdsReader::load(const std::string& path,
                     LUTGrid& lut,
                     LUTDimensions& dimensions)
{
    try
    {
        std::ifstream file(path, std::ios::binary);
        if (!file.is_open())
        {
            std::cerr << "Failed to open DDS file for reading: " << path << std::endl;
            return false;
        }

        // Read and verify DDS magic number
        char magic[4];
        file.read(magic, 4);
        if (std::strncmp(magic, "DDS ", 4) != 0)
        {
            std::cerr << "Invalid DDS file: missing magic number" << std::endl;
            return false;
        }

        // Read DDS header
        DDSHeader header;
        file.read(reinterpret_cast<char*>(&header), sizeof(header));
        
        if (file.fail())
        {
            std::cerr << "Failed to read DDS header" << std::endl;
            return false;
        }

        // Verify header size
        if (header.size != 124)
        {
            std::cerr << "Invalid DDS header size: " << header.size << std::endl;
            return false;
        }

        // Check if this is a DX10 format
        bool isDX10 = false;
        if (header.pixelFormat.flags & PIXEL_FORMAT_FLAG_FOURCC)
        {
            uint32_t fourCC = header.pixelFormat.fourCC;
            if (fourCC == (('0' << 24) | ('1' << 16) | ('X' << 8) | 'D')) // "DX10"
            {
                isDX10 = true;
            }
        }

        if (isDX10)
        {
            // Read DXT10 header
            DXT10Header dxt10Header;
            file.read(reinterpret_cast<char*>(&dxt10Header), sizeof(dxt10Header));
            
            if (file.fail())
            {
                std::cerr << "Failed to read DXT10 header" << std::endl;
                return false;
            }

            // Verify format is R32G32B32A32_FLOAT
            if (dxt10Header.dxgiFormat != DXGI_FORMAT_R32G32B32A32_FLOAT)
            {
                std::cerr << "Unsupported DDS format. Expected R32G32B32A32_FLOAT, got: " << dxt10Header.dxgiFormat << std::endl;
                return false;
            }
        }
        else
        {
            std::cerr << "Only DX10 format DDS files are supported" << std::endl;
            return false;
        }

        // Set dimensions (note: width/height are swapped compared to our row/col convention)
        dimensions.rows = static_cast<int>(header.width);
        dimensions.cols = static_cast<int>(header.height);

        std::cout << "Loading DDS with dimensions: " << dimensions.rows << "x" << dimensions.cols << std::endl;

        // Validate dimensions
        if (dimensions.rows <= 0 || dimensions.cols <= 0)
        {
            std::cerr << "Invalid DDS dimensions: " << dimensions.rows << "x" << dimensions.cols << std::endl;
            return false;
        }

        // Check if dimensions match expected LUT sizes
        if (!((dimensions.rows == 5 && dimensions.cols == 23) || 
              (dimensions.rows == 8 && dimensions.cols == 23)))
        {
            std::cerr << "Warning: Unusual LUT dimensions: " << dimensions.rows << "x" << dimensions.cols << std::endl;
            std::cerr << "Expected 5x23 or 8x23" << std::endl;
        }

        // Resize LUT grid
        lut.clear();
        lut.resize(dimensions.rows);
        for (int row = 0; row < dimensions.rows; row++)
        {
            lut[row].resize(dimensions.cols);
        }

        // Read pixel data
        for (int row = 0; row < dimensions.rows; row++)
        {
            for (int col = 0; col < dimensions.cols; col++)
            {
                LUTEntry& entry = lut[row][col];
                
                file.read(reinterpret_cast<char*>(&entry.r), sizeof(float));
                file.read(reinterpret_cast<char*>(&entry.g), sizeof(float));
                file.read(reinterpret_cast<char*>(&entry.b), sizeof(float));
                file.read(reinterpret_cast<char*>(&entry.a), sizeof(float));
                
                if (file.fail())
                {
                    std::cerr << "Failed to read pixel data at row " << row << ", col " << col << std::endl;
                    return false;
                }

                // Clear descriptions (they're not stored in DDS)
                for (int i = 0; i < 4; i++)
                {
                    entry.descriptions[i].clear();
                }
            }
        }

        file.close();

        std::cout << "Successfully loaded DDS file: " << path << std::endl;
        return true;
    }
    catch (const std::exception& e)
    {
        std::cerr << "Error loading DDS: " << e.what() << std::endl;
        return false;
    }
}
