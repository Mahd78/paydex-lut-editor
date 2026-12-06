#include "WicImageCodec.h"
#include "Logger.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <limits>
#include <utility>
#include <vector>

namespace
{
bool loadTga(const std::string& path, LUTGrid& pixels, LUTDimensions& dimensions)
{
    try
    {
        std::ifstream input(path, std::ios::binary);
        std::array<uint8_t, 18> header{};
        if (!input.read(reinterpret_cast<char*>(header.data()), header.size()))
        {
            LOG_ERROR("Could not read TGA header: " + path);
            return false;
        }

        const uint8_t imageType = header[2];
        const uint16_t width = static_cast<uint16_t>(header[12] | (header[13] << 8));
        const uint16_t height = static_cast<uint16_t>(header[14] | (header[15] << 8));
        const uint8_t bitsPerPixel = header[16];
        const uint8_t descriptor = header[17];
        const bool grayscale = imageType == 3 || imageType == 11;
        const bool rle = imageType == 10 || imageType == 11;
        const bool trueColor = imageType == 2 || imageType == 10;

        if (header[1] != 0 || (!grayscale && !trueColor) ||
            (descriptor & 0xC0) != 0 ||
            (grayscale ? bitsPerPixel != 8 : bitsPerPixel != 24 && bitsPerPixel != 32) ||
            width == 0 || height == 0 ||
            static_cast<uint64_t>(width) * height > MAX_EDITABLE_PIXEL_COUNT)
        {
            LOG_ERROR("Unsupported or invalid TGA image: " + path);
            return false;
        }

        input.seekg(header[0], std::ios::cur);
        if (!input)
        {
            LOG_ERROR("Could not skip TGA image identifier: " + path);
            return false;
        }

        LUTGrid decoded(height, std::vector<LUTEntry>(width));
        const uint64_t pixelCount = static_cast<uint64_t>(width) * height;
        const size_t bytesPerPixel = bitsPerPixel / 8;
        const bool topOrigin = (descriptor & 0x20) != 0;
        const bool rightOrigin = (descriptor & 0x10) != 0;
        const bool hasAlpha = bitsPerPixel == 32 && (descriptor & 0x0F) != 0;
        uint64_t decodedCount = 0;

        auto decodePixel = [&](const uint8_t* source)
        {
            LUTEntry pixel;
            if (grayscale)
            {
                const float gray = source[0] / 255.0f;
                pixel = {gray, gray, gray, 1.0f};
            }
            else
            {
                pixel = {
                    source[2] / 255.0f,
                    source[1] / 255.0f,
                    source[0] / 255.0f,
                    hasAlpha ? source[3] / 255.0f : 1.0f
                };
            }
            return pixel;
        };

        auto storePixel = [&](uint64_t sourceIndex, const LUTEntry& pixel)
        {
            const uint32_t fileRow = static_cast<uint32_t>(sourceIndex / width);
            const uint32_t fileColumn = static_cast<uint32_t>(sourceIndex % width);
            const uint32_t row = topOrigin ? fileRow : height - 1 - fileRow;
            const uint32_t column = rightOrigin ? width - 1 - fileColumn : fileColumn;
            decoded[row][column] = pixel;
        };

        if (!rle)
        {
            const size_t dataSize = static_cast<size_t>(pixelCount) * bytesPerPixel;
            std::vector<uint8_t> sourcePixels(dataSize);
            if (!input.read(reinterpret_cast<char*>(sourcePixels.data()),
                            static_cast<std::streamsize>(dataSize)))
            {
                LOG_ERROR("Unexpected end of TGA pixel data: " + path);
                return false;
            }

            for (; decodedCount < pixelCount; ++decodedCount)
            {
                const size_t offset = static_cast<size_t>(decodedCount) * bytesPerPixel;
                storePixel(decodedCount, decodePixel(sourcePixels.data() + offset));
            }
        }
        else
        {
            std::array<uint8_t, 512> packetPixels{};
            while (decodedCount < pixelCount)
            {
                uint8_t packetHeader = 0;
                if (!input.read(reinterpret_cast<char*>(&packetHeader), 1))
                {
                    LOG_ERROR("Unexpected end of RLE-compressed TGA data: " + path);
                    return false;
                }

                const uint64_t packetCount = (packetHeader & 0x7F) + 1;
                const bool repeatedPixel = (packetHeader & 0x80) != 0;
                if (packetCount > pixelCount - decodedCount)
                {
                    LOG_ERROR("TGA RLE packet exceeds the image dimensions: " + path);
                    return false;
                }

                if (repeatedPixel)
                {
                    if (!input.read(reinterpret_cast<char*>(packetPixels.data()), bytesPerPixel))
                    {
                        LOG_ERROR("Unexpected end of TGA RLE pixel data: " + path);
                        return false;
                    }
                    const LUTEntry pixel = decodePixel(packetPixels.data());
                    for (uint64_t offset = 0; offset < packetCount; ++offset)
                    {
                        storePixel(decodedCount++, pixel);
                    }
                }
                else
                {
                    const size_t packetBytes = static_cast<size_t>(packetCount) * bytesPerPixel;
                    if (!input.read(reinterpret_cast<char*>(packetPixels.data()),
                                    static_cast<std::streamsize>(packetBytes)))
                    {
                        LOG_ERROR("Unexpected end of TGA raw packet data: " + path);
                        return false;
                    }
                    for (uint64_t offset = 0; offset < packetCount; ++offset)
                    {
                        const size_t pixelOffset = static_cast<size_t>(offset) * bytesPerPixel;
                        storePixel(decodedCount++,
                                   decodePixel(packetPixels.data() + pixelOffset));
                    }
                }
            }
        }

        pixels = std::move(decoded);
        dimensions.rows = height;
        dimensions.cols = width;
        return true;
    }
    catch (const std::exception& e)
    {
        LOG_ERROR("TGA decoding failed for " + path + ": " + e.what());
        return false;
    }
}

bool hasTgaExtension(const std::string& path)
{
    std::string extension = std::filesystem::path(path).extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    return extension == ".tga";
}

bool validTgaDimensions(const LUTDimensions& dimensions)
{
    return dimensions.rows > 0 && dimensions.cols > 0 &&
        dimensions.rows <= 65535 && dimensions.cols <= 65535 &&
        static_cast<uint64_t>(dimensions.rows) * dimensions.cols <= MAX_EDITABLE_PIXEL_COUNT;
}
}

