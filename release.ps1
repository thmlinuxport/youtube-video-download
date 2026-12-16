$ErrorActionPreference = 'Stop'
Push-Location $PSScriptRoot
try {
    New-Item -ItemType Directory -Force -Path release | Out-Null
    $name = 'YouTube-Downloader-x64.zip'
    $zip = Join-Path 'release' $name
    # Only distribute project files. The user's dist/ may contain other tools or personal data.
    $files = @('dist\YouTube Downloader.exe','tools.ps1','docs\START.txt','LICENSE')
    foreach ($file in $files) {
        if (!(Test-Path -LiteralPath $file -PathType Leaf)) { throw "Missing $file. Run build.ps1 first." }
    }
    Compress-Archive -LiteralPath $files -DestinationPath $zip -Force
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $archive = [IO.Compression.ZipFile]::OpenRead((Resolve-Path -LiteralPath $zip).Path)
    try {
        $expected = $files | ForEach-Object { Split-Path $_ -Leaf }
        if (Compare-Object $expected $archive.Entries.FullName) { throw 'Unexpected ZIP contents' }
        foreach ($file in $files) {
            $entry = $archive.GetEntry((Split-Path $file -Leaf))
            $stream = $entry.Open()
            try {
                $actual = (Get-FileHash -InputStream $stream -Algorithm SHA256).Hash
                if ($actual -ne (Get-FileHash -LiteralPath $file).Hash) { throw "ZIP verification failed for $file" }
            } finally { $stream.Dispose() }
        }
    } finally { $archive.Dispose() }
    $hash = (Get-FileHash -LiteralPath $zip).Hash.ToLowerInvariant()
    "$hash  $name" | Set-Content -LiteralPath "$zip.sha256" -Encoding ascii
    Write-Host "Verified $zip ($hash)"
} finally { Pop-Location }
