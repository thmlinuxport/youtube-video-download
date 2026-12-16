$ErrorActionPreference = 'Stop'
# The release ships this script beside the EXE. Source builds use dist/.
$portable = Test-Path -LiteralPath (Join-Path $PSScriptRoot 'YouTube Downloader.exe')
$target = if ($portable) { Join-Path $PSScriptRoot 'tools' } else { Join-Path $PSScriptRoot 'dist\tools' }
$cache = if ($portable) { Join-Path $target 'cache' } else { Join-Path $PSScriptRoot 'build' }
New-Item -Type Directory -Force -Path $target,$cache | Out-Null
Add-Type -AssemblyName System.IO.Compression.FileSystem

function Get-VerifiedFile($Name, $Url, $Checksums, $Pattern) {
    $path = Join-Path $cache $Name
    $manifest = (curl.exe -fsSL --proto '=https' --retry 3 $Checksums) -join "`n"
    if ($LASTEXITCODE -ne 0 -or $manifest -notmatch $Pattern) { throw "Cannot read SHA256 for $Name" }
    $hash = $Matches[1]
    if (!(Test-Path -LiteralPath $path) -or (Get-FileHash -LiteralPath $path).Hash -ne $hash) {
        Write-Host "Downloading $Name"
        curl.exe -fsSL --proto '=https' --retry 3 --output $path $Url
        if ($LASTEXITCODE -ne 0 -or (Get-FileHash -LiteralPath $path).Hash -ne $hash) {
            throw "Download failed or SHA256 mismatch for $Name"
        }
    }
    Write-Host "Verified $Name  $hash"
    return $path
}

function Copy-ZipTools($Path, $Names) {
    $zip = [IO.Compression.ZipFile]::OpenRead($Path)
    try {
        foreach ($name in $Names) {
            $item = $zip.Entries | Where-Object Name -eq $name | Select-Object -First 1
            if (!$item) { throw "Missing $name in $Path" }
            [IO.Compression.ZipFileExtensions]::ExtractToFile($item,(Join-Path $target $name),$true)
        }
    } finally { $zip.Dispose() }
}

$yt = 'https://github.com/yt-dlp/yt-dlp/releases/latest/download'
$exe = Get-VerifiedFile 'yt-dlp.exe' "$yt/yt-dlp.exe" "$yt/SHA2-256SUMS" '(?m)^([a-f0-9]{64})\s+yt-dlp\.exe\s*$'
Copy-Item -LiteralPath $exe -Destination $target -Force
$deno = 'https://github.com/denoland/deno/releases/latest/download/deno-x86_64-pc-windows-msvc.zip'
Copy-ZipTools (Get-VerifiedFile 'deno.zip' $deno "$deno.sha256sum" '\b([a-f0-9]{64})\b') @('deno.exe')
$ff = 'https://www.gyan.dev/ffmpeg/builds/ffmpeg-release-essentials.zip'
Copy-ZipTools (Get-VerifiedFile 'ffmpeg.zip' $ff "$ff.sha256" '\b([a-f0-9]{64})\b') @('ffmpeg.exe','ffprobe.exe','LICENSE')
Write-Host "Components ready in $target"
