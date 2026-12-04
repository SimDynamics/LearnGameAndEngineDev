#pragma once

#include <windows.h>
#include <filesystem>
#include <fstream>
#include <stdexcept>

namespace lgaed::test {
// Paint only the requested Win32 client and its children. No desktop pixels
// or keyboard focus are needed even when a different application is active.
inline void capture(HWND window,const std::filesystem::path& path) {
    RECT area{};GetClientRect(window,&area);
    if(area.right<=0||area.bottom<=0||area.right>=20000||area.bottom>=20000)
        throw std::runtime_error("Invalid native capture dimensions");
    BITMAPINFO info{};
    info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth=area.right;info.bmiHeader.biHeight=-area.bottom;
    info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;info.bmiHeader.biCompression=BI_RGB;
    std::filesystem::create_directories(path.parent_path());
    std::ofstream file(path,std::ios::binary);
    const auto screen=GetDC(window),dc=CreateCompatibleDC(screen);
    void* bits=nullptr;
    const auto bitmap=CreateDIBSection(screen,&info,DIB_RGB_COLORS,&bits,nullptr,0);
    if(dc&&bitmap&&bits) {
        const auto previous=SelectObject(dc,bitmap);
        SendMessageW(window,WM_PRINT,reinterpret_cast<WPARAM>(dc),PRF_CLIENT|PRF_CHILDREN|PRF_ERASEBKGND);
        GdiFlush();
        const auto length=static_cast<DWORD>(area.right*area.bottom*4);
        BITMAPFILEHEADER header{};
        header.bfType=0x4D42;header.bfOffBits=sizeof(header)+sizeof(info.bmiHeader);header.bfSize=header.bfOffBits+length;
        file.write(reinterpret_cast<const char*>(&header),sizeof(header));
        file.write(reinterpret_cast<const char*>(&info.bmiHeader),sizeof(info.bmiHeader));
        file.write(static_cast<const char*>(bits),length);
        SelectObject(dc,previous);
    }
    if(bitmap)DeleteObject(bitmap);
    if(dc)DeleteDC(dc);
    if(screen)ReleaseDC(window,screen);
    if(!bitmap||!dc||!bits||!file)throw std::runtime_error("Cannot save native simulation capture");
}
}
