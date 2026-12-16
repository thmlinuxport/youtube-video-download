#include "thumbnail.hpp"
#include <shlobj.h>
#include <commctrl.h>
#include <dwmapi.h>
#include <windowsx.h>
#include <fstream>
#include <sstream>

namespace {
constexpr wchar_t caption[]=L"YouTube Downloader";
constexpr int W=500, H=650;
enum Item { None, Url, Paste, Folder, Browse, Open, Video, Audio, Quality, Silent,
            Action, About, Minimize, Maximize, Close, Details, Reset, AutoOpen, Ok, Choice=100 };
constexpr Box bounds[] = {
    {},{24,153,411,36},{440,153,36,36},{24,304,290,36},{321,304,75,36},{401,304,75,36},
    {24,378,76,28},{103,378,78,28},{191,377,285,30},{24,438,260,28},
    {24,540,452,50},{312,612,184,33},{354,0,49,32},{403,0,49,32},{452,0,48,32},
    {24,494,452,28},{43,398,185,38},{43,342,410,38},{268,398,189,38}
};

wstring value(HWND edit) {
    wstring s(GetWindowTextLengthW(edit)+1,0);
    s.resize(GetWindowTextW(edit,s.data(),int(s.size())));
    return trim(s);
}
fs::path knownFolder(REFKNOWNFOLDERID folder) {
    PWSTR p=nullptr;
    if (FAILED(SHGetKnownFolderPath(folder,0,nullptr,&p))) return {};
    fs::path result(p);
    CoTaskMemFree(p);
    return result;
}
fs::path appDirectory() {
    wchar_t path[32768];
    GetModuleFileNameW(nullptr,path,32768);
    return fs::path(path).parent_path();
}
wstring defaultPath() {
    auto path=knownFolder(FOLDERID_Videos);
    if(path.empty()) path=knownFolder(FOLDERID_Downloads);
    return (path/L"YouTube").wstring();
}

struct App {
    HWND window=nullptr,url=nullptr,folder=nullptr;
    Canvas c;
    HBRUSH inputBrush=CreateSolidBrush(rgb(field));
    fs::path tools=appDirectory()/L"tools";
    fs::path settings=knownFolder(FOLDERID_LocalAppData)/L"YouTubeDownloader"/L"settings.ini";
    Options opt;
    Process process;
    PreviewImage thumb;
    wstring id,title,author,status,error,lastFile;
    bool busy=false, split=false, autoOpen=false, menu=false, about=false, keyboard=false;
    int hot=None,pressed=None,focus=Url,highlight=0;
    int titleTop=0,titleLeft=0,titleRight=W;
    double percent=0;
    ULONGLONG previewAt=0;
    ~App() { DeleteObject(inputBrush); }

    void load() {
        opt.folder=defaultPath();
        std::ifstream in(settings,std::ios::binary);
        if (!in) return;
        // Settings contain just the options and folder, never video URLs.
        int a=0,s=0,o=0,vq=0,aq=0;
        if (!(in>>a>>s>>o>>vq>>aq)) return;
        opt.audio=a; opt.silent=s; autoOpen=o;
        opt.videoQuality=std::clamp(vq,0,int(resolutions.size())-1);
        opt.audioQuality=std::clamp(aq,0,int(bitrates.size())-1);
        std::string tmp;
        std::getline(in,tmp);
        if (std::getline(in,tmp) && !tmp.empty()) opt.folder=wide(tmp);
    }
    void save() {
        std::error_code ec;
        fs::create_directories(settings.parent_path(),ec);
        std::ofstream out(settings,std::ios::binary);
        auto path=fs::path(value(folder)).u8string();
        out << opt.audio << ' ' << opt.silent << ' ' << autoOpen << ' ' << opt.videoQuality
            << ' ' << opt.audioQuality << '\n';
        out.write(reinterpret_cast<const char*>(path.data()),path.size());
    }
    void repaint() { InvalidateRect(window,nullptr,FALSE); }
    const Args& qualities() const { return opt.audio ? bitrates : resolutions; }
    int& quality() { return opt.audio ? opt.audioQuality : opt.videoQuality; }
    Box choiceBox(int i) const {
        return {191,407-int(qualities().size())*30+i*30,285,30};
    }
    bool enabled(int i) const {
        if(about) return (i>=Minimize && i<=Close) || (i>=Reset && i<=Ok && !(busy && i==Reset));
        if (i>=Reset && i<=Ok) return false;
        if (i==Details) return !error.empty();
        if (busy && i>=Url && i<=Silent && i!=Open) return false;
        if (i==Silent && opt.audio) return false;
        return true;
    }
    Box controlBox(int i) const {
        auto b=bounds[i];
        if(i>=Minimize && i<=Close) { b.x+=titleRight-W; b.y+=titleTop; }
        return b;
    }
    int hit(int x,int y) const {
        x=int(std::floor((x-c.dx)/c.scale)); y=int(std::floor((y-c.dy)/c.scale));
        if(menu) {
            for(int i=0;i<int(qualities().size());++i)
                if(choiceBox(i).contains(x,y)) return Choice+i;
            return None;
        }
        for(int i=Paste;i<=Ok;++i)
            if (i!=Folder && enabled(i) && controlBox(i).contains(x,y)) return i;
        return None;
    }

