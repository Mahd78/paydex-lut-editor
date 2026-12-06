#include "DdsReader.h"
#include "Logger.h"
#include "half.hpp"
#include <algorithm>
#include <array>
#include <climits>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <limits>
#include <vector>
#include <sstream>
#include <iomanip>
#include <stdexcept>

// ... (DDS structures and constants remain the same) ...
#define FOURCC_DXT1 0x31545844
#define FOURCC_DXT3 0x33545844
#define FOURCC_DXT5 0x35545844
#define FOURCC_DX10 0x30315844
#define FOURCC_ATI1 0x31495441
#define FOURCC_BC4U 0x55344342
#define FOURCC_BC4S 0x53344342
#define FOURCC_ATI2 0x32495441
#define FOURCC_BC5U 0x55354342
#define FOURCC_BC5S 0x53354342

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
const uint32_t DDS_HEADER_FLAG_PITCH = 0x8;

const uint32_t DXGI_FORMAT_R32G32B32A32_FLOAT = 2;
const uint32_t DXGI_FORMAT_R16G16B16A16_FLOAT = 10;
const uint32_t DXGI_FORMAT_R8G8B8A8_TYPELESS = 27;
const uint32_t DXGI_FORMAT_R8G8B8A8_UNORM = 28;
const uint32_t DXGI_FORMAT_R8G8B8A8_UNORM_SRGB = 29;
const uint32_t DXGI_FORMAT_B8G8R8A8_UNORM = 87;
const uint32_t DXGI_FORMAT_B8G8R8X8_UNORM = 88;
const uint32_t DXGI_FORMAT_B8G8R8A8_UNORM_SRGB = 91;
const uint32_t DXGI_FORMAT_B8G8R8X8_UNORM_SRGB = 93;
const uint32_t DXGI_FORMAT_BC1_TYPELESS = 70;
const uint32_t DXGI_FORMAT_BC1_UNORM = 71;
const uint32_t DXGI_FORMAT_BC1_UNORM_SRGB = 72;
const uint32_t DXGI_FORMAT_BC2_TYPELESS = 73;
const uint32_t DXGI_FORMAT_BC2_UNORM = 74;
const uint32_t DXGI_FORMAT_BC2_UNORM_SRGB = 75;
const uint32_t DXGI_FORMAT_BC3_TYPELESS = 76;
const uint32_t DXGI_FORMAT_BC3_UNORM = 77;
const uint32_t DXGI_FORMAT_BC3_UNORM_SRGB = 78;
const uint32_t DXGI_FORMAT_BC4_TYPELESS = 79;
const uint32_t DXGI_FORMAT_BC4_UNORM = 80;
const uint32_t DXGI_FORMAT_BC4_SNORM = 81;
const uint32_t DXGI_FORMAT_BC5_TYPELESS = 82;
const uint32_t DXGI_FORMAT_BC5_UNORM = 83;
const uint32_t DXGI_FORMAT_BC5_SNORM = 84;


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

struct Rgba8
{
    uint8_t r, g, b, a;
};

enum class BlockFormat
{
    BC1,
    BC2,
    BC3,
    BC4Unorm,
    BC4Snorm,
    BC5Unorm,
    BC5Snorm
};

float DecodeMaskedChannel(uint32_t pixel, uint32_t mask, float defaultValue)
{
    if (mask == 0)
    {
        return defaultValue;
    }

    uint32_t shift = 0;
    while (((mask >> shift) & 1u) == 0u)
    {
        ++shift;
    }
    const uint32_t maximum = mask >> shift;
    return static_cast<float>((pixel & mask) >> shift) / static_cast<float>(maximum);
}

Rgba8 DecodeRgb565(uint16_t value)
{
    const uint8_t r5 = static_cast<uint8_t>((value >> 11) & 0x1f);
    const uint8_t g6 = static_cast<uint8_t>((value >> 5) & 0x3f);
    const uint8_t b5 = static_cast<uint8_t>(value & 0x1f);
    return {
        static_cast<uint8_t>((r5 << 3) | (r5 >> 2)),
        static_cast<uint8_t>((g6 << 2) | (g6 >> 4)),
        static_cast<uint8_t>((b5 << 3) | (b5 >> 2)),
        255
    };
}