bool WicImageCodec::saveTga(
    const std::string& path, const LUTGrid& pixels, const LUTDimensions& dimensions)
{
    if (!validTgaDimensions(dimensions) ||
        pixels.size() != static_cast<size_t>(dimensions.rows))
    {
        LOG_ERROR("Invalid dimensions for TGA export.");
        return false;
    }
    for (const auto& row : pixels)
    {
        if (row.size() != static_cast<size_t>(dimensions.cols))
        {
            LOG_ERROR("TGA export pixel rows have inconsistent dimensions.");
            return false;
        }
    }

    try
    {
        const size_t byteCount =
            static_cast<size_t>(dimensions.rows) * dimensions.cols * 4;
        std::vector<uint8_t> bgra(byteCount);
        for (int row = 0; row < dimensions.rows; ++row)
        {
            for (int col = 0; col < dimensions.cols; ++col)
            {
                const LUTEntry& pixel = pixels[row][col];
                const float channels[] = {pixel.b, pixel.g, pixel.r, pixel.a};
                const size_t offset =
                    (static_cast<size_t>(row) * dimensions.cols + col) * 4;
                for (size_t channel = 0; channel < 4; ++channel)
                {
                    if (!std::isfinite(channels[channel]))
                    {
                        LOG_ERROR("TGA export encountered a non-finite pixel channel.");
                        return false;
                    }
                    const float normalized = std::clamp(channels[channel], 0.0f, 1.0f);
                    bgra[offset + channel] =
                        static_cast<uint8_t>(std::lround(normalized * 255.0f));
                }
            }
        }

        std::array<uint8_t, 18> header{};
        header[2] = 2;
        header[12] = static_cast<uint8_t>(dimensions.cols & 0xFF);
        header[13] = static_cast<uint8_t>(dimensions.cols >> 8);
        header[14] = static_cast<uint8_t>(dimensions.rows & 0xFF);
        header[15] = static_cast<uint8_t>(dimensions.rows >> 8);
        header[16] = 32;
        header[17] = 0x28;

        std::ofstream output(path, std::ios::binary | std::ios::trunc);
        if (!output)
        {
            LOG_ERROR("Could not open TGA output path: " + path);
            return false;
        }
        output.write(reinterpret_cast<const char*>(header.data()), header.size());
        output.write(reinterpret_cast<const char*>(bgra.data()),
                     static_cast<std::streamsize>(bgra.size()));
        if (!output)
        {
            LOG_ERROR("Could not write TGA output: " + path);
            return false;
        }
        return true;
    }
    catch (const std::exception& e)
    {
        LOG_ERROR("TGA encoding failed for " + path + ": " + e.what());
        return false;
    }
}