    void button(int i,const wstring& text,int weight=400) {
        bool on=enabled(i);
        c.box(bounds[i],on && (hot==i||pressed==i) ? (pressed==i?0x36203f:hover):panel,4,
              keyboard && focus==i ? blue:-1);
        c.center(bounds[i],text,13,on?ink:0x93849e,weight);
    }
    void check(Box b,bool checked,const wstring& text,bool on,bool over) {
        c.box({b.x,b.y+(b.h-20)/2,20,20},checked?0x0078d4:bg,3,
              checked?-1:(over?ink:edge));
        if(checked) c.glyph({b.x,b.y,20,b.h},0xe73e,13);
        c.text({b.x+28,b.y,b.w-28,b.h},text,13,on?ink:muted);
    }
    void radio(int i,const wstring& text,bool checked) {
        int x=bounds[i].x;
        c.box({x,382,20,20},checked?0x0078d4:bg,10,checked?-1:(hot==i?ink:edge));
        if(checked) c.box({x+6,388,8,8},ink,4);
        c.text({x+28,378,47,28},text);
    }
    void drawTitle() {
        c.text({titleLeft+19,titleTop,300,32},caption,12);
        for(int i=Minimize;i<=Close;++i)
            if(hot==i) c.box(controlBox(i),i==Close?0xc42b1c:hover);
        c.glyph(controlBox(Minimize),0xe921,10);
        c.glyph(controlBox(Maximize),IsZoomed(window)?0xe923:0xe922,10,muted);
        c.glyph(controlBox(Close),0xe8bb,10);
        c.center({8,54,484,54},caption,42,ink,700);
        c.center({0,99,500,19},L"YT-DLP GUI",14,0xa89bad,600);
    }
    void drawPreview() {
        Box b{24,199,125,70};
        if (thumb.image) c.picture(b,thumb.image.get());
        else {
            c.box(b,0x200d2b,4,lineColor);
            c.glyph(b,0xe768,23,0x95849f);
        }
        if(!title.empty()) {
            auto font=SelectObject(c.dc,c.font(13,600));
            SIZE size{};
            GetTextExtentPoint32W(c.dc,title.c_str(),int(title.size()),&size);
            SelectObject(c.dc,font);
            bool two=size.cx>c.px(316);
            c.text({159,two?207:216,316,two?36:18},title,13,0xefe8f2,600,DT_LEFT,two);
            c.text({159,two?241:233,316,23},author,16,0xefe8f2,600);
        } else {
            bool empty=value(url).empty();
            wstring first=empty?L"Вставьте ссылку на видео":id.empty()?L"Проверьте ссылку на YouTube":
                previewAt || process.active()?L"Получаем данные видео…":L"Предпросмотр недоступен";
            c.text({159,212,317,22},first,14,label,600);
            c.text({159,235,317,20},empty||id.empty()?L"YouTube, Shorts или youtu.be":
                   previewAt||process.active()?L"YouTube":L"Можно попробовать скачать видео",13,muted);
        }
    }
    void drawSettings() {
        c.box({14,140,472,466},bg);
        c.box({23,156,454,306},panel,9,0x594564);
        c.text({43,171,416,34},L"Настройки / О программе",20,ink,600);
        c.text({43,211,410,26},L"YouTube Downloader   v1.0.0",15,label,600);
        c.text({43,242,410,43},L"Качество видео задаёт верхнюю границу разрешения. Для звука можно выбрать MP3, M4A или исходный формат.",13,muted,400,DT_LEFT,true);
        wstring missing;
        for(auto name:{L"yt-dlp.exe",L"ffmpeg.exe",L"ffprobe.exe",L"deno.exe"})
            if(GetFileAttributesW((tools/name).c_str())==INVALID_FILE_ATTRIBUTES) missing+=wstring(name)+L" ";
        c.text({43,290,410,37},missing.empty()?L"yt-dlp, FFmpeg и Deno готовы к работе":L"Не найдены "+missing,
               13,missing.empty()?label:warn,400,DT_LEFT,true);
        check(bounds[AutoOpen],autoOpen,L"Открывать папку после загрузки",true,hot==AutoOpen);
        for(int i:{Reset,Ok}) {
            c.box(bounds[i],hot==i?0x5c426b:hover,4);
            c.center(bounds[i],i==Reset?L"Сбросить настройки":L"Готово",13,enabled(i)?ink:muted,600);
        }
    }
    void draw() {
        drawTitle();
        if (about) drawSettings();
        else {
            auto labelText=[&](int x,int y,const wchar_t* s){c.text({x,y,240,17},s,12,label,600);};
            labelText(24,133,L"Ссылка на видео:");
            labelText(24,284,L"Место сохранения:");
            labelText(24,355,L"Режим загрузки:");
            labelText(191,355,L"Качество:");
            labelText(24,420,L"Настройки загрузки:");
            for (int i:{Url,Folder}) {
                auto h=i==Url?url:folder;
                c.box(bounds[i],field,2,GetFocus()==h && keyboard?blue:edge);
                if(menu) c.text({bounds[i].x+11,bounds[i].y,bounds[i].w-20,36},value(h),14);
            }
            button(Paste,L"");
            c.glyph(bounds[Paste],0xe77f,19);
            drawPreview();
            button(Browse,L"Обзор");
            button(Open,L"Открыть");
            radio(Video,L"Видео",!opt.audio);
            radio(Audio,L"Аудио",opt.audio);
            c.box(bounds[Quality],hot==Quality?hover:panel,4);
            c.text({195,377,247,30},qualities()[quality()]);
            c.glyph({447,377,26,30},0xe70d,9);
            check(bounds[Silent],!opt.audio&&opt.silent,L"Только видеоряд (без звука)",!opt.audio,hot==Silent);
            c.center(bounds[Details],status,14,error.empty()?0xcabfd0:warn);
            c.line(25,526,473,526,0x92869b);
            if(percent>0) c.box({24,522,std::max(4,int(std::round(452*percent/100))),10},blue,5);
            button(Action,busy?L"Отменить загрузку":opt.audio?L"Скачать аудио":L"Скачать видео",700);
        }
        c.line(0,610,499,610,lineColor);
        c.text({14,611,90,37},L"v1.0.0",12,0xa091aa);
        c.glyph({315,611,24,37},0xe713,16);
        c.text({343,611,155,37},L"Настройки / О программе",12,hot==About?0x68baff:ink);
        if(keyboard && focus>=Video && focus<=Ok && !menu) c.box(bounds[focus],-1,4,blue);
        if (menu) {
            auto b=choiceBox(0);
            c.box({b.x-1,b.y-2,b.w+2,int(qualities().size())*30+4},panel,5,0x655570);
            for(int i=0;i<int(qualities().size());++i) {
                auto row=choiceBox(i);
                if(highlight==i) c.box(row,hover,3);
                if(quality()==i) c.box({row.x+2,row.y+6,3,18},blue,2);
                c.text({row.x+12,row.y,row.w-15,row.h},qualities()[i]);
            }
        }
    }
    void paint() {
        PAINTSTRUCT ps{};
        HDC screen=BeginPaint(window,&ps);
        RECT r{};
        GetClientRect(window,&r);
        auto mem=CreateCompatibleDC(screen);
        auto bitmap=CreateCompatibleBitmap(screen,r.right,r.bottom);
        auto old=SelectObject(mem,bitmap);
        auto brush=CreateSolidBrush(rgb(bg));
        FillRect(mem,&r,brush);
        DeleteObject(brush);
        c.dc=mem;
        draw();
        BitBlt(screen,0,0,r.right,r.bottom,mem,0,0,SRCCOPY);
        SelectObject(mem,old);
        DeleteObject(bitmap);
        DeleteDC(mem);
        EndPaint(window,&ps);
    }

