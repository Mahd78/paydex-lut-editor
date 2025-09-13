#include "DdsReader.h"
#include "Logger.h" // Make sure Logger is included

#include <fstream>
#include <vector>
#include <sstream> // For formatting log messages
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

        if (header.pixelFormat.flags & PIXEL_FORMAT_FLAG_FOURCC)
        {
            Logger::getInstance().info("FourCC format detected.");
            switch (header.pixelFormat.fourCC)
            {
                case FOURCC_DXT1: case FOURCC_DXT3: case FOURCC_DXT5:
                {
                    uint32_t blockSize = (header.pixelFormat.fourCC == FOURCC_DXT1) ? 8 : 16;
                    uint32_t compressedSize = ((header.width + 3) / 4) * ((header.height + 3) / 4) * blockSize;
                    std::vector<uint8_t> compressedData(compressedSize);
                    file.read(reinterpret_cast<char*>(compressedData.data()), compressedSize);

                    if (file.fail()) {
                        Logger::getInstance().error("Failed to read compressed pixel data.");
                        return false;
                    }

                    if (header.pixelFormat.fourCC == FOURCC_DXT1) DecompressDXT1(header.width, header.height, compressedData, lut);
                    else if (header.pixelFormat.fourCC == FOURCC_DXT3) DecompressDXT3(header.width, header.height, compressedData, lut);
                    else DecompressDXT5(header.width, header.height, compressedData, lut);
                    break;
                }
                case FOURCC_DX10:
                {
                    Logger::getInstance().info("DX10 format detected.");
                    DXT10Header dxt10Header;
                    file.read(reinterpret_cast<char*>(&dxt10Header), sizeof(dxt10Header));
                    if (file.fail()) {
                        Logger::getInstance().error("Failed to read DXT10 header.");
                        return false;
                    }

                    Logger::getInstance().info("DXGI Format: " + std::to_string(dxt10Header.dxgiFormat));

                    if (dxt10Header.dxgiFormat == DXGI_FORMAT_R32G32B32A32_FLOAT) {
                        Logger::getInstance().info("Reading R32G32B32A32_FLOAT data.");
                        for (int row = 0; row < dimensions.rows; ++row) {
                            for (int col = 0; col < dimensions.cols; ++col) {
                                file.read(reinterpret_cast<char*>(&lut[row][col].r), sizeof(float) * 4);
                                if (file.fail()) {
                                    Logger::getInstance().error("Failed to read pixel data at row " + std::to_string(row) + ", col " + std::to_string(col));
                                    return false;
                                }
                            }
                        }
                    } else {
                        Logger::getInstance().error("Unsupported DX10 format. Expected " + std::to_string(DXGI_FORMAT_R32G32B32A32_FLOAT) 
                                      + ", got " + std::to_string(dxt10Header.dxgiFormat) + ".");
                        return false;
                    }
                    break;
                }
                default:
                    Logger::getInstance().error("Unsupported FourCC format: " + to_hex_string(header.pixelFormat.fourCC) + ".");
                    return false;
            }
        }
        else if (header.pixelFormat.flags & PIXEL_FORMAT_FLAG_RGB)
        {
            Logger::getInstance().info("Uncompressed RGB format detected.");
            int bytesPerPixel = header.pixelFormat.rgbBitCount / 8;
            if (bytesPerPixel != 3 && bytesPerPixel != 4) {
                 Logger::getInstance().error("Unsupported RGB bit count: " + std::to_string(header.pixelFormat.rgbBitCount));
                 return false;
            }

            for (int row = 0; row < dimensions.rows; ++row) {
                for (int col = 0; col < dimensions.cols; ++col) {
                    uint8_t pixel[4] = {0, 0, 0, 255};
                    file.read(reinterpret_cast<char*>(pixel), bytesPerPixel);

                    lut[row][col].r = pixel[2] / 255.0f;
                    lut[row][col].g = pixel[1] / 255.0f;
                    lut[row][col].b = pixel[0] / 255.0f;
                    lut[row][col].a = (bytesPerPixel == 4) ? pixel[3] / 255.0f : 1.0f;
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