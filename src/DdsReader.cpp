#include "DdsReader.h"
#include "Logger.h"
#include "half.hpp"
#include <algorithm>
#include <array>
#include <climits>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <vector>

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
    uint32_t size, flags, fourCC, rgbBitCount, rBitMask, gBitMask, bBitMask, aBitMask;
};
struct DDSHeader {
    uint32_t size, flags, height, width, pitchOrLinearSize, depth, mipMapCount;
    uint32_t reserved[11];
    DDSPixelFormat pixelFormat;
    uint32_t caps, caps2, caps3, caps4, reserved2;
};
struct DXT10Header {
    uint32_t dxgiFormat, resourceDimension, miscFlag, arraySize, miscFlags2;
};
#pragma pack(pop)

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

template <typename T>
std::string to_hex_string(T i) {
    std::stringstream stream;
    stream << "0x" << std::setfill('0') << std::setw(sizeof(T) * 2) << std::hex << i;
    return stream.str();
}

struct Rgba8 { uint8_t r, g, b, a; };
enum class BlockFormat { BC1, BC2, BC3, BC4Unorm, BC4Snorm, BC5Unorm, BC5Snorm };

float DecodeMaskedChannel(uint32_t pixel, uint32_t mask, float defaultValue)
{
    if (mask == 0) return defaultValue;
    uint32_t shift = 0;
    while (((mask >> shift) & 1u) == 0u) ++shift;
    const uint32_t maximum = mask >> shift;
    return static_cast<float>((pixel & mask) >> shift) / static_cast<float>(maximum);
}

Rgba8 DecodeRgb565(uint16_t value)
{
    const uint8_t r5 = static_cast<uint8_t>((value >> 11) & 0x1f);
    const uint8_t g6 = static_cast<uint8_t>((value >> 5) & 0x3f);
    const uint8_t b5 = static_cast<uint8_t>(value & 0x1f);
    return {static_cast<uint8_t>((r5 << 3) | (r5 >> 2)),
            static_cast<uint8_t>((g6 << 2) | (g6 >> 4)),
            static_cast<uint8_t>((b5 << 3) | (b5 >> 2)), 255};
}

void DecodeColorBlock(const uint8_t* block, bool forceFourColors, std::array<Rgba8, 16>& pixels)
{
    const uint16_t color0 = static_cast<uint16_t>(block[0] | (block[1] << 8));
    const uint16_t color1 = static_cast<uint16_t>(block[2] | (block[3] << 8));
    std::array<Rgba8, 4> palette = {DecodeRgb565(color0), DecodeRgb565(color1), {}, {}};
    if (color0 > color1 || forceFourColors)
    {
        palette[2] = {static_cast<uint8_t>((2 * palette[0].r + palette[1].r) / 3),
                      static_cast<uint8_t>((2 * palette[0].g + palette[1].g) / 3),
                      static_cast<uint8_t>((2 * palette[0].b + palette[1].b) / 3), 255};
        palette[3] = {static_cast<uint8_t>((palette[0].r + 2 * palette[1].r) / 3),
                      static_cast<uint8_t>((palette[0].g + 2 * palette[1].g) / 3),
                      static_cast<uint8_t>((palette[0].b + 2 * palette[1].b) / 3), 255};
    }
    else
    {
        palette[2] = {static_cast<uint8_t>((palette[0].r + palette[1].r) / 2),
                      static_cast<uint8_t>((palette[0].g + palette[1].g) / 2),
                      static_cast<uint8_t>((palette[0].b + palette[1].b) / 2), 255};
        palette[3] = {0, 0, 0, 0};
    }
    const uint32_t indices = static_cast<uint32_t>(block[4]) | (static_cast<uint32_t>(block[5]) << 8) |
                             (static_cast<uint32_t>(block[6]) << 16) | (static_cast<uint32_t>(block[7]) << 24);
    for (size_t pixel = 0; pixel < pixels.size(); ++pixel)
        pixels[pixel] = palette[(indices >> (2 * pixel)) & 0x3];
}