#ifdef _WIN32
#include <windows.h>
#undef min
#undef max
#include <ocidl.h>
#include <wincodec.h>
#include <wrl/client.h>

namespace
{
using Microsoft::WRL::ComPtr;

class ComScope
{
public:
    ComScope() : result_(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)) {}
    ~ComScope()
    {
        if (result_ == S_OK || result_ == S_FALSE)
        {
            CoUninitialize();
        }
    }

    bool usable() const
    {
        return SUCCEEDED(result_) || result_ == RPC_E_CHANGED_MODE;
    }

private:
    HRESULT result_;
};

bool createFactory(ComPtr<IWICImagingFactory>& factory)
{
    const HRESULT result = CoCreateInstance(
        CLSID_WICImagingFactory,
        nullptr,
        CLSCTX_INPROC_SERVER,
        IID_PPV_ARGS(factory.GetAddressOf()));
    if (FAILED(result))
    {
        LOG_ERROR("Could not create the Windows Imaging Component factory: " +
                  std::to_string(static_cast<unsigned long>(result)));
        return false;
    }
    return true;
}

bool validDimensions(const LUTDimensions& dimensions)
{
    return dimensions.rows > 0 && dimensions.cols > 0 &&
        static_cast<uint64_t>(dimensions.rows) * static_cast<uint64_t>(dimensions.cols) <=
            MAX_EDITABLE_PIXEL_COUNT;
}
}

