#include "../src/main.cpp"
#include <cassert>
#include <iostream>

void render(App& a, const wchar_t* path) {
    HDC dc=GetDC(a.window);
    HDC buffer=CreateCompatibleDC(dc);
    int w=a.c.px(W),h=a.c.px(H);
    HBITMAP img=CreateCompatibleBitmap(dc,w,h);
    auto old=SelectObject(buffer,img);
    a.c.dc=buffer;
    a.c.box({0,0,W,H},bg);
    a.draw();
    if(!a.about && !a.menu) for(auto edit:{a.url,a.folder}) {
        RECT r;
        GetWindowRect(edit,&r);
        MapWindowPoints(nullptr,a.window,reinterpret_cast<POINT*>(&r),2);
        int state=SaveDC(buffer);
        SetViewportOrgEx(buffer,r.left,r.top,nullptr);
        SendMessageW(edit,WM_PRINTCLIENT,WPARAM(buffer),PRF_CLIENT|PRF_ERASEBKGND);
        RestoreDC(buffer,state);
    }
    SelectObject(buffer,old);
    {
        Gdiplus::Bitmap bitmap(img,nullptr);
        CLSID encoder{0x557cf406,0x1a04,0x11d3,{0x9a,0x73,0x00,0x00,0xf8,0x1e,0xf3,0x2e}};
        assert(bitmap.Save(path,&encoder,nullptr)==Gdiplus::Ok);
    }
    DeleteObject(img);
    DeleteDC(buffer);
    ReleaseDC(a.window,dc);
}

int wmain(int argc,wchar_t**) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitialize(nullptr);
    Gdiplus::GdiplusStartupInput startup;
    ULONG_PTR token;
    Gdiplus::GdiplusStartup(&token,&startup,nullptr);
    {
        App app;
        app.settings=fs::absolute(L"build/ui-test.ini");
        app.tools=fs::absolute(L"dist/tools");
        WNDCLASSW wc{};
        wc.hInstance=GetModuleHandleW(nullptr);
        wc.lpfnWndProc=windowProc;
        wc.lpszClassName=L"UIRenderTest";
        RegisterClassW(&wc);
        HWND h=CreateWindowW(wc.lpszClassName,caption,WS_POPUP,0,0,W,H,nullptr,nullptr,wc.hInstance,&app);
        assert(h && app.url && app.folder);
        app.opt=Options{};
        // Documentation screenshots should never contain a local account name.
        SetWindowTextW(app.folder,L"D:\\Videos\\YouTube");
        render(app,L"build/start.png");
        app.action(Audio);
        assert(app.opt.audio && !app.enabled(Silent));
        app.action(Quality);
        render(app,L"build/audio.png");
        app.action(Choice+2);
        assert(app.opt.audioQuality==2);
        app.action(Video);
        app.action(Quality);
        render(app,L"build/quality.png");
        app.action(Choice+8);
        assert(!app.menu && app.quality()==8);
        app.action(About);
        render(app,L"build/about.png");
        app.showAbout(false);
        SetWindowTextW(app.url,L"https://www.youtube.com/watch?v=YE7VzlLtp-4");
        assert(app.id==L"YE7VzlLtp-4");
        app.readLine(L"SPLIT:140");
        app.readLine(L"PCT:av1:100.0%");
        assert(app.percent==50.);
        app.readLine(L"PCT:none: 56.4%");
        assert(std::abs(app.percent-78.2)<0.01);
        app.title=L"Big Buck Bunny";
        app.author=L"Blender";
        app.busy=true;
        render(app,L"build/download.png");
        app.busy=false;
        if(argc>1) {
            auto dir=fs::absolute(L"build/тест видео");
            SetWindowTextW(app.folder,dir.c_str());
            app.download();
            assert(app.busy);
            for(int i=0;i<1500 && app.busy;++i) {
                Sleep(100);
                app.tick();
                if(i%10==0) std::cout<<app.percent<<std::endl;
            }
            render(app,L"build/finished.png");
            assert(!app.busy && app.percent==100 && app.error.empty() && fs::exists(app.lastFile));
            assert(app.thumb.image);
            app.download();
            assert(app.process.active());
            app.download();
            assert(!app.busy && !app.process.active());
        }
        DestroyWindow(h);
    }
    Gdiplus::GdiplusShutdown(token);
    CoUninitialize();
    std::cout<<"UI tests passed\n";
    return 0;
}
