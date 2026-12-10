#pragma once
#include <windows.h>
#include <wincodec.h>
#include <objbase.h>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace pie {
namespace detail {

struct ComScope {
    bool uninit = false;
    ComScope() {
        const HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        if (hr == S_OK || hr == S_FALSE) uninit = true;
    }
    ~ComScope() {
        if (uninit) CoUninitialize();
    }
};

template <class T>
struct ComPtr {
    T* p = nullptr;
    ComPtr() = default;
    ~ComPtr() { reset(); }
    ComPtr(const ComPtr&) = delete;
    ComPtr& operator=(const ComPtr&) = delete;
    void reset() { if (p) { p->Release(); p = nullptr; } }
    T** put() { reset(); return &p; }
    T* operator->() const { return p; }
    explicit operator bool() const { return p != nullptr; }
};

inline bool createWicFactory(ComPtr<IWICImagingFactory>& factory) {
    return SUCCEEDED(CoCreateInstance(
        CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
        IID_IWICImagingFactory, reinterpret_cast<void**>(factory.put())));
}

} // namespace detail

inline bool encodeBgraImage(const uint32_t* bgraPixels, int width, int height, bool png, std::string& outBytes) {
    outBytes.clear();
    if (!bgraPixels || width < 1 || height < 1) return false;

    detail::ComScope com;
    detail::ComPtr<IWICImagingFactory> factory;
    if (!detail::createWicFactory(factory)) return false;

    detail::ComPtr<IStream> stream;
    if (FAILED(CreateStreamOnHGlobal(nullptr, TRUE, stream.put()))) return false;

    detail::ComPtr<IWICBitmapEncoder> encoder;
    const GUID container = png ? GUID_ContainerFormatPng : GUID_ContainerFormatBmp;
    if (FAILED(factory->CreateEncoder(container, nullptr, encoder.put()))) return false;
    if (FAILED(encoder->Initialize(stream.p, WICBitmapEncoderNoCache))) return false;

    detail::ComPtr<IWICBitmapFrameEncode> frame;
    if (FAILED(encoder->CreateNewFrame(frame.put(), nullptr))) return false;
    if (FAILED(frame->Initialize(nullptr))) return false;
    if (FAILED(frame->SetSize(UINT(width), UINT(height)))) return false;

    WICPixelFormatGUID targetFmt = GUID_WICPixelFormat32bppBGR;
    if (FAILED(frame->SetPixelFormat(&targetFmt))) return false;

    // If the encoder negotiated a different format (e.g. 24bppBGR for BMP), convert via IWICBitmap + FormatConverter.
    if (IsEqualGUID(targetFmt, GUID_WICPixelFormat32bppBGR) || IsEqualGUID(targetFmt, GUID_WICPixelFormat32bppBGRA)) {
        const UINT stride = UINT(width) * 4u;
        const UINT totalBytes = stride * UINT(height);
        if (FAILED(frame->WritePixels(UINT(height), stride, totalBytes,
                                      reinterpret_cast<BYTE*>(const_cast<uint32_t*>(bgraPixels))))) {
            return false;
        }
    } else {
        detail::ComPtr<IWICBitmap> bmp;
        const UINT stride = UINT(width) * 4u;
        if (FAILED(factory->CreateBitmapFromMemory(UINT(width), UINT(height), GUID_WICPixelFormat32bppBGR,
                                                   stride, stride * UINT(height),
                                                   reinterpret_cast<BYTE*>(const_cast<uint32_t*>(bgraPixels)),
                                                   bmp.put()))) {
            return false;
        }
        detail::ComPtr<IWICFormatConverter> converter;
        if (FAILED(factory->CreateFormatConverter(converter.put()))) return false;
        if (FAILED(converter->Initialize(bmp.p, targetFmt, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom))) {
            return false;
        }
        if (FAILED(frame->WriteSource(converter.p, nullptr))) return false;
    }

    if (FAILED(frame->Commit()) || FAILED(encoder->Commit())) return false;

    HGLOBAL hMem = nullptr;
    if (FAILED(GetHGlobalFromStream(stream.p, &hMem)) || !hMem) return false;
    STATSTG st{};
    if (FAILED(stream->Stat(&st, STATFLAG_NONAME))) return false;
    const size_t size = size_t(st.cbSize.QuadPart);
    if (size == 0) return false;

    void* ptr = GlobalLock(hMem);
    if (!ptr) return false;
    outBytes.assign(static_cast<const char*>(ptr), size);
    GlobalUnlock(hMem);
    return true;
}

inline bool decodeImageToArgb32(const std::wstring& path, int& outWidth, int& outHeight, std::vector<uint32_t>& outPixels) {
    outWidth = 0;
    outHeight = 0;
    outPixels.clear();
    if (path.empty()) return false;

    detail::ComScope com;
    detail::ComPtr<IWICImagingFactory> factory;
    if (!detail::createWicFactory(factory)) return false;

    detail::ComPtr<IWICBitmapDecoder> decoder;
    if (FAILED(factory->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ,
                                                  WICDecodeMetadataCacheOnLoad, decoder.put()))) {
        return false;
    }

    detail::ComPtr<IWICBitmapFrameDecode> frame;
    if (FAILED(decoder->GetFrame(0, frame.put()))) return false;

    UINT w = 0, h = 0;
    if (FAILED(frame->GetSize(&w, &h)) || w == 0 || h == 0 || uint64_t(w) * uint64_t(h) > 16ULL * 1024ULL * 1024ULL) {
        return false;
    }

    detail::ComPtr<IWICFormatConverter> converter;
    if (FAILED(factory->CreateFormatConverter(converter.put()))) return false;
    if (FAILED(converter->Initialize(frame.p, GUID_WICPixelFormat32bppBGRA,
                                     WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom))) {
        return false;
    }

    outPixels.resize(size_t(w) * size_t(h));
    const UINT stride = w * 4u;
    if (FAILED(converter->CopyPixels(nullptr, stride, stride * h,
                                     reinterpret_cast<BYTE*>(outPixels.data())))) {
        outPixels.clear();
        return false;
    }
    outWidth = int(w);
    outHeight = int(h);
    return true;
}

} // namespace pie