bool WicImageCodec::load(const std::string& path, LUTGrid& pixels, LUTDimensions& dimensions)
{
    if (hasTgaExtension(path))
    {
        return loadTga(path, pixels, dimensions);
    }

    ComScope com;
    if (!com.usable())
    {
        LOG_ERROR("Could not initialize COM for image decoding.");
        return false;
    }

    try
    {
        ComPtr<IWICImagingFactory> factory;
        if (!createFactory(factory))
        {
            return false;
        }

        ComPtr<IWICBitmapDecoder> decoder;
        const std::filesystem::path imagePath(path);
        HRESULT result = factory->CreateDecoderFromFilename(
            imagePath.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &decoder);
        if (FAILED(result))
        {
            LOG_ERROR("Could not open image: " + path + " (" +
                      std::to_string(static_cast<unsigned long>(result)) + ")");
            return false;
        }

        ComPtr<IWICBitmapFrameDecode> frame;
        result = decoder->GetFrame(0, &frame);
        if (FAILED(result))
        {
            LOG_ERROR("Could not read the first image frame: " + path);
            return false;
        }

        UINT width = 0;
        UINT height = 0;
        result = frame->GetSize(&width, &height);
        if (FAILED(result) || width == 0 || height == 0 ||
            static_cast<uint64_t>(width) * height > MAX_EDITABLE_PIXEL_COUNT)
        {
            LOG_ERROR("Image dimensions are invalid or exceed the 16-megapixel editing limit: " + path);
            return false;
        }

        const uint64_t stride = static_cast<uint64_t>(width) * 4;
        const uint64_t bufferSize = stride * height;
        if (stride > std::numeric_limits<UINT>::max() ||
            bufferSize > std::numeric_limits<UINT>::max())
        {
            LOG_ERROR("Decoded image exceeds Windows Imaging Component buffer limits: " + path);
            return false;
        }

        ComPtr<IWICFormatConverter> converter;
        result = factory->CreateFormatConverter(&converter);
        if (FAILED(result))
        {
            LOG_ERROR("Could not create an image format converter.");
            return false;
        }
        result = converter->Initialize(
            frame.Get(),
            GUID_WICPixelFormat32bppRGBA,
            WICBitmapDitherTypeNone,
            nullptr,
            0.0,
            WICBitmapPaletteTypeCustom);
        if (FAILED(result))
        {
            LOG_ERROR("The image pixel format could not be converted to RGBA: " + path);
            return false;
        }

        std::vector<BYTE> decoded(static_cast<size_t>(bufferSize));
        result = converter->CopyPixels(
            nullptr, static_cast<UINT>(stride), static_cast<UINT>(bufferSize), decoded.data());
        if (FAILED(result))
        {
            LOG_ERROR("Could not decode image pixels: " + path);
            return false;
        }

        LUTGrid loadedPixels(height, std::vector<LUTEntry>(width));
        for (UINT row = 0; row < height; ++row)
        {
            for (UINT col = 0; col < width; ++col)
            {
                const size_t offset = (static_cast<size_t>(row) * width + col) * 4;
                loadedPixels[row][col] = {
                    decoded[offset] / 255.0f,
                    decoded[offset + 1] / 255.0f,
                    decoded[offset + 2] / 255.0f,
                    decoded[offset + 3] / 255.0f
                };
            }
        }

        pixels = std::move(loadedPixels);
        dimensions.rows = static_cast<int>(height);
        dimensions.cols = static_cast<int>(width);
        return true;
    }
    catch (const std::exception& e)
    {
        LOG_ERROR("Image decoding failed for " + path + ": " + e.what());
        return false;
    }
}

