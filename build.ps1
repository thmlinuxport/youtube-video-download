param([switch]$Test, [switch]$Tools)
$ErrorActionPreference = 'Stop'
Push-Location $PSScriptRoot
try {
    New-Item -ItemType Directory -Force -Path build, dist | Out-Null
    if ($Tools) { & .\tools.ps1 }
    windres.exe src/app.rc -O coff -o build/app.res
    if ($LASTEXITCODE) { throw 'Resource compilation failed' }
    $flags = @('-std=c++20','-O2','-Wall','-Wextra','-municode','-static','-s','-finput-charset=UTF-8','-fexec-charset=UTF-8')
    g++.exe @flags -mwindows src/main.cpp build/app.res -o 'dist/YouTube Downloader.exe' -lgdiplus -lgdi32 -luser32 -lcomctl32 -ldwmapi -lshlwapi -lshell32 -lole32 -luuid -lwinhttp
    if ($LASTEXITCODE) { throw 'App compilation failed' }
    if ($Test) {
        g++.exe @flags tests/check.cpp -o build/check.exe -lshell32
        if ($LASTEXITCODE) { throw 'Test compilation failed' }
        & .\build\check.exe
        if ($LASTEXITCODE) { throw 'Tests failed' }
        g++.exe @flags tests/ui.cpp build/app.res -o build/ui-test.exe -lgdiplus -lgdi32 -luser32 -lcomctl32 -ldwmapi -lshlwapi -lshell32 -lole32 -luuid -lwinhttp
        if ($LASTEXITCODE) { throw 'UI test compilation failed' }
        & .\build\ui-test.exe
        if ($LASTEXITCODE) { throw 'UI tests failed' }
    }
    Get-Item -LiteralPath 'dist/YouTube Downloader.exe'
} finally { Pop-Location }
