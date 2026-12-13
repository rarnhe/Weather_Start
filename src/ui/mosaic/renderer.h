#pragma once
#include "raster.h"
#include "../geometry/gap_sensor.h"
#include <winrt/Windows.UI.Xaml.Media.Imaging.h>
#include <winrt/Windows.Storage.Streams.h>
#include <cstring>

namespace mosaic {
using namespace winrt::Windows::UI::Xaml;
using namespace winrt::Windows::UI::Xaml::Controls;
// Windows Runtime IBufferByteAccess ABI, explicit IID for both MSVC and GCC.
struct BufferAccess : IUnknown { virtual HRESULT STDMETHODCALLTYPE Buffer(uint8_t** value)=0; };
inline constexpr GUID bufferAccessId={0x905a0fef,0xbc53,0x11df,{0x8c,0x49,0x00,0x1e,0x4f,0xc6,0x86,0xda}};
class Renderer {
    Image image;
    Media::Imaging::WriteableBitmap bitmap{nullptr};
    Ring ring;
    size_t columns=0;
    bool dirty=true;
public:
    explicit Renderer(Canvas const& canvas) {
        image.Stretch(Media::Stretch::Fill);
        image.IsHitTestVisible(false);
        canvas.Children().Append(image);
    }
    void configure(std::wstring_view text) { ring.set(encode(text)); dirty=true; }
    bool draw(double width,double height,double scale,double dt) {
        if (height*scale<bitmapHeight+8 || width*scale<dot) return false;
        const auto count=static_cast<size_t>((std::min)(4096.0,std::floor(width*scale/dot)));
        if (!count) return false;
        if (count!=columns || !bitmap) {
            columns=count;
            bitmap=Media::Imaging::WriteableBitmap(static_cast<int>(columns*dot),bitmapHeight);
            image.Source(bitmap); dirty=true;
        }
        const double w=columns*dot/scale,h=bitmapHeight/scale;
        if (image.Width()!=w) image.Width(w);
        if (image.Height()!=h) image.Height(h);
        const double y=std::floor((height*scale-bitmapHeight)/2)/scale;
        if (Canvas::GetTop(image)!=y) Canvas::SetTop(image,y);
        if (Canvas::GetLeft(image)!=0) Canvas::SetLeft(image,0);
        const bool changed=ring.advance(columns,dt);
        if (!dirty && !changed) return true;
        auto buffer=bitmap.PixelBuffer();
        winrt::com_ptr<BufferAccess> access;
        winrt::check_hresult(reinterpret_cast<IUnknown*>(winrt::get_abi(buffer))->QueryInterface(bufferAccessId,access.put_void()));
        uint8_t* bytes=nullptr;
        winrt::check_hresult(access->Buffer(&bytes));
        const size_t stride=columns*dot;
        const size_t length=stride*bitmapHeight*4;
        if (!bytes || buffer.Capacity()<length) throw winrt::hresult_error(E_UNEXPECTED);
        std::memset(bytes,0,length);
        for (size_t x=0;x<columns;++x) {
            const auto bits=ring.at(x,columns);
            for (unsigned y=0;y<rows;++y) if (bits&(1u<<y))
                for (unsigned dy=0;dy<dot;++dy)
                    std::memset(bytes+((y*rowPitch+dy)*stride+x*dot)*4,255,dot*4);
        }
        bitmap.Invalidate(); dirty=false;
        return true;
    }
};
}