void DecodeColorBlock(const uint8_t* block, bool forceFourColors, std::array<Rgba8, 16>& pixels)
{
    const uint16_t color0 = static_cast<uint16_t>(block[0] | (block[1] << 8));
    const uint16_t color1 = static_cast<uint16_t>(block[2] | (block[3] << 8));
    std::array<Rgba8, 4> palette = {DecodeRgb565(color0), DecodeRgb565(color1), {}, {}};

    if (color0 > color1 || forceFourColors)
    {
        palette[2] = {
            static_cast<uint8_t>((2 * palette[0].r + palette[1].r) / 3),
            static_cast<uint8_t>((2 * palette[0].g + palette[1].g) / 3),
            static_cast<uint8_t>((2 * palette[0].b + palette[1].b) / 3),
            255
        };
        palette[3] = {
            static_cast<uint8_t>((palette[0].r + 2 * palette[1].r) / 3),
            static_cast<uint8_t>((palette[0].g + 2 * palette[1].g) / 3),
            static_cast<uint8_t>((palette[0].b + 2 * palette[1].b) / 3),
            255
        };
    }
    else
    {
        palette[2] = {
            static_cast<uint8_t>((palette[0].r + palette[1].r) / 2),
            static_cast<uint8_t>((palette[0].g + palette[1].g) / 2),
            static_cast<uint8_t>((palette[0].b + palette[1].b) / 2),
            255
        };
        palette[3] = {0, 0, 0, 0};
    }

    const uint32_t indices = static_cast<uint32_t>(block[4]) |
        (static_cast<uint32_t>(block[5]) << 8) |
        (static_cast<uint32_t>(block[6]) << 16) |
        (static_cast<uint32_t>(block[7]) << 24);
    for (size_t pixel = 0; pixel < pixels.size(); ++pixel)
    {
        pixels[pixel] = palette[(indices >> (2 * pixel)) & 0x3];
    }
}

void DecodeAlphaBlock(const uint8_t* block, bool signedValues, std::array<float, 16>& values)
{
    std::array<float, 8> palette{};
    uint64_t indices = 0;
    for (int byte = 0; byte < 6; ++byte)
    {
        indices |= static_cast<uint64_t>(block[2 + byte]) << (8 * byte);
    }

    if (signedValues)
    {
        const int endpoint0 = std::max(-127, static_cast<int>(static_cast<int8_t>(block[0])));
        const int endpoint1 = std::max(-127, static_cast<int>(static_cast<int8_t>(block[1])));
        palette[0] = endpoint0 / 127.0f;
        palette[1] = endpoint1 / 127.0f;
        if (endpoint0 > endpoint1)
        {
            for (int i = 2; i < 8; ++i)
            {
                palette[i] = ((8 - i) * endpoint0 + (i - 1) * endpoint1) / (7.0f * 127.0f);
            }
        }
        else
        {
            for (int i = 2; i < 6; ++i)
            {
                palette[i] = ((6 - i) * endpoint0 + (i - 1) * endpoint1) / (5.0f * 127.0f);
            }
            palette[6] = -1.0f;
            palette[7] = 1.0f;
        }
    }
    else
    {
        const int endpoint0 = block[0];
        const int endpoint1 = block[1];
        palette[0] = endpoint0 / 255.0f;
        palette[1] = endpoint1 / 255.0f;
        if (endpoint0 > endpoint1)
        {
            for (int i = 2; i < 8; ++i)
            {
                palette[i] = ((8 - i) * endpoint0 + (i - 1) * endpoint1) / (7.0f * 255.0f);
            }
        }
        else
        {
            for (int i = 2; i < 6; ++i)
            {
                palette[i] = ((6 - i) * endpoint0 + (i - 1) * endpoint1) / (5.0f * 255.0f);
            }
            palette[6] = 0.0f;
            palette[7] = 1.0f;
        }
    }

    for (size_t pixel = 0; pixel < values.size(); ++pixel)
    {
        values[pixel] = palette[(indices >> (3 * pixel)) & 0x7];
    }
}