void DecodeAlphaBlock(const uint8_t* block, bool signedValues, std::array<float, 16>& values)
{
    std::array<float, 8> palette{};
    uint64_t indices = 0;
    for (int byte = 0; byte < 6; ++byte)
        indices |= static_cast<uint64_t>(block[2 + byte]) << (8 * byte);

    if (signedValues)
    {
        const int e0 = std::max(-127, static_cast<int>(static_cast<int8_t>(block[0])));
        const int e1 = std::max(-127, static_cast<int>(static_cast<int8_t>(block[1])));
        palette[0] = e0 / 127.0f; palette[1] = e1 / 127.0f;
        if (e0 > e1) { for (int i = 2; i < 8; ++i) palette[i] = ((8 - i) * e0 + (i - 1) * e1) / (7.0f * 127.0f); }
        else { for (int i = 2; i < 6; ++i) palette[i] = ((6 - i) * e0 + (i - 1) * e1) / (5.0f * 127.0f); palette[6] = -1.0f; palette[7] = 1.0f; }
    }
    else
    {
        const int e0 = block[0], e1 = block[1];
        palette[0] = e0 / 255.0f; palette[1] = e1 / 255.0f;
        if (e0 > e1) { for (int i = 2; i < 8; ++i) palette[i] = ((8 - i) * e0 + (i - 1) * e1) / (7.0f * 255.0f); }
        else { for (int i = 2; i < 6; ++i) palette[i] = ((6 - i) * e0 + (i - 1) * e1) / (5.0f * 255.0f); palette[6] = 0.0f; palette[7] = 1.0f; }
    }
    for (size_t pixel = 0; pixel < values.size(); ++pixel)
        values[pixel] = palette[(indices >> (3 * pixel)) & 0x7];
}

bool DecodeBlockCompressed(std::ifstream& file, uint32_t width, uint32_t height, BlockFormat format, LUTGrid& lut)
{
    const bool singleChannel = format == BlockFormat::BC4Unorm || format == BlockFormat::BC4Snorm;
    const bool doubleChannel = format == BlockFormat::BC5Unorm || format == BlockFormat::BC5Snorm;
    const size_t blockSize = (format == BlockFormat::BC1 || singleChannel) ? 8 : 16;
    const uint64_t blocksWide = (static_cast<uint64_t>(width) + 3) / 4;
    const uint64_t blocksHigh = (static_cast<uint64_t>(height) + 3) / 4;
    const uint64_t blockCount = blocksWide * blocksHigh;
    if (blockCount > std::numeric_limits<size_t>::max() / blockSize ||
        blockCount * blockSize > static_cast<uint64_t>(std::numeric_limits<std::streamsize>::max()))
        return false;

    std::vector<uint8_t> data(static_cast<size_t>(blockCount * blockSize));
    file.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(data.size()));
    if (file.fail()) return false;

    size_t blockOffset = 0;
    for (uint32_t blockY = 0; blockY < blocksHigh; ++blockY)
    {
        for (uint32_t blockX = 0; blockX < blocksWide; ++blockX)
        {
            const uint8_t* block = data.data() + blockOffset;
            std::array<Rgba8, 16> colors{};
            std::array<float, 16> c0{}, c1{};

            if (format == BlockFormat::BC1) DecodeColorBlock(block, false, colors);
            else if (format == BlockFormat::BC2)
            {
                DecodeColorBlock(block + 8, true, colors);
                for (size_t p = 0; p < 16; ++p)
                    colors[p].a = static_cast<uint8_t>(((block[p / 2] >> ((p % 2) * 4)) & 0xf) * 17);
            }
            else if (format == BlockFormat::BC3)
            {
                DecodeColorBlock(block + 8, true, colors);
                DecodeAlphaBlock(block, false, c0);
                for (size_t p = 0; p < 16; ++p)
                    colors[p].a = static_cast<uint8_t>(c0[p] * 255.0f + 0.5f);
            }
            else
            {
                const bool signedVals = format == BlockFormat::BC4Snorm || format == BlockFormat::BC5Snorm;
                DecodeAlphaBlock(block, signedVals, c0);
                if (doubleChannel) DecodeAlphaBlock(block + 8, signedVals, c1);
            }

            for (uint32_t py = 0; py < 4; ++py)
            {
                const uint32_t y = blockY * 4 + py;
                if (y >= height) continue;
                for (uint32_t px = 0; px < 4; ++px)
                {
                    const uint32_t x = blockX * 4 + px;
                    if (x >= width) continue;
                    const size_t p = py * 4 + px;
                    LUTEntry& dst = lut[y][x];
                    if (singleChannel || doubleChannel)
                        dst = {c0[p], doubleChannel ? c1[p] : 0.0f, 0.0f, 1.0f};
                    else
                        dst = {colors[p].r / 255.0f, colors[p].g / 255.0f, colors[p].b / 255.0f, colors[p].a / 255.0f};
                }
            }
            blockOffset += blockSize;
        }
    }
    return true;
}