    void updateLink() {
        if(busy) return;
        process.stop();
        thumb.clear();
        id=videoId(value(url));
        title.clear(); author.clear(); lastFile.clear();
        status.clear(); error.clear(); percent=0;
        previewAt=id.empty()?0:GetTickCount64()+450;
        repaint();
    }
    void pasteLink() {
        if(!OpenClipboard(window)) return;
        auto handle=GetClipboardData(CF_UNICODETEXT);
        auto str=handle?static_cast<const wchar_t*>(GlobalLock(handle)):nullptr;
        if(str) {
            SetWindowTextW(url,str);
            GlobalUnlock(handle);
        }
        CloseClipboard();
        SetFocus(url);
        SendMessageW(url,EM_SETSEL,0,-1);
    }
    void browse() {
        IFileOpenDialog* picker=nullptr;
        if(FAILED(CoCreateInstance(CLSID_FileOpenDialog,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&picker)))) return;
        picker->SetOptions(FOS_PICKFOLDERS|FOS_FORCEFILESYSTEM|FOS_PATHMUSTEXIST);
        picker->SetTitle(L"Место сохранения");
        IShellItem* item=nullptr;
        if(SUCCEEDED(SHCreateItemFromParsingName(value(folder).c_str(),nullptr,IID_PPV_ARGS(&item)))) {
            picker->SetFolder(item);
            item->Release();
        }
        if(SUCCEEDED(picker->Show(window)) && SUCCEEDED(picker->GetResult(&item))) {
            PWSTR path=nullptr;
            if(SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH,&path))) {
                SetWindowTextW(folder,path);
                CoTaskMemFree(path);
            }
            item->Release();
        }
        picker->Release();
    }
    bool ensureFolder() {
        fs::path p=value(folder);
        std::error_code ec;
        if(p.is_absolute()) {
            fs::create_directories(p,ec);
            if (!ec && fs::is_directory(p,ec)) return true;
        }
        MessageBoxW(window,L"Укажите доступную папку с полным путём.",caption,MB_ICONWARNING);
        return false;
    }
    void openFolder() {
        if(ensureFolder())
            ShellExecuteW(window,L"open",value(folder).c_str(),nullptr,nullptr,SW_SHOWNORMAL);
    }
    void lockInputs(bool locked) {
        busy=locked;
        for(HWND edit:{url,folder}) SendMessageW(edit,EM_SETREADONLY,locked,0);
        repaint();
    }
    void download() {
        if(busy) {
            process.stop();
            lockInputs(false);
            status=L"Загрузка отменена";
            error.clear(); percent=0;
            return;
        }
        if(id.empty()) {
            status=L"Укажите ссылку на видео YouTube";
            SetFocus(url);
            repaint();
            return;
        }
        if(!ensureFolder()) return;
        opt.folder=value(folder);
        save();
        process.stop();
        if(previewAt) thumb.start(id);
        previewAt=0;
        percent=0;
        error.clear(); lastFile.clear(); split=false;
        status=L"Подготовка к загрузке…";
        if(!process.start(arguments(tools,id,opt,false))) {
            status=L"Не удалось запустить yt-dlp. Подробнее…";
            error=L"Проверьте наличие файлов в папке tools рядом с программой.";
            repaint();
            return;
        }
        lockInputs(true);
    }
    void readLine(const wstring& s) {
        if(s.starts_with(L"TITLE:")) title=s.substr(6);
        else if(s.starts_with(L"AUTHOR:")) author=s.substr(7);
        else if(s.starts_with(L"SPLIT:")) split=s.substr(6)!=L"NA";
        else if(s.starts_with(L"PCT:")) {
            size_t pos=s.find(L':',4);
            if(pos==wstring::npos) return;
            wchar_t* end=nullptr;
            const auto start=s.c_str()+pos+1;
            double progress=wcstod(start,&end);
            if (end==start || !std::isfinite(progress)) return;
            // For separate streams each stage accounts for half of the bar.
            if(split) progress=progress*0.5+(s.starts_with(L"PCT:none:")?50:0);
            percent=std::clamp(progress,percent,100.);
            wchar_t buf[64];
            swprintf(buf,64,L"Загрузка: %.1f%%",percent);
            status=buf;
        } else if (s.starts_with(L"POST:")) status=L"Обработка файла…";
        else if (s.starts_with(L"FILE:")) lastFile=s.substr(5);
        else if (busy && s.starts_with(L"ERROR:")) error=s.substr(6);
        repaint();
    }
    void tick() {
        if(previewAt && GetTickCount64()>=previewAt) {
            previewAt=0;
            thumb.start(id);
            process.start(arguments(tools,id,opt,true));
            repaint();
        }
        if(thumb.poll()) repaint();
        DWORD code=1;
        if(!process.poll([this](const auto& line){ readLine(line); },code)) return;
        repaint();
        if(!busy) return;
        lockInputs(false);
        std::error_code ec;
        if(code==0 && !lastFile.empty() && fs::is_regular_file(lastFile,ec)) {
            percent=100; error.clear();
            status=L"Готово! Файл сохранён";
            if(autoOpen) openFolder();
        } else {
            percent=0;
            if(error.empty()) error=L"Не удалось сохранить файл. Проверьте подключение, доступность видео и папку.";
            status=L"Ошибка загрузки. Нажмите для подробностей";
        }
    }

    void setFocusItem(int item) {
        focus=item;
        SetFocus(item==Url?url:item==Folder?folder:window);
        repaint();
    }
    void showAbout(bool show) {
        about=show;
        ShowWindow(url,show?SW_HIDE:SW_SHOW);
        ShowWindow(folder,show?SW_HIDE:SW_SHOW);
        setFocusItem(show?Ok:About);
    }
    void action(int i) {
        if(i==None || !enabled(i)) return;
        if(!busy && (i==Video || i==Audio || i==Silent || i>=Choice || i==Reset)) {
            status.clear(); error.clear(); percent=0;
        }
        if(i>=Choice) {
            quality()=i-Choice;
            setMenu(false);
            setFocusItem(Quality);
            return;
        }
        if(i<Minimize || i>Close) setFocusItem(i);
        switch(i) {
            case Paste: pasteLink(); break;
            case Browse: browse(); break;
            case Open: openFolder(); break;
            case Video: case Audio: opt.audio=i==Audio; break;
            case Quality: setMenu(true); highlight=quality(); break;
            case Silent: opt.silent=!opt.silent; break;
            case Action: download(); break;
            case Details: MessageBoxW(window,error.c_str(),L"Ошибка загрузки",MB_ICONWARNING); break;
            case About: showAbout(true); break;
            case Reset:
                if(!busy) {
                    opt=Options{};
                    opt.folder=defaultPath();
                    SetWindowTextW(folder,opt.folder.c_str());
                    autoOpen=false;
                }
                break;
            case AutoOpen: autoOpen=!autoOpen; break;
            case Ok: showAbout(false); save(); break;
            case Close: SendMessageW(window,WM_CLOSE,0,0); return;
            case Minimize: ShowWindow(window,SW_MINIMIZE); break;
            case Maximize: ShowWindow(window,IsZoomed(window)?SW_RESTORE:SW_MAXIMIZE); break;
        }
        repaint();
    }
    bool key(WPARAM k) {
        if(menu) {
            int n=int(qualities().size());
            if(k==VK_DOWN || k==VK_UP) highlight=(highlight+(k==VK_DOWN?1:n-1))%n;
            else if(k==VK_RETURN || k==VK_SPACE) action(Choice+highlight);
            else if(k==VK_ESCAPE || k==VK_TAB) setMenu(false);
            repaint();
            return true;
        }
        if(k==VK_ESCAPE && about) { showAbout(false); return true; }
        if(k==VK_TAB) {
            keyboard=true;
            int next=focus;
            do {
                next+=GetKeyState(VK_SHIFT)<0?-1:1;
                if(next<Url) next=Ok;
                if(next>Ok) next=Url;
            } while (!enabled(next) || (next>=Minimize && next<=Close));
            setFocusItem(next);
            return true;
        }
        if(k==VK_RETURN) {
            if(about) action(focus);
            else if(focus==Url || focus==Folder || focus==None) action(Action);
            else action(focus);
            return true;
        }
        if(GetFocus()!=window) {
            if(k=='A' && GetKeyState(VK_CONTROL)<0) {
                SendMessageW(GetFocus(),EM_SETSEL,0,-1);
                return true;
            }
            return false;
        }
        if(k==VK_SPACE) { action(focus); return true; }
        if(k=='V' && GetKeyState(VK_CONTROL)<0 && !busy && !about) {
            pasteLink(); return true;
        }
        if(focus==Quality && (k==VK_UP || k==VK_DOWN)) { action(Quality); return true; }
        return false;
    }

    void setMenu(bool show) {
        menu=show;
        ShowWindow(url,show?SW_HIDE:SW_SHOW);
        ShowWindow(folder,show?SW_HIDE:SW_SHOW);
        repaint();
    }
    void layout() {
        RECT r{};
        GetClientRect(window,&r);
        if(!r.right || !r.bottom) return;
        c.scale=std::min({GetDpiForWindow(window)/96.,r.right/double(W),r.bottom/double(H)});
        c.dx=(r.right-c.px(W))/2; c.dy=(r.bottom-c.px(H))/2;
        titleTop=-int(std::round(c.dy/c.scale));
        titleLeft=-int(std::round(c.dx/c.scale));
        titleRight=int(std::round((r.right-c.dx)/c.scale));
        for(int i:{Url,Folder}) {
            auto edit=i==Url?url:folder;
            auto b=bounds[i];
            auto rc=c.rect({b.x+11,b.y+9,b.w-20,19});
            SendMessageW(edit,WM_SETFONT,WPARAM(c.font(14)),TRUE);
            MoveWindow(edit,rc.left,rc.top,rc.right-rc.left,rc.bottom-rc.top,TRUE);
        }
        repaint();
    }
    HWND makeEdit(const wchar_t* name,const wchar_t* initial) {
        auto edit=CreateWindowExW(0,L"EDIT",initial,WS_CHILD|WS_VISIBLE|WS_TABSTOP|ES_AUTOHSCROLL,
                                 0,0,1,1,window,nullptr,GetModuleHandleW(nullptr),nullptr);
        SendMessageW(edit,EM_SETLIMITTEXT,4096,0);
        SendMessageW(edit,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,0);
        SendMessageW(edit,EM_SETCUEBANNER,TRUE,LPARAM(name));
        return edit;
    }
    LRESULT message(UINT m,WPARAM w,LPARAM l) {
        int x=GET_X_LPARAM(l),y=GET_Y_LPARAM(l);
        switch(m) {
            case WM_CREATE: {
                load();
                url=makeEdit(L"https://www.youtube.com/watch?v=…",L"");
                folder=makeEdit(L"Выберите папку",opt.folder.c_str());
                layout();
                SetTimer(window,1,100,nullptr);
                SetFocus(url);
                return 0;
            }
            case WM_GETMINMAXINFO: {
                auto info=reinterpret_cast<MINMAXINFO*>(l);
                MONITORINFO mi{}; mi.cbSize=sizeof mi;
                if(GetMonitorInfoW(MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST),&mi)) {
                    info->ptMaxPosition={mi.rcWork.left-mi.rcMonitor.left,mi.rcWork.top-mi.rcMonitor.top};
                    info->ptMaxSize={mi.rcWork.right-mi.rcWork.left,mi.rcWork.bottom-mi.rcWork.top};
                }
                return 0;
            }
            case WM_SIZE: if(url && folder) layout(); return 0;
            case WM_DPICHANGED: {
                auto r=reinterpret_cast<RECT*>(l);
                SetWindowPos(window,nullptr,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER);
                layout();
                return 0;
            }
            case WM_CTLCOLOREDIT: case WM_CTLCOLORSTATIC:
                SetBkColor(HDC(w),rgb(field));
                SetTextColor(HDC(w),rgb(ink));
                return LRESULT(inputBrush);
            case WM_COMMAND:
                if(HIWORD(w)==EN_SETFOCUS) {
                    focus=HWND(l)==url?Url:Folder;
                    repaint();
                }
                if(HWND(l)==url && HIWORD(w)==EN_CHANGE) updateLink();
                if(HWND(l)==folder && HIWORD(w)==EN_CHANGE && !busy) {
                    status.clear(); error.clear(); percent=0; repaint();
                }
                return 0;
            case WM_TIMER: tick(); return 0;
            case WM_ERASEBKGND: return 1;
            case WM_PAINT: paint(); return 0;
            case WM_NCHITTEST: {
                POINT p{x,y};
                ScreenToClient(window,&p);
                if(!menu && p.y>=0 && p.y<c.px(33) && p.x<c.dx+c.px(titleRight-146)) return HTCAPTION;
                return HTCLIENT;
            }
            case WM_SETCURSOR:
                if(LOWORD(l)==HTCLIENT) {
                    SetCursor(LoadCursorW(nullptr,hot?IDC_HAND:IDC_ARROW));
                    return TRUE;
                }
                break;
            case WM_ACTIVATE:
                if(LOWORD(w)==WA_INACTIVE && menu) setMenu(false);
                break;
            case WM_MOUSEMOVE: {
                TRACKMOUSEEVENT t{sizeof(t),TME_LEAVE,window,0};
                TrackMouseEvent(&t);
                auto i=hit(x,y);
                if(i!=hot) {
                    hot=i;
                    if(i>=Choice) highlight=i-Choice;
                    SetCursor(LoadCursorW(nullptr,hot?IDC_HAND:IDC_ARROW));
                    repaint();
                }
                return 0;
            }
            case WM_MOUSELEAVE: hot=None; repaint(); return 0;
            case WM_LBUTTONDOWN:
                keyboard=false;
                pressed=hit(x,y);
                if(menu && !pressed) setMenu(false);
                else if(pressed) SetCapture(window);
                else if(!about) {
                    int cx=int((x-c.dx)/c.scale),cy=int((y-c.dy)/c.scale);
                    for(int i:{Url,Folder}) if(bounds[i].contains(cx,cy) && !busy) setFocusItem(i);
                }
                repaint();
                return 0;
            case WM_LBUTTONUP: {
                int i=pressed;
                pressed=None;
                ReleaseCapture();
                if(i && i==hit(x,y)) action(i);
                else repaint();
                return 0;
            }
            case WM_CAPTURECHANGED: pressed=None; repaint(); return 0;
            case WM_CLOSE:
                if(busy && MessageBoxW(window,L"Отменить загрузку и закрыть программу?",caption,
                                       MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2)!=IDYES) return 0;
                save();
                process.stop();
                DestroyWindow(window);
                return 0;
            case WM_DESTROY: KillTimer(window,1); PostQuitMessage(0); return 0;
        }
        return DefWindowProcW(window,m,w,l);
    }
};