bool DecodeBlockCompressed(std::ifstream& file, uint32_t width, uint32_t height,
                           BlockFormat format, LUTGrid& lut)
{
    const bool singleChannel =
        format == BlockFormat::BC4Unorm || format == BlockFormat::BC4Snorm;
    const bool doubleChannel =
        format == BlockFormat::BC5Unorm || format == BlockFormat::BC5Snorm;
    const size_t blockSize =
        (format == BlockFormat::BC1 || singleChannel) ? 8 : 16;
    const uint64_t blocksWide = (static_cast<uint64_t>(width) + 3) / 4;
    const uint64_t blocksHigh = (static_cast<uint64_t>(height) + 3) / 4;
    const uint64_t blockCount = blocksWide * blocksHigh;
    if (blockCount > std::numeric_limits<size_t>::max() / blockSize ||
        blockCount * blockSize > static_cast<uint64_t>(std::numeric_limits<std::streamsize>::max()))
    {
        Logger::getInstance().error("DDS compressed data size exceeds supported limits.");
        return false;
    }

    std::vector<uint8_t> data(static_cast<size_t>(blockCount * blockSize));
    file.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(data.size()));
    if (file.fail())
    {
        Logger::getInstance().error("DDS compressed pixel data is truncated.");
        return false;
    }

    size_t blockOffset = 0;
    for (uint32_t blockY = 0; blockY < blocksHigh; ++blockY)
    {
        for (uint32_t blockX = 0; blockX < blocksWide; ++blockX)
        {
            const uint8_t* block = data.data() + blockOffset;
            std::array<Rgba8, 16> colors{};
            std::array<float, 16> channel0{};
            std::array<float, 16> channel1{};

            if (format == BlockFormat::BC1)
            {
                DecodeColorBlock(block, false, colors);
            }
            else if (format == BlockFormat::BC2)
            {
                DecodeColorBlock(block + 8, true, colors);
                for (size_t pixel = 0; pixel < colors.size(); ++pixel)
                {
                    const uint8_t alpha = block[pixel / 2] >> ((pixel % 2) * 4);
                    colors[pixel].a = static_cast<uint8_t>((alpha & 0xf) * 17);
                }
            }
            else if (format == BlockFormat::BC3)
            {
                DecodeColorBlock(block + 8, true, colors);
                DecodeAlphaBlock(block, false, channel0);
                for (size_t pixel = 0; pixel < colors.size(); ++pixel)
                {
                    colors[pixel].a = static_cast<uint8_t>(channel0[pixel] * 255.0f + 0.5f);
                }
            }
            else
            {
                const bool signedValues =
                    format == BlockFormat::BC4Snorm || format == BlockFormat::BC5Snorm;
                DecodeAlphaBlock(block, signedValues, channel0);
                if (doubleChannel)
                {
                    DecodeAlphaBlock(block + 8, signedValues, channel1);
                }
            }

            for (uint32_t pixelY = 0; pixelY < 4; ++pixelY)
            {
                const uint32_t y = blockY * 4 + pixelY;
                if (y >= height)
                {
                    continue;
                }
                for (uint32_t pixelX = 0; pixelX < 4; ++pixelX)
                {
                    const uint32_t x = blockX * 4 + pixelX;
                    if (x >= width)
                    {
                        continue;
                    }

                    const size_t pixel = pixelY * 4 + pixelX;
                    LUTEntry& destination = lut[y][x];
                    if (singleChannel || doubleChannel)
                    {
                        destination.r = channel0[pixel];
                        destination.g = doubleChannel ? channel1[pixel] : 0.0f;
                        destination.b = 0.0f;
                        destination.a = 1.0f;
                    }
                    else
                    {
                        destination.r = colors[pixel].r / 255.0f;
                        destination.g = colors[pixel].g / 255.0f;
                        destination.b = colors[pixel].b / 255.0f;
                        destination.a = colors[pixel].a / 255.0f;
                    }
                }
            }

            blockOffset += blockSize;
        }
    }

    return true;
}


