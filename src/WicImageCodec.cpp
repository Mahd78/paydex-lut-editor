#include "WicImageCodec.h"
#include "Logger.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <utility>
#include <vector>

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

bool WicImageCodec::load(const std::string&, LUTGrid&, LUTDimensions&)
{
    LOG_ERROR("Windows Imaging Component is unavailable on this platform.");
    return false;
}

bool WicImageCodec::savePng(const std::string&, const LUTGrid&, const LUTDimensions&)
{
    LOG_ERROR("Windows Imaging Component is unavailable on this platform.");
    return false;
}

#endif
