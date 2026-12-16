#pragma once
#ifndef UNICODE
#define UNICODE
#define _UNICODE
#endif
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>
#include <cwctype>
#include <utility>

namespace fs = std::filesystem;
using std::wstring;
using Args = std::vector<wstring>;

inline wstring trim(const wstring& s) {
    auto start = s.find_first_not_of(L" \r\n\t");
    if (start == wstring::npos) return {};
    return s.substr(start, s.find_last_not_of(L" \r\n\t") - start + 1);
}

inline wstring wide(const std::string& s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    wstring out(n, 0);
    if (n) MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), out.data(), n);
    return out;
}

// Only pass a canonical single-video URL to the downloader.
inline wstring videoId(wstring url) {
    url = trim(url);
    auto end = url.find_first_of(L"/?#", url.find(L"://") == wstring::npos ? 0 : url.find(L"://") + 3);
    if (end == wstring::npos || url[end] != L'/') return {};
    wstring host = url.substr(0, end);
    std::transform(host.begin(), host.end(), host.begin(), [](wchar_t c){return std::towlower(c);});
    for (auto prefix : {L"https://", L"http://", L"www."})
        if (host.starts_with(prefix)) host.erase(0, wcslen(prefix));
    wstring path = url.substr(end + 1), id;
    if (host == L"youtu.be") id = path;
    else if (host == L"youtube.com" || host == L"m.youtube.com" || host == L"music.youtube.com"
             || host == L"youtube-nocookie.com") {
        if (path.starts_with(L"watch?")) {
            for (size_t i = 6; i < path.size();) {
                auto j = path.find_first_of(L"&#",i);
                if (path.compare(i,2,L"v=") == 0) {
                    id = path.substr(i + 2, j - i - 2);
                    break;
                }
                if (j == wstring::npos || path[j] == L'#') break;
                i = j + 1;
            }
        } else for (auto prefix : {L"shorts/", L"embed/", L"live/", L"v/"})
            if (path.starts_with(prefix)) id = path.substr(wcslen(prefix));
    }
    id = id.substr(0, id.find_first_of(L"?#&/"));
    if (id.size() != 11 || id.find_first_not_of(L"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") != wstring::npos)
        return {};
    return id;
}

inline const Args resolutions{L"Максимально доступное",L"2160p (4K)",L"1440p (2K)",L"1080p",L"720p",L"480p",L"360p",L"240p",L"144p"};
inline const Args bitrates{L"MP3  ·  320 кбит/с",L"MP3  ·  256 кбит/с",L"MP3  ·  192 кбит/с",L"MP3  ·  128 кбит/с",L"M4A",L"Исходный формат"};

struct Options {
    bool audio = false, silent = false;
    int videoQuality = 0, audioQuality = 0;
    wstring folder;
};

inline Args arguments(const fs::path& tools, const wstring& id, const Options& opt, bool preview) {
    Args args{(tools/L"yt-dlp.exe").wstring(),L"--ignore-config",L"--no-playlist",L"--no-colors",
              L"--encoding",L"utf-8",L"--socket-timeout",L"15",L"--js-runtimes",L"deno:" + (tools/L"deno.exe").wstring(),
              L"--ffmpeg-location",tools.wstring(),L"--print",L"video:TITLE:%(title)s",
              L"--print",L"video:AUTHOR:%(channel,uploader)s"};
    auto add = [&](Args extra){ args.insert(args.end(),extra.begin(),extra.end()); };
    if (preview) {
        add({L"--simulate",L"--retries",L"1",L"--extractor-retries",L"1"});
    } else {
        add({L"--no-simulate",L"--no-overwrites",L"--windows-filenames",L"--newline",L"--progress",
             L"--print",L"before_dl:SPLIT:%(requested_formats.1.format_id|NA)s",
             L"--progress-delta",L"0.2",L"--progress-template",L"download:PCT:%(info.vcodec)s:%(progress._percent_str)s",
             L"--progress-template",L"postprocess:POST:%(progress.status)s",L"--print",L"after_move:FILE:%(filepath)s",
             L"-P",opt.folder});
        wstring suffix;
        if (opt.audio) {
            add({L"-f",L"ba/b",L"-x"});
            if (opt.audioQuality < 4) {
                const wchar_t* rates[] = {L"320K",L"256K",L"192K",L"128K"};
                add({L"--audio-format",L"mp3",L"--audio-quality",rates[opt.audioQuality]});
                suffix = wstring(L" [") + rates[opt.audioQuality] + L"]";
            } else if (opt.audioQuality == 4) {
                add({L"--audio-format",L"m4a"});
                suffix = L" [M4A]";
            } else suffix = L" [audio]";
        } else {
            wstring limit;
            if (opt.videoQuality) {
                auto height = resolutions.at(opt.videoQuality);
                limit = L"[height<=" + height.substr(0,height.find(L'p')) + L"]";
            }
            if (opt.silent) add({L"-f",L"bv"+limit});
            else add({L"-f",L"bv*"+limit+L"+ba/b"+limit,L"--merge-output-format",L"mp4/mkv"});
            suffix = opt.silent ? L" [silent]" : L"";
            suffix += L" [%(height)sp]";
        }
        add({L"-o",L"%(title).110B [%(id)s]"+suffix+L".%(ext)s"});
    }
    add({L"--",L"https://www.youtube.com/watch?v="+id});
    return args;
}