bool DdsReader::load(const std::string& path,
                     LUTGrid& lut,
                     LUTDimensions& dimensions,
                     bool* isRgba32Float)
{
    if (isRgba32Float)
    {
        *isRgba32Float = false;
    }

    try
    {
        std::ifstream file(path, std::ios::binary);
        if (!file.is_open())
        {
            Logger::getInstance().error("Failed to open DDS file for reading: " + path);
            return false;
        }

        char magic[4];
        if (!file.read(magic, sizeof(magic)) || std::strncmp(magic, "DDS ", 4) != 0)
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

        if (header.height > INT_MAX || header.width > INT_MAX)
        {
            Logger::getInstance().error("DDS dimensions exceed supported limits.");
            return false;
        }

        dimensions.rows = static_cast<int>(header.height);
        dimensions.cols = static_cast<int>(header.width);

        if (dimensions.rows <= 0 || dimensions.cols <= 0) {
            Logger::getInstance().error("Invalid DDS dimensions: " + std::to_string(dimensions.cols) + "x" + std::to_string(dimensions.rows));
            return false;
        }
        if (static_cast<uint64_t>(dimensions.rows) * dimensions.cols > MAX_EDITABLE_PIXEL_COUNT)
        {
            Logger::getInstance().error("DDS texture exceeds the 16-megapixel editing limit.");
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
            if (dxt10Header.resourceDimension != 3 || dxt10Header.arraySize != 1 ||
                (dxt10Header.miscFlag & 0x4) != 0)
            {
                Logger::getInstance().error("Only single 2D DDS textures are supported.");
                return false;
            }

            switch (dxt10Header.dxgiFormat)
            {
                case DXGI_FORMAT_R32G32B32A32_FLOAT:
                {
                    if (isRgba32Float)
                    {
                        const uint64_t expectedPitch =
                            static_cast<uint64_t>(header.width) * sizeof(float) * 4;
                        *isRgba32Float = header.mipMapCount <= 1 &&
                            (!(header.flags & DDS_HEADER_FLAG_PITCH) ||
                             header.pitchOrLinearSize == expectedPitch);
                    }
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
                case DXGI_FORMAT_R8G8B8A8_TYPELESS:
                case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB:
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
                case DXGI_FORMAT_B8G8R8A8_UNORM:
                case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB:
                case DXGI_FORMAT_B8G8R8X8_UNORM:
                case DXGI_FORMAT_B8G8R8X8_UNORM_SRGB:
                {
                    const bool hasAlpha =
                        dxt10Header.dxgiFormat == DXGI_FORMAT_B8G8R8A8_UNORM ||
                        dxt10Header.dxgiFormat == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
                    for (int row = 0; row < dimensions.rows; ++row)
                    {
                        for (int col = 0; col < dimensions.cols; ++col)
                        {
                            uint8_t pixel[4];
                            file.read(reinterpret_cast<char*>(pixel), 4);
                            lut[row][col].r = pixel[2] / 255.0f;
                            lut[row][col].g = pixel[1] / 255.0f;
                            lut[row][col].b = pixel[0] / 255.0f;
                            lut[row][col].a = hasAlpha ? pixel[3] / 255.0f : 1.0f;
                        }
                    }
                    break;
                }
                case DXGI_FORMAT_BC1_TYPELESS:
                case DXGI_FORMAT_BC1_UNORM:
                case DXGI_FORMAT_BC1_UNORM_SRGB:
                    if (!DecodeBlockCompressed(file, header.width, header.height, BlockFormat::BC1, lut))
                        return false;
                    break;
                case DXGI_FORMAT_BC2_TYPELESS:
                case DXGI_FORMAT_BC2_UNORM:
                case DXGI_FORMAT_BC2_UNORM_SRGB:
                    if (!DecodeBlockCompressed(file, header.width, header.height, BlockFormat::BC2, lut))
                        return false;
                    break;
                case DXGI_FORMAT_BC3_TYPELESS:
                case DXGI_FORMAT_BC3_UNORM:
                case DXGI_FORMAT_BC3_UNORM_SRGB:
                    if (!DecodeBlockCompressed(file, header.width, header.height, BlockFormat::BC3, lut))
                        return false;
                    break;
                case DXGI_FORMAT_BC4_TYPELESS:
                case DXGI_FORMAT_BC4_UNORM:
                    if (!DecodeBlockCompressed(file, header.width, header.height, BlockFormat::BC4Unorm, lut))
                        return false;
                    break;
                case DXGI_FORMAT_BC4_SNORM:
                    if (!DecodeBlockCompressed(file, header.width, header.height, BlockFormat::BC4Snorm, lut))
                        return false;
                    break;
                case DXGI_FORMAT_BC5_TYPELESS:
                case DXGI_FORMAT_BC5_UNORM:
                    if (!DecodeBlockCompressed(file, header.width, header.height, BlockFormat::BC5Unorm, lut))
                        return false;
                    break;
                case DXGI_FORMAT_BC5_SNORM:
                    if (!DecodeBlockCompressed(file, header.width, header.height, BlockFormat::BC5Snorm, lut))
                        return false;
                    break;
                default:
                {
                    Logger::getInstance().error("Unsupported DXGI format: " + std::to_string(dxt10Header.dxgiFormat));
                    return false;
                }
            }
            if (file.fail())
            {
                Logger::getInstance().error("DDS pixel data is truncated.");
                return false;
            }
        }
        else
        {
            if (header.pixelFormat.flags & PIXEL_FORMAT_FLAG_RGB)
            {
                const uint32_t bitsPerPixel = header.pixelFormat.rgbBitCount;
                if (bitsPerPixel != 16 && bitsPerPixel != 24 && bitsPerPixel != 32)
                {
                    Logger::getInstance().error("Unsupported DDS RGB bit depth: " +
                                                std::to_string(bitsPerPixel));
                    return false;
                }
                if (header.pixelFormat.rBitMask == 0 || header.pixelFormat.gBitMask == 0 ||
                    header.pixelFormat.bBitMask == 0)
                {
                    Logger::getInstance().error("DDS RGB pixel masks are incomplete.");
                    return false;
                }

                const uint32_t bytesPerPixel = bitsPerPixel / 8;
                const uint64_t rowBytes = static_cast<uint64_t>(header.width) * bytesPerPixel;
                uint64_t rowPitch = rowBytes;
                if ((header.flags & DDS_HEADER_FLAG_PITCH) != 0 &&
                    header.pitchOrLinearSize >= rowBytes)
                {
                    rowPitch = header.pitchOrLinearSize;
                }
                if (rowPitch < rowBytes || rowPitch - rowBytes > 4096 ||
                    rowPitch > static_cast<uint64_t>(std::numeric_limits<std::streamsize>::max()))
                {
                    Logger::getInstance().error("Invalid DDS row pitch.");
                    return false;
                }

                std::vector<uint8_t> rowData(static_cast<size_t>(rowPitch));
                for (int row = 0; row < dimensions.rows; ++row)
                {
                    file.read(reinterpret_cast<char*>(rowData.data()),
                              static_cast<std::streamsize>(rowData.size()));
                    if (file.fail())
                    {
                        Logger::getInstance().error("DDS RGB pixel data is truncated.");
                        return false;
                    }

                    for (int col = 0; col < dimensions.cols; ++col)
                    {
                        uint32_t pixel = 0;
                        const size_t offset = static_cast<size_t>(col) * bytesPerPixel;
                        for (uint32_t byte = 0; byte < bytesPerPixel; ++byte)
                        {
                            pixel |= static_cast<uint32_t>(rowData[offset + byte]) << (8 * byte);
                        }

                        LUTEntry& destination = lut[row][col];
                        destination.r = DecodeMaskedChannel(pixel, header.pixelFormat.rBitMask, 0.0f);
                        destination.g = DecodeMaskedChannel(pixel, header.pixelFormat.gBitMask, 0.0f);
                        destination.b = DecodeMaskedChannel(pixel, header.pixelFormat.bBitMask, 0.0f);
                        destination.a = DecodeMaskedChannel(pixel, header.pixelFormat.aBitMask, 1.0f);
                    }
                }
            }
            else if (header.pixelFormat.flags & PIXEL_FORMAT_FLAG_FOURCC)
            {
                BlockFormat format;
                switch (header.pixelFormat.fourCC)
                {
                    case FOURCC_DXT1:
                        format = BlockFormat::BC1;
                        break;
                    case FOURCC_DXT3:
                        format = BlockFormat::BC2;
                        break;
                    case FOURCC_DXT5:
                        format = BlockFormat::BC3;
                        break;
                    case FOURCC_ATI1:
                    case FOURCC_BC4U:
                        format = BlockFormat::BC4Unorm;
                        break;
                    case FOURCC_BC4S:
                        format = BlockFormat::BC4Snorm;
                        break;
                    case FOURCC_ATI2:
                    case FOURCC_BC5U:
                        format = BlockFormat::BC5Unorm;
                        break;
                    case FOURCC_BC5S:
                        format = BlockFormat::BC5Snorm;
                        break;
                    default:
                        Logger::getInstance().error("Unsupported DDS FourCC: " +
                                                    to_hex_string(header.pixelFormat.fourCC));
                        return false;
                }

                if (!DecodeBlockCompressed(file, header.width, header.height, format, lut))
                    return false;
            }
            else
            {
                Logger::getInstance().error("Unknown or unsupported pixel format.");
                return false;
            }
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