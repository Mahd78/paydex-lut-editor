#include "DdsReader.h"
#include "Logger.h"
#include "half.hpp"
#include <fstream>
#include <vector>
#include <sstream>
#include <iomanip>

// ... (DDS structures and constants remain the same) ...
#define FOURCC_DXT1 0x31545844
#define FOURCC_DXT3 0x33545844
#define FOURCC_DXT5 0x35545844
#define FOURCC_DX10 0x30315844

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
    uint32_t height;
    uint32_t width;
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

// Constants
const uint32_t PIXEL_FORMAT_FLAG_FOURCC = 0x4;
const uint32_t PIXEL_FORMAT_FLAG_RGB = 0x40;

const uint32_t DXGI_FORMAT_R32G32B32A32_FLOAT = 2;
const uint32_t DXGI_FORMAT_R16G16B16A16_FLOAT = 10;
const uint32_t DXGI_FORMAT_R8G8B8A8_UNORM = 28;


// --- Helper to format messages ---
template <typename T>
std::string to_hex_string(T i) {
    std::stringstream stream;
    stream << "0x" << std::setfill('0') << std::setw(sizeof(T) * 2) << std::hex << i;
    return stream.str();
}

void PrintDDSHeaderInfo(const DDSHeader& header) {
    Logger::getInstance().info("--- DDS Header Info ---");
    Logger::getInstance().info("  Dimensions: " + std::to_string(header.width) + "x" + std::to_string(header.height));
    Logger::getInstance().info("  MipMapCount: " + std::to_string(header.mipMapCount));
    Logger::getInstance().info("  PixelFormat Flags: " + to_hex_string(header.pixelFormat.flags));
    if (header.pixelFormat.flags & PIXEL_FORMAT_FLAG_FOURCC) {
        char fourCC[5] = {0};
        memcpy(fourCC, &header.pixelFormat.fourCC, 4);
        Logger::getInstance().info("  FourCC: " + std::string(fourCC) + " (" + to_hex_string(header.pixelFormat.fourCC) + ")");
    }
    if (header.pixelFormat.flags & PIXEL_FORMAT_FLAG_RGB) {
        Logger::getInstance().info("  RGB Bit Count: " + std::to_string(header.pixelFormat.rgbBitCount));
        Logger::getInstance().info("  Masks (R,G,B,A): " + to_hex_string(header.pixelFormat.rBitMask) +
                     ", " + to_hex_string(header.pixelFormat.gBitMask) +
                     ", " + to_hex_string(header.pixelFormat.bBitMask) +
                     ", " + to_hex_string(header.pixelFormat.aBitMask));
    }
    Logger::getInstance().info("-----------------------");
}

// Decompression function stubs
void DecompressDXT1(uint32_t w, uint32_t h, const std::vector<uint8_t>& d, LUTGrid& l) {
    Logger::getInstance().warning("DXT1 decompression is not yet implemented.");
}
void DecompressDXT3(uint32_t w, uint32_t h, const std::vector<uint8_t>& d, LUTGrid& l) {
    Logger::getInstance().warning("DXT3 decompression is not yet implemented.");
}
void DecompressDXT5(uint32_t w, uint32_t h, const std::vector<uint8_t>& d, LUTGrid& l) {
    Logger::getInstance().warning("DXT5 decompression is not yet implemented.");
}


