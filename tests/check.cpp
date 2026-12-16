#include "../src/download.hpp"
#include <cassert>
#include <iostream>
#include <shellapi.h>

int wmain(int argc, wchar_t** argv) {
    assert(videoId(L" https://youtu.be/BaW_jenozKc?t=1 ") == L"BaW_jenozKc");
    assert(videoId(L"https://www.youtube.com/watch?list=a&v=BaW_jenozKc") == L"BaW_jenozKc");
    assert(videoId(L"m.youtube.com/shorts/BaW_jenozKc") == L"BaW_jenozKc");
    assert(videoId(L"https://youtube.com.example/watch?v=BaW_jenozKc").empty());
    assert(videoId(L"https://youtube.com/watch?v=abc").empty());
    assert(videoId(L"https://youtube.com/playlist?list=BaW_jenozKc").empty());
    auto tools = fs::absolute(L"dist/tools");
    Options opt;
    opt.videoQuality = 8;
    opt.folder = fs::absolute(L"build/test videos").wstring();
    auto args = arguments(tools,L"BaW_jenozKc",opt,false);
    assert(std::find(args.begin(),args.end(),L"bv*[height<=144]+ba/b[height<=144]") != args.end());
    args.push_back(L"D:\\Новая папка\\");
    args.push_back(L"x\"y");
    wstring command;
    for (auto& arg : args) command += quotedArg(arg)+L" ";
    int count;
    auto parsed = CommandLineToArgvW(command.c_str(), &count);
    assert(parsed && Args(parsed, parsed+count) == args);
    LocalFree(parsed);
    std::cout << "Local checks passed\n";
    if (argc < 2) return 0;
    auto id = videoId(argv[1]);
    assert(!id.empty());
    wstring mode = argc > 2 ? argv[2] : L"preview";
    opt.audio = mode == L"audio";
    opt.silent = mode == L"silent";
    Process process;
    if (!process.start(arguments(tools,id,opt,mode==L"preview"))) return 2;
    DWORD code = 1;
    bool metadata = false, file = false;
    auto print = [&](const wstring& line) {
        if (line.starts_with(L"TITLE:")) metadata = true;
        if (line.starts_with(L"FILE:")) file = fs::is_regular_file(line.substr(5));
        auto n = WideCharToMultiByte(CP_UTF8,0,line.data(),line.size(),nullptr,0,nullptr,nullptr);
        std::string s(n,0);
        WideCharToMultiByte(CP_UTF8,0,line.data(),line.size(),s.data(),n,nullptr,nullptr);
        std::cout << s << std::endl;
    };
    for (int i=0; i<1800; ++i) {
        if (process.poll(print,code)) return code || !metadata || (mode!=L"preview" && !file);
        Sleep(100);
    }
    return 3;
}
