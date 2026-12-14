#pragma once
#include "raster.h"
#include "../shared/peer_set.h"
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
    unsigned pitch=0;
    bool dirty=true;
public:
    explicit Renderer(native_peer::PeerSet& peers) {
        image.Stretch(Media::Stretch::Fill);
        peers.append(image);
    }
    void configure(std::wstring_view text) { ring.set(encode(text)); dirty=true; }
    bool draw(watcher::Region const& region,double dt) {
        const auto width=region.area.width,height=region.area.height,scale=region.scale;
        const double pixels=height*scale;
        if (pixels<rows*dot || width*scale<dot) return false;
        const unsigned nextPitch=pixels>=48?4:pixels>=30?3:2;
        const unsigned pixelHeight=rows*nextPitch;
        const auto count=static_cast<size_t>((std::min)(4096.0,std::floor(width*scale/dot)));
        if (!count) return false;
        if (count!=columns || pitch!=nextPitch || !bitmap) {
            columns=count; pitch=nextPitch;
            bitmap=Media::Imaging::WriteableBitmap(static_cast<int>(columns*dot),pixelHeight);
            image.Source(bitmap); dirty=true;
        }
        const double w=columns*dot/scale,h=pixelHeight/scale;
        if (image.Width()!=w) image.Width(w);
        if (image.Height()!=h) image.Height(h);
        const double y=std::floor((height*scale-pixelHeight)/2)/scale;
        const bool placed=native_peer::placeClipped(image,region,region.area.x,region.area.y+y,w,h);
        if (!placed) dt=0;
        const bool changed=ring.advance(columns,dt);
        if (!dirty && !changed) return placed;
        auto buffer=bitmap.PixelBuffer();
        winrt::com_ptr<BufferAccess> access;
        winrt::check_hresult(reinterpret_cast<IUnknown*>(winrt::get_abi(buffer))->QueryInterface(bufferAccessId,access.put_void()));
        uint8_t* bytes=nullptr;
        winrt::check_hresult(access->Buffer(&bytes));
        const size_t stride=columns*dot;
        const size_t length=stride*pixelHeight*4;
        if (!bytes || buffer.Capacity()<length) throw winrt::hresult_error(E_UNEXPECTED);
        std::memset(bytes,0,length);
        for (size_t x=0;x<columns;++x) {
            const auto bits=ring.at(x,columns);
            for (unsigned y=0;y<rows;++y) if (bits&(1u<<y))
                for (unsigned dy=0;dy<dot;++dy)
                    std::memset(bytes+((y*pitch+dy)*stride+x*dot)*4,255,dot*4);
        }
        bitmap.Invalidate(); dirty=false;
        return placed;
    }
};
}
