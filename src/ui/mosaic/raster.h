#pragma once
#include "columns.h"
#include <windows.h>
#include <string_view>
#include <stdexcept>

namespace mosaic {
// Rasterize once per message, never during scrolling. GDI font linking handles
// ordinary Unicode text; this is a monochrome dot font, not a shaping engine.
class Raster {
    static constexpr int w=128,h=96;
    HDC dc=nullptr;
    HBITMAP bitmap=nullptr;
    HFONT font=nullptr;
    HGDIOBJ oldBitmap=nullptr,oldFont=nullptr;
    uint32_t* pixels=nullptr;
public:
    Raster() {
        dc=CreateCompatibleDC(nullptr);
        if (!dc) return;
        BITMAPINFO info{};
        info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth=w; info.bmiHeader.biHeight=-h;
        info.bmiHeader.biPlanes=1; info.bmiHeader.biBitCount=32;
        info.bmiHeader.biCompression=BI_RGB;
        void* raw=nullptr;
        bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&raw,nullptr,0);
        pixels=static_cast<uint32_t*>(raw);
        font=CreateFontW(-40,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
                         OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,
                         DEFAULT_PITCH,L"Microsoft YaHei UI");
        if (bitmap) oldBitmap=SelectObject(dc,bitmap);
        if (font) oldFont=SelectObject(dc,font);
        SetTextColor(dc,RGB(255,255,255)); SetBkColor(dc,RGB(0,0,0));
        SetBkMode(dc,TRANSPARENT);
    }
    Raster(Raster const&)=delete;
    Raster& operator=(Raster const&)=delete;
    ~Raster() {
        if (oldFont && oldFont!=HGDI_ERROR) SelectObject(dc,oldFont);
        if (oldBitmap && oldBitmap!=HGDI_ERROR) SelectObject(dc,oldBitmap);
        if (font) DeleteObject(font);
        if (bitmap) DeleteObject(bitmap);
        if (dc) DeleteDC(dc);
    }
    Columns glyph(std::wstring_view text) {
        if (!dc || !pixels || !font || !oldFont || !oldBitmap ||
            oldFont==HGDI_ERROR || oldBitmap==HGDI_ERROR) throw std::runtime_error("GDI raster unavailable");
        SIZE size{};
        if (!GetTextExtentPoint32W(dc,text.data(),static_cast<int>(text.size()),&size))
            throw std::runtime_error("GDI measure failed");
        const int sw=std::clamp<int>(size.cx,1,w), sh=std::clamp<int>(size.cy,1,h);
        const int count=std::clamp(static_cast<int>(std::lround(sw*10.0/sh)),1,20);
        GdiFlush();
        std::fill_n(pixels,w*h,0u);
        if (!TextOutW(dc,0,0,text.data(),static_cast<int>(text.size())))
            throw std::runtime_error("GDI text failed");
        GdiFlush();
        Columns result(count,0);
        for (int x=0;x<count;++x) for (unsigned y=0;y<rows;++y) {
            const int x0=x*sw/count,x1=(x+1)*sw/count;
            const int y0=y*sh/rows,y1=(y+1)*sh/rows;
            unsigned sum=0,n=0;
            for (int j=y0;j<y1;++j) for (int i=x0;i<x1;++i) {
                sum+=pixels[j*w+i]&255u; ++n;
            }
            if (n && sum>=n*48u) result[x]|=static_cast<Column>(1u<<y);
        }
        return result;
    }
};
inline Columns encode(std::wstring_view text) {
    if (text.empty()) return {};
    Raster raster;
    Columns result;
    for (size_t i=0;i<text.size();) {
        const auto c=static_cast<unsigned>(text[i]);
        const size_t count=c>=0xd800 && c<=0xdbff && i+1<text.size()?2:1;
        appendGlyph(result,raster.glyph(text.substr(i,count)));
        i+=count;
    }
    return result;
}
}
