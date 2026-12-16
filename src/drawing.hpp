#pragma once
#include "download.hpp"
#include <objidl.h>
#include <gdiplus.h>
#include <cmath>
#include <map>

struct Box {
    int x,y,w,h;
    bool contains(int px,int py) const {
        return px>=x && px<x+w && py>=y && py<y+h;
    }
};

constexpr int bg = 0x160020, ink = 0xfffbff, label = 0xe3dce6, muted = 0xb8acbf,
              panel = 0x240f30, hover = 0x422f50, field = 0x0d0013, edge = 0xa69aaa,
              blue = 0x0090ff, lineColor = 0x392642, warn = 0xffabab;
inline COLORREF rgb(int color) { return RGB(color>>16,(color>>8)&255,color&255); }

struct Canvas {
    double scale = 1;
    int dx = 0, dy = 0;
    HDC dc = nullptr;
    std::map<int,HFONT> fonts;
    ~Canvas() { for(auto& f:fonts) DeleteObject(f.second); }
    int px(double n) const { return int(std::round(n*scale)); }
    RECT rect(Box b) const {
        return {dx+px(b.x),dy+px(b.y),dx+px(b.x+b.w),dy+px(b.y+b.h)};
    }
    HFONT font(int size,int weight=400) {
        int key = 1000*px(size)+weight;
        auto& f = fonts[key];
        if (!f) f = CreateFontW(-px(size),0,0,0,weight,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
                                OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,
                                DEFAULT_PITCH,weight==600 ? L"Segoe UI Semibold" : L"Segoe UI");
        return f;
    }
    void text(Box b,const wstring& s,int size=13,int color=ink,int weight=400,
              UINT align=DT_LEFT,bool wrap=false) {
        RECT r = rect(b);
        auto old = SelectObject(dc,font(size,weight));
        SetBkMode(dc,TRANSPARENT);
        SetTextColor(dc,rgb(color));
        DrawTextW(dc,s.c_str(),-1,&r,align|DT_NOPREFIX|DT_END_ELLIPSIS|
                  (wrap ? DT_WORDBREAK|DT_EDITCONTROL : DT_SINGLELINE|DT_VCENTER));
        SelectObject(dc,old);
    }
    void center(Box b,const wstring& s,int size=13,int color=ink,int weight=400) {
        text(b,s,size,color,weight,DT_CENTER);
    }
    void box(Box b,int color,int radius=0,int stroke=-1) {
        using namespace Gdiplus;
        RECT r = rect(b);
        if (!radius && stroke<0) {
            HBRUSH brush = CreateSolidBrush(rgb(color));
            FillRect(dc,&r,brush);
            DeleteObject(brush);
            return;
        }
        Graphics g(dc);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        float inset = stroke<0 ? 0.f : float(scale/2);
        float x=r.left-.5f+inset, y=r.top-.5f+inset;
        float w=r.right-r.left-2*inset, h=r.bottom-r.top-2*inset;
        float d=std::min({float(px(radius*2)),w,h});
        GraphicsPath path;
        if (d<=0) path.AddRectangle(RectF(x,y,w,h));
        else {
            path.AddArc(x,y,d,d,180,90);
            path.AddArc(x+w-d,y,d,d,270,90);
            path.AddArc(x+w-d,y+h-d,d,d,0,90);
            path.AddArc(x,y+h-d,d,d,90,90);
            path.CloseFigure();
        }
        if (color>=0) {
            SolidBrush brush(Color(0xff000000u|color));
            g.FillPath(&brush,&path);
        }
        if (stroke>=0) {
            Pen p(Color(0xff000000u|stroke),float(scale));
            g.DrawPath(&p,&path);
        }
    }
    void line(int x,int y,int x2,int y2,int color=ink,float width=1.f) {
        Gdiplus::Graphics g(dc);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        Gdiplus::Pen pen(Gdiplus::Color(0xff000000u|color),float(scale)*width);
        g.DrawLine(&pen,dx+px(x),dy+px(y),dx+px(x2),dy+px(y2));
    }
    void glyph(Box b,wchar_t ch,int size=16,int color=ink) {
        HFONT f = CreateFontW(-px(size),0,0,0,400,0,0,0,DEFAULT_CHARSET,0,0,
                              CLEARTYPE_QUALITY,0,L"Segoe MDL2 Assets");
        auto prev=SelectObject(dc,f);
        RECT r=rect(b);
        SetBkMode(dc,TRANSPARENT);
        SetTextColor(dc,rgb(color));
        DrawTextW(dc,&ch,1,&r,DT_CENTER|DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX);
        SelectObject(dc,prev);
        DeleteObject(f);
    }
    void picture(Box b,Gdiplus::Image* img) {
        Gdiplus::Graphics g(dc);
        g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
        RECT r=rect(b);
        g.DrawImage(img,int(r.left),int(r.top),int(r.right-r.left),int(r.bottom-r.top));
    }
};