bool DdsReader::load(const std::string& path,
                     LUTGrid& lut,
                     LUTDimensions& dimensions)
{
    try
    {
        std::ifstream file(path, std::ios::binary);
        if (!file.is_open())
        {
            Logger::getInstance().error("Failed to open DDS file for reading: " + path);
            return false;
        }

        char magic[4];
        file.read(magic, 4);
        if (std::strncmp(magic, "DDS ", 4) != 0)
        {
            Logger::getInstance().error("Invalid DDS file: missing magic number.");
            return false;
        }
        Logger::getInstance().info("DDS magic number verified.");

        DDSHeader header;
        file.read(reinterpret_cast<char*>(&header), sizeof(header));
        if (file.fail())
        {
            Logger::getInstance().error("Failed to read DDS header.");
            return false;
        }
        Logger::getInstance().info("DDS header read successfully.");

        PrintDDSHeaderInfo(header);

        if (header.size != 124) {
            Logger::getInstance().error("Invalid DDS header size. Expected 124, got " + std::to_string(header.size) + ".");
            return false;
        }
        if (header.pixelFormat.size != 32) {
            Logger::getInstance().error("Invalid DDS pixel format size. Expected 32, got " + std::to_string(header.pixelFormat.size) + ".");
            return false;
        }

        dimensions.rows = static_cast<int>(header.height);
        dimensions.cols = static_cast<int>(header.width);

        if (dimensions.rows <= 0 || dimensions.cols <= 0) {
            Logger::getInstance().error("Invalid DDS dimensions: " + std::to_string(dimensions.cols) + "x" + std::to_string(dimensions.rows));
            return false;
        }

        lut.assign(dimensions.rows, std::vector<LUTEntry>(dimensions.cols));
        if (header.pixelFormat.flags & PIXEL_FORMAT_FLAG_FOURCC && header.pixelFormat.fourCC == FOURCC_DX10)
        {
            Logger::getInstance().info("DX10 format detected.");
            DXT10Header dxt10Header;
            file.read(reinterpret_cast<char*>(&dxt10Header), sizeof(dxt10Header));
            if (file.fail()) {
                Logger::getInstance().error("Failed to read DXT10 header.");
                return false;
            }

            Logger::getInstance().info("DXGI Format: " + std::to_string(dxt10Header.dxgiFormat));

            switch (dxt10Header.dxgiFormat)
            {
                case DXGI_FORMAT_R32G32B32A32_FLOAT:
                {
                    Logger::getInstance().info("Reading R32G32B32A32_FLOAT data.");
                    for (int row = 0; row < dimensions.rows; ++row) {
                        for (int col = 0; col < dimensions.cols; ++col) {
                            file.read(reinterpret_cast<char*>(&lut[row][col].r), sizeof(float));
                            file.read(reinterpret_cast<char*>(&lut[row][col].g), sizeof(float));
                            file.read(reinterpret_cast<char*>(&lut[row][col].b), sizeof(float));
                            file.read(reinterpret_cast<char*>(&lut[row][col].a), sizeof(float));
                        }
                    }
                    break;
                }
                case DXGI_FORMAT_R16G16B16A16_FLOAT:
                {
                    Logger::getInstance().info("Reading and converting R16G16B16A16_FLOAT data.");
                    for (int row = 0; row < dimensions.rows; ++row) {
                        for (int col = 0; col < dimensions.cols; ++col) {
                            // Read 4 half-precision float values (4 * 16 bits = 8 bytes)
                            uint16_t half_pixel[4];
                            file.read(reinterpret_cast<char*>(half_pixel), 8);
                            if (file.fail()) {
                                Logger::getInstance().error("Failed to read half-float pixel data at row " + std::to_string(row) + ", col " + std::to_string(col));
                                return false;
                            }
                            
                            // Use half_float::half::from_bits() to interpret the raw uint16_t data
                            // as a half-precision float, which is then converted to a standard float.
                            lut[row][col].r = *reinterpret_cast<half_float::half*>(&half_pixel[0]);
                            lut[row][col].g = *reinterpret_cast<half_float::half*>(&half_pixel[1]);
                            lut[row][col].b = *reinterpret_cast<half_float::half*>(&half_pixel[2]);
                            lut[row][col].a = *reinterpret_cast<half_float::half*>(&half_pixel[3]);
                        }
                    }
                    break;
                }
                case DXGI_FORMAT_R8G8B8A8_UNORM:
                {
                    Logger::getInstance().info("Reading R8G8B8A8_UNORM data.");
                    for (int row = 0; row < dimensions.rows; ++row) {
                        for (int col = 0; col < dimensions.cols; ++col) {
                            uint8_t pixel[4];
                            file.read(reinterpret_cast<char*>(pixel), 4);
                            // Convert from 0-255 integer to 0.0-1.0 float
                            lut[row][col].r = pixel[0] / 255.0f;
                            lut[row][col].g = pixel[1] / 255.0f;
                            lut[row][col].b = pixel[2] / 255.0f;
                            lut[row][col].a = pixel[3] / 255.0f;
                        }
                    }
                    break;
                }
                default:
                {
                    Logger::getInstance().error("Unsupported DXGI format: " + std::to_string(dxt10Header.dxgiFormat));
                    return false;
                }
            }
        }
        else
        {
            Logger::getInstance().error("Unknown or unsupported pixel format.");
            return false;
        }

        file.close();
        return true;
    }
    catch (const std::exception& e)
    {
        Logger::getInstance().error("Exception caught while loading DDS: " + std::string(e.what()));
        return false;
    }
}