LRESULT CALLBACK windowProc(HWND h,UINT m,WPARAM w,LPARAM l) {
    auto app=reinterpret_cast<App*>(GetWindowLongPtrW(h,GWLP_USERDATA));
    if(m==WM_NCCREATE) {
        app=static_cast<App*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
        app->window=h;
        SetWindowLongPtrW(h,GWLP_USERDATA,LONG_PTR(app));
    }
    return app?app->message(m,w,l):DefWindowProcW(h,m,w,l);
}

int run(HINSTANCE instance,int show) {
    App app;
    WNDCLASSW wc{};
    wc.hInstance=instance;
    wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    wc.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(101));
    wc.lpfnWndProc=windowProc;
    wc.lpszClassName=L"YouTubeDownloaderCpp";
    if(!RegisterClassW(&wc)) return 1;
    RECT area{};
    SystemParametersInfoW(SPI_GETWORKAREA,0,&area,0);
    int aw=area.right-area.left,ah=area.bottom-area.top;
    double scale=std::min({GetDpiForSystem()/96.,double(aw-12)/W,double(ah-12)/H});
    int width=int(std::round(W*scale)),height=int(std::round(H*scale));
    auto h=CreateWindowExW(WS_EX_APPWINDOW,wc.lpszClassName,caption,
        WS_POPUP|WS_CLIPCHILDREN|WS_SYSMENU|WS_MINIMIZEBOX|WS_MAXIMIZEBOX,
        area.left+(aw-width)/2,area.top+(ah-height)/2,width,height,nullptr,nullptr,instance,&app);
    if(!h) return 2;
    DWORD rounded=2,border=rgb(0x403047);
    DwmSetWindowAttribute(h,33,&rounded,sizeof rounded);
    DwmSetWindowAttribute(h,34,&border,sizeof border);
    ShowWindow(h,show);
    SetFocus(app.url);
    MSG msg{};
    while(GetMessageW(&msg,nullptr,0,0)>0) {
        if(msg.message==WM_KEYDOWN && app.key(msg.wParam)) continue;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return int(msg.wParam);
}
}

int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,PWSTR,int show) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    Gdiplus::GdiplusStartupInput input;
    ULONG_PTR token=0;
    if(Gdiplus::GdiplusStartup(&token,&input,nullptr)!=Gdiplus::Ok) return 1;
    int result=run(instance,show);
    Gdiplus::GdiplusShutdown(token);
    CoUninitialize();
    return result;
}