bool DdsReader::load(const std::string& path, LUTGrid& lut, LUTDimensions& dimensions, bool* isRgba32Float)
{
    if (isRgba32Float) *isRgba32Float = false;
    try
    {
        std::ifstream file(path, std::ios::binary);
        if (!file.is_open()) return false;

        char magic[4];
        if (!file.read(magic, 4) || std::strncmp(magic, "DDS ", 4) != 0) return false;

        DDSHeader header{};
        if (!file.read(reinterpret_cast<char*>(&header), sizeof(header))) return false;
        if (header.size != 124 || header.pixelFormat.size != 32) return false;
        if (header.height > INT_MAX || header.width > INT_MAX) return false;

        dimensions.rows = static_cast<int>(header.height);
        dimensions.cols = static_cast<int>(header.width);
        if (dimensions.rows <= 0 || dimensions.cols <= 0) return false;
        if (static_cast<uint64_t>(dimensions.rows) * dimensions.cols > MAX_EDITABLE_PIXEL_COUNT) return false;

        lut.assign(dimensions.rows, std::vector<LUTEntry>(dimensions.cols));
        if ((header.pixelFormat.flags & PIXEL_FORMAT_FLAG_FOURCC) && header.pixelFormat.fourCC == FOURCC_DX10)
        {
            DXT10Header dxt10{};
            if (!file.read(reinterpret_cast<char*>(&dxt10), sizeof(dxt10))) return false;
            if (dxt10.resourceDimension != 3 || dxt10.arraySize != 1 || (dxt10.miscFlag & 0x4) != 0) return false;

            switch (dxt10.dxgiFormat)
            {
                case DXGI_FORMAT_R32G32B32A32_FLOAT:
                {
                    if (isRgba32Float)
                    {
                        const uint64_t expectedPitch = static_cast<uint64_t>(header.width) * sizeof(float) * 4;
                        *isRgba32Float = header.mipMapCount <= 1 && (!(header.flags & DDS_HEADER_FLAG_PITCH) || header.pitchOrLinearSize == expectedPitch);
                    }
                    std::vector<float> rowBuf(static_cast<size_t>(dimensions.cols) * 4);
                    for (int row = 0; row < dimensions.rows; ++row)
                    {
                        if (!file.read(reinterpret_cast<char*>(rowBuf.data()), static_cast<std::streamsize>(rowBuf.size() * sizeof(float)))) return false;
                        for (int col = 0; col < dimensions.cols; ++col)
                        {
                            const size_t i = static_cast<size_t>(col) * 4;
                            lut[row][col] = {rowBuf[i], rowBuf[i + 1], rowBuf[i + 2], rowBuf[i + 3]};
                        }
                    }
                    break;
                }
                case DXGI_FORMAT_R16G16B16A16_FLOAT:
                {
                    std::vector<uint16_t> rowBuf(static_cast<size_t>(dimensions.cols) * 4);
                    for (int row = 0; row < dimensions.rows; ++row)
                    {
                        if (!file.read(reinterpret_cast<char*>(rowBuf.data()), static_cast<std::streamsize>(rowBuf.size() * sizeof(uint16_t)))) return false;
                        for (int col = 0; col < dimensions.cols; ++col)
                        {
                            const size_t i = static_cast<size_t>(col) * 4;
                            half_float::half h[4];
                            std::memcpy(h, &rowBuf[i], sizeof(h));
                            lut[row][col] = {h[0], h[1], h[2], h[3]};
                        }
                    }
                    break;
                }
                case DXGI_FORMAT_R8G8B8A8_UNORM:
                case DXGI_FORMAT_R8G8B8A8_TYPELESS:
                case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB:
                {
                    std::vector<uint8_t> rowBuf(static_cast<size_t>(dimensions.cols) * 4);
                    for (int row = 0; row < dimensions.rows; ++row)
                    {
                        if (!file.read(reinterpret_cast<char*>(rowBuf.data()), static_cast<std::streamsize>(rowBuf.size()))) return false;
                        for (int col = 0; col < dimensions.cols; ++col)
                        {
                            const size_t i = static_cast<size_t>(col) * 4;
                            lut[row][col] = {rowBuf[i] / 255.0f, rowBuf[i + 1] / 255.0f, rowBuf[i + 2] / 255.0f, rowBuf[i + 3] / 255.0f};
                        }
                    }
                    break;
                }
                case DXGI_FORMAT_B8G8R8A8_UNORM:
                case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB:
                case DXGI_FORMAT_B8G8R8X8_UNORM:
                case DXGI_FORMAT_B8G8R8X8_UNORM_SRGB:
                {
                    const bool hasAlpha = dxt10.dxgiFormat == DXGI_FORMAT_B8G8R8A8_UNORM || dxt10.dxgiFormat == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
                    std::vector<uint8_t> rowBuf(static_cast<size_t>(dimensions.cols) * 4);
                    for (int row = 0; row < dimensions.rows; ++row)
                    {
                        if (!file.read(reinterpret_cast<char*>(rowBuf.data()), static_cast<std::streamsize>(rowBuf.size()))) return false;
                        for (int col = 0; col < dimensions.cols; ++col)
                        {
                            const size_t i = static_cast<size_t>(col) * 4;
                            lut[row][col] = {rowBuf[i + 2] / 255.0f, rowBuf[i + 1] / 255.0f, rowBuf[i] / 255.0f, hasAlpha ? rowBuf[i + 3] / 255.0f : 1.0f};
                        }
                    }
                    break;
                }
                case DXGI_FORMAT_BC1_TYPELESS: case DXGI_FORMAT_BC1_UNORM: case DXGI_FORMAT_BC1_UNORM_SRGB:
                    return DecodeBlockCompressed(file, header.width, header.height, BlockFormat::BC1, lut);
                case DXGI_FORMAT_BC2_TYPELESS: case DXGI_FORMAT_BC2_UNORM: case DXGI_FORMAT_BC2_UNORM_SRGB:
                    return DecodeBlockCompressed(file, header.width, header.height, BlockFormat::BC2, lut);
                case DXGI_FORMAT_BC3_TYPELESS: case DXGI_FORMAT_BC3_UNORM: case DXGI_FORMAT_BC3_UNORM_SRGB:
                    return DecodeBlockCompressed(file, header.width, header.height, BlockFormat::BC3, lut);
                case DXGI_FORMAT_BC4_TYPELESS: case DXGI_FORMAT_BC4_UNORM:
                    return DecodeBlockCompressed(file, header.width, header.height, BlockFormat::BC4Unorm, lut);
                case DXGI_FORMAT_BC4_SNORM:
                    return DecodeBlockCompressed(file, header.width, header.height, BlockFormat::BC4Snorm, lut);
                case DXGI_FORMAT_BC5_TYPELESS: case DXGI_FORMAT_BC5_UNORM:
                    return DecodeBlockCompressed(file, header.width, header.height, BlockFormat::BC5Unorm, lut);
                case DXGI_FORMAT_BC5_SNORM:
                    return DecodeBlockCompressed(file, header.width, header.height, BlockFormat::BC5Snorm, lut);
                default:
                    Logger::getInstance().error("Unsupported DXGI format: " + std::to_string(dxt10.dxgiFormat));
                    return false;
            }
        }
        else if (header.pixelFormat.flags & PIXEL_FORMAT_FLAG_RGB)
        {
            const uint32_t bpp = header.pixelFormat.rgbBitCount;
            if ((bpp != 16 && bpp != 24 && bpp != 32) ||
                header.pixelFormat.rBitMask == 0 || header.pixelFormat.gBitMask == 0 || header.pixelFormat.bBitMask == 0)
                return false;

            const uint32_t bytesPerPixel = bpp / 8;
            const uint64_t rowBytes = static_cast<uint64_t>(header.width) * bytesPerPixel;
            uint64_t rowPitch = ((header.flags & DDS_HEADER_FLAG_PITCH) && header.pitchOrLinearSize >= rowBytes) ? header.pitchOrLinearSize : rowBytes;
            if (rowPitch < rowBytes || rowPitch - rowBytes > 4096 || rowPitch > static_cast<uint64_t>(std::numeric_limits<std::streamsize>::max()))
                return false;

            std::vector<uint8_t> rowData(static_cast<size_t>(rowPitch));
            for (int row = 0; row < dimensions.rows; ++row)
            {
                if (!file.read(reinterpret_cast<char*>(rowData.data()), static_cast<std::streamsize>(rowData.size()))) return false;
                for (int col = 0; col < dimensions.cols; ++col)
                {
                    uint32_t pixel = 0;
                    const size_t offset = static_cast<size_t>(col) * bytesPerPixel;
                    for (uint32_t byte = 0; byte < bytesPerPixel; ++byte)
                        pixel |= static_cast<uint32_t>(rowData[offset + byte]) << (8 * byte);
                    lut[row][col] = {
                        DecodeMaskedChannel(pixel, header.pixelFormat.rBitMask, 0.0f),
                        DecodeMaskedChannel(pixel, header.pixelFormat.gBitMask, 0.0f),
                        DecodeMaskedChannel(pixel, header.pixelFormat.bBitMask, 0.0f),
                        DecodeMaskedChannel(pixel, header.pixelFormat.aBitMask, 1.0f)
                    };
                }
            }
        }
        else if (header.pixelFormat.flags & PIXEL_FORMAT_FLAG_FOURCC)
        {
            BlockFormat format;
            switch (header.pixelFormat.fourCC)
            {
                case FOURCC_DXT1: format = BlockFormat::BC1; break;
                case FOURCC_DXT3: format = BlockFormat::BC2; break;
                case FOURCC_DXT5: format = BlockFormat::BC3; break;
                case FOURCC_ATI1: case FOURCC_BC4U: format = BlockFormat::BC4Unorm; break;
                case FOURCC_BC4S: format = BlockFormat::BC4Snorm; break;
                case FOURCC_ATI2: case FOURCC_BC5U: format = BlockFormat::BC5Unorm; break;
                case FOURCC_BC5S: format = BlockFormat::BC5Snorm; break;
                default:
                    Logger::getInstance().error("Unsupported DDS FourCC: " + to_hex_string(header.pixelFormat.fourCC));
                    return false;
            }
            return DecodeBlockCompressed(file, header.width, header.height, format, lut);
        }
        else
        {
            return false;
        }
        return true;
    }
    catch (const std::exception& e)
    {
        Logger::getInstance().error("Exception caught while loading DDS: " + std::string(e.what()));
        return false;
    }
}
