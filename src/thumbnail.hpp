#pragma once
#include "drawing.hpp"
#include <winhttp.h>
#include <shlwapi.h>
#include <thread>
#include <memory>
#include <atomic>

struct HttpHandle {
    HINTERNET h;
    ~HttpHandle() { if(h) WinHttpCloseHandle(h); }
};

struct Thumbnail {
    std::atomic_bool ready{false};
    std::vector<BYTE> data;
    void fetch(const wstring& id) {
        HttpHandle session{WinHttpOpen(L"YouTube Downloader/1.0",WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                      nullptr,nullptr,0)};
        if(!session.h) return;
        WinHttpSetTimeouts(session.h,5000,5000,5000,5000);
        HttpHandle host{WinHttpConnect(session.h,L"i.ytimg.com",INTERNET_DEFAULT_HTTPS_PORT,0)};
        if(!host.h) return;
        wstring path=L"/vi/"+id+L"/mqdefault.jpg";
        HttpHandle req{WinHttpOpenRequest(host.h,L"GET",path.c_str(),nullptr,nullptr,nullptr,WINHTTP_FLAG_SECURE)};
        if(!req.h || !WinHttpSendRequest(req.h,nullptr,0,nullptr,0,0,0) ||
           !WinHttpReceiveResponse(req.h,nullptr)) return;
        DWORD status=0,size=sizeof status;
        if(!WinHttpQueryHeaders(req.h,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,
            nullptr,&status,&size,nullptr) || status!=200) return;
        BYTE buf[8192];
        DWORD read=0;
        while (data.size()<1024*1024) {
            if (!WinHttpReadData(req.h,buf,sizeof buf,&read)) return;
            if (!read) { ready = !data.empty(); return; }
            data.insert(data.end(),buf,buf+read);
        }
    }
};

// A worker never touches window state. Changing the URL drops the old result.
class PreviewImage {
    std::shared_ptr<Thumbnail> request;
    IStream* stream = nullptr;
public:
    std::unique_ptr<Gdiplus::Image> image;
    ~PreviewImage() { clear(); }
    void clear() {
        request.reset();
        image.reset();
        if(stream) stream->Release();
        stream=nullptr;
    }
    void start(const wstring& id) {
        clear();
        request = std::make_shared<Thumbnail>();
        std::thread([r=request,id]{ r->fetch(id); }).detach();
    }
    bool poll() {
        if (!request || !request->ready) return false;
        stream=SHCreateMemStream(request->data.data(),UINT(request->data.size()));
        request.reset();
        if (!stream) return false;
        image.reset(Gdiplus::Image::FromStream(stream));
        if (!image || image->GetLastStatus()!=Gdiplus::Ok) clear();
        return true;
    }
};