// Windows command-line quoting, including trailing backslashes in directory names.
inline wstring quotedArg(const wstring& s) {
    wstring out = L"\"";
    size_t slashes = 0;
    for (auto c : s) {
        if (c == L'\\') { ++slashes; continue; }
        out.append(c == L'"' ? 2*slashes + 1 : slashes, L'\\');
        slashes = 0;
        out += c;
    }
    return out.append(2*slashes,L'\\') + L'"';
}

struct Handle {
    HANDLE h = nullptr;
    Handle() = default;
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    ~Handle() { reset(); }
    void reset(HANDLE next = nullptr) {
        if (h && h != INVALID_HANDLE_VALUE) CloseHandle(h);
        h = next;
    }
};

// Reading only available bytes keeps the UI responsive during network requests.
// The job owns the entire process tree, including ffmpeg and deno.
class Process {
    Handle job, process, reader;
    std::string pending;
public:
    bool active() const { return process.h != nullptr; }
    void stop() {
        job.reset();
        process.reset();
        reader.reset();
        pending.clear();
    }
    bool start(const Args& args) {
        stop();
        wstring cmd;
        for (auto& arg : args) cmd += quotedArg(arg) + L" ";
        SECURITY_ATTRIBUTES sa{sizeof(sa),nullptr,TRUE};
        Handle writer, input;
        input.reset(CreateFileW(L"NUL",GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,&sa,OPEN_EXISTING,0,nullptr));
        job.reset(CreateJobObjectW(nullptr,nullptr));
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION info{};
        info.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if (!job.h || !SetInformationJobObject(job.h,JobObjectExtendedLimitInformation,&info,sizeof(info))
            || !CreatePipe(&reader.h,&writer.h,&sa,0) || !SetHandleInformation(reader.h,HANDLE_FLAG_INHERIT,0))
            return false;
        STARTUPINFOW si{};
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESTDHANDLES;
        si.hStdInput = input.h;
        si.hStdOutput = si.hStdError = writer.h;
        PROCESS_INFORMATION pi{};
        if (!CreateProcessW(args[0].c_str(),cmd.data(),nullptr,nullptr,TRUE,CREATE_NO_WINDOW|CREATE_SUSPENDED,
                            nullptr,nullptr,&si,&pi)) return false;
        process.reset(pi.hProcess);
        Handle thread;
        thread.reset(pi.hThread);
        if (!AssignProcessToJobObject(job.h,process.h) || ResumeThread(thread.h) == DWORD(-1)) {
            TerminateProcess(process.h,1);
            stop();
            return false;
        }
        return true;
    }
    template<class Callback> bool poll(Callback line, DWORD& code) {
        if (!active()) return false;
        bool done = WaitForSingleObject(process.h,0) == WAIT_OBJECT_0;
        DWORD n = 0;
        char buf[8192];
        while (PeekNamedPipe(reader.h,nullptr,0,nullptr,&n,nullptr) && n) {
            if (!ReadFile(reader.h,buf,std::min(n,DWORD(sizeof buf)),&n,nullptr) || !n) break;
            pending.append(buf,n);
            size_t pos;
            while ((pos = pending.find_first_of("\r\n")) != std::string::npos) {
                if (pos) line(wide(pending.substr(0,pos)));
                pending.erase(0,pos+1);
            }
        }
        if (!done) return false;
        if (!pending.empty()) line(wide(pending));
        GetExitCodeProcess(process.h,&code);
        stop();
        return true;
    }
};