bool WicImageCodec::savePng(
    const std::string& path, const LUTGrid& pixels, const LUTDimensions& dimensions)
{
    if (!validDimensions(dimensions) ||
        pixels.size() != static_cast<size_t>(dimensions.rows))
    {
        LOG_ERROR("Invalid dimensions for PNG export.");
        return false;
    }
    for (const auto& row : pixels)
    {
        if (row.size() != static_cast<size_t>(dimensions.cols))
        {
            LOG_ERROR("PNG export pixel rows have inconsistent dimensions.");
            return false;
        }
    }

    const uint64_t stride64 = static_cast<uint64_t>(dimensions.cols) * 4;
    const uint64_t bufferSize64 = stride64 * dimensions.rows;
    if (bufferSize64 > std::numeric_limits<UINT>::max())
    {
        LOG_ERROR("PNG export exceeds Windows Imaging Component buffer limits.");
        return false;
    }

    std::vector<BYTE> rgba(static_cast<size_t>(bufferSize64));
    for (int row = 0; row < dimensions.rows; ++row)
    {
        for (int col = 0; col < dimensions.cols; ++col)
        {
            const LUTEntry& pixel = pixels[row][col];
            const size_t offset = (static_cast<size_t>(row) * dimensions.cols + col) * 4;
            const float channels[] = {pixel.b, pixel.g, pixel.r, pixel.a};
            for (size_t channel = 0; channel < 4; ++channel)
            {
                const float normalized = std::clamp(channels[channel], 0.0f, 1.0f);
                rgba[offset + channel] = static_cast<BYTE>(std::lround(normalized * 255.0f));
            }
        }
    }

    ComScope com;
    if (!com.usable())
    {
        LOG_ERROR("Could not initialize COM for PNG encoding.");
        return false;
    }

    ComPtr<IWICImagingFactory> factory;
    if (!createFactory(factory))
    {
        return false;
    }

    ComPtr<IWICStream> stream;
    HRESULT result = factory->CreateStream(&stream);
    if (FAILED(result))
    {
        LOG_ERROR("Could not create a PNG output stream.");
        return false;
    }
    const std::filesystem::path imagePath(path);
    result = stream->InitializeFromFilename(imagePath.c_str(), GENERIC_WRITE);
    if (FAILED(result))
    {
        LOG_ERROR("Could not open PNG output path: " + path);
        return false;
    }

    ComPtr<IWICBitmapEncoder> encoder;
    result = factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder);
    if (FAILED(result))
    {
        LOG_ERROR("Could not create a PNG encoder.");
        return false;
    }
    result = encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache);
    if (FAILED(result))
    {
        LOG_ERROR("Could not initialize the PNG encoder.");
        return false;
    }

    ComPtr<IWICBitmapFrameEncode> frame;
    ComPtr<IPropertyBag2> properties;
    result = encoder->CreateNewFrame(&frame, &properties);
    if (FAILED(result))
    {
        LOG_ERROR("Could not create a PNG frame.");
        return false;
    }
    result = frame->Initialize(properties.Get());
    if (FAILED(result))
    {
        LOG_ERROR("Could not initialize the PNG frame.");
        return false;
    }
    result = frame->SetSize(
        static_cast<UINT>(dimensions.cols), static_cast<UINT>(dimensions.rows));
    if (FAILED(result))
    {
        LOG_ERROR("Could not set PNG dimensions.");
        return false;
    }

    WICPixelFormatGUID pixelFormat = GUID_WICPixelFormat32bppBGRA;
    result = frame->SetPixelFormat(&pixelFormat);
    if (FAILED(result))
    {
        LOG_ERROR("Could not select an RGBA PNG pixel format.");
        return false;
    }
    if (IsEqualGUID(pixelFormat, GUID_WICPixelFormat32bppRGBA))
    {
        for (size_t offset = 0; offset < rgba.size(); offset += 4)
        {
            std::swap(rgba[offset], rgba[offset + 2]);
        }
    }
    else if (!IsEqualGUID(pixelFormat, GUID_WICPixelFormat32bppBGRA))
    {
        LOG_ERROR("The PNG encoder does not support a 32-bit RGBA pixel format.");
        return false;
    }
    result = frame->WritePixels(
        static_cast<UINT>(dimensions.rows),
        static_cast<UINT>(stride64),
        static_cast<UINT>(bufferSize64),
        rgba.data());
    if (FAILED(result))
    {
        LOG_ERROR("Could not write PNG pixel data: " + path);
        return false;
    }
    result = frame->Commit();
    if (FAILED(result) || FAILED(encoder->Commit()))
    {
        LOG_ERROR("Could not finalize PNG output: " + path);
        return false;
    }
    return true;
}

#else

bool WicImageCodec::load(const std::string& path, LUTGrid& pixels, LUTDimensions& dimensions)
{
    if (hasTgaExtension(path))
    {
        return loadTga(path, pixels, dimensions);
    }
    LOG_ERROR("Windows Imaging Component is unavailable on this platform.");
    return false;
}

bool WicImageCodec::savePng(const std::string&, const LUTGrid&, const LUTDimensions&)
{
    LOG_ERROR("Windows Imaging Component is unavailable on this platform.");
    return false;
}

#endif
