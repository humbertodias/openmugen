# SPDX-License-Identifier: MIT
#
# Installs an OpenMugen release on Windows: the game, the character editor and the data folder, from the same
# version, into $HOME\openmugen, and puts that folder on the user's Path.
#
#   irm https://raw.githubusercontent.com/humbertodias/openmugen/main/scripts/install.ps1 | iex
#
# Run it again to update. What you added is kept: openmugen.cfg, and characters, stages and other files in data.
# The release's files are written over the ones you have; editor\ is replaced.
#
# Settings, as parameters or from the environment:
#   OPENMUGEN_HOME     where to install (default: $HOME\openmugen)
#   OPENMUGEN_VERSION  a release tag such as v1.2.0 (default: latest)
#   OPENMUGEN_EDITOR   0 to leave the editor out (default: 1)
#   OPENMUGEN_PATH     0 to leave the user's Path alone (default: 1)
#   OPENMUGEN_REPO     owner/repository of the releases (default: humbertodias/openmugen)
#   OPENMUGEN_API_URL, OPENMUGEN_DOWNLOAD_URL  GitHub's API and download addresses, for tests
[CmdletBinding()]
param(
    [string]$Repo = $(if ($env:OPENMUGEN_REPO) { $env:OPENMUGEN_REPO } else { "humbertodias/openmugen" }),
    [string]$InstallDir = $(if ($env:OPENMUGEN_HOME) { $env:OPENMUGEN_HOME } else { Join-Path $HOME "openmugen" }),
    [string]$Version = $(if ($env:OPENMUGEN_VERSION) { $env:OPENMUGEN_VERSION } else { "latest" }),
    [bool]$Editor = $($env:OPENMUGEN_EDITOR -ne "0"),
    [bool]$SetPath = $($env:OPENMUGEN_PATH -ne "0"),
    [string]$ApiUrl = $(if ($env:OPENMUGEN_API_URL) { $env:OPENMUGEN_API_URL } else { "https://api.github.com" }),
    [string]$DownloadUrl = $(if ($env:OPENMUGEN_DOWNLOAD_URL) { $env:OPENMUGEN_DOWNLOAD_URL } else { "https://github.com" })
)

$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"  # Invoke-WebRequest is far slower with its progress bar

function Write-Info([string]$Message) { Write-Host "  $Message" }
function Write-Note([string]$Message) { Write-Warning $Message }

function Resolve-Tag {
    if ($Version -ne "latest") { return $Version }
    $release = Invoke-RestMethod -Uri "$ApiUrl/repos/$Repo/releases/latest" -UseBasicParsing
    if (-not $release.tag_name) { throw "can't find the latest release's tag" }
    return $release.tag_name
}

function Resolve-Arch {
    $arch = [System.Runtime.InteropServices.RuntimeInformation]::OSArchitecture.ToString()
    switch ($arch) {
        "X64" { return "x86_64" }
        # No Windows arm64 release: the x86_64 one runs there through Windows' emulation.
        "Arm64" { Write-Note "no Windows arm64 release: installing the x86_64 one, which Windows emulates"; return "x86_64" }
        default { throw "no release for $arch" }
    }
}

# Downloads a release asset into the work folder; $false when the release hasn't it.
function Get-Asset([string]$Asset) {
    Write-Info "Downloading $Asset"
    try {
        Invoke-WebRequest -Uri "$DownloadUrl/$Repo/releases/download/$tag/$Asset" -OutFile (Join-Path $work $Asset) `
            -UseBasicParsing
        return $true
    } catch {
        return $false
    }
}

# Unpacks a zip apart, and gives the folder it holds.
function Expand-Asset([string]$Asset) {
    $into = Join-Path $work ("unpacked-" + $Asset)
    Expand-Archive -LiteralPath (Join-Path $work $Asset) -DestinationPath $into -Force
    $folder = Get-ChildItem -Path $into -Directory | Select-Object -First 1
    if (-not $folder) { throw "$Asset has no folder in it" }
    return $folder.FullName
}

# Copies a folder's contents over another's: files already there that the folder hasn't stay.
function Copy-Over([string]$From, [string]$To) {
    New-Item -ItemType Directory -Path $To -Force | Out-Null
    Copy-Item -Path (Join-Path $From "*") -Destination $To -Recurse -Force
}

Write-Host "OpenMugen installer" -ForegroundColor White
$tag = Resolve-Tag
$arch = Resolve-Arch
Write-Info "Version : $tag"
Write-Info "Platform: windows/$arch"
Write-Info "Install : $InstallDir"
Write-Host ""

$work = Join-Path ([System.IO.Path]::GetTempPath()) ("openmugen-install-" + [guid]::NewGuid().ToString("N"))
New-Item -ItemType Directory -Path $work | Out-Null
$editorProgram = $null
try {
    $game = "openmugen-$tag-windows-$arch.zip"
    if (-not (Get-Asset $game)) { throw "the release $tag has no $game" }
    # Over what is there: files of the player's own, such as openmugen.cfg, stay.
    Copy-Over (Expand-Asset $game) $InstallDir

    $data = "openmugen-data-$tag.zip"
    if (Get-Asset $data) {
        # Over what is there: characters, stages and other files the player added stay.
        Copy-Over (Join-Path (Expand-Asset $data) "data") (Join-Path $InstallDir "data")
    } elseif (Test-Path (Join-Path $InstallDir "data")) {
        # Releases before the data had a package of its own brought it in the game's.
        Write-Note "the release $tag has no ${data}: the game's package brought the data"
    } else {
        throw "the release $tag has no $data, and the game came without data"
    }

    if ($Editor) {
        $editorZip = "openmugen-editor-$tag-windows-$arch.zip"
        if (Get-Asset $editorZip) {
            # In editor\ next to the game, where its Editor menu looks for it.
            $editorDir = Join-Path $InstallDir "editor"
            $unpacked = Expand-Asset $editorZip
            if (Test-Path $editorDir) { Remove-Item -Recurse -Force $editorDir }
            Move-Item -Path $unpacked -Destination $editorDir
            $editorProgram = Join-Path $editorDir "openmugen-editor.exe"
        } else {
            Write-Note "the release $tag has no ${editorZip}: the editor is left out"
        }
    }
}
finally {
    Remove-Item -Recurse -Force $work -ErrorAction SilentlyContinue
}

if ($SetPath) {
    [Environment]::SetEnvironmentVariable("OPENMUGEN_HOME", $InstallDir, "User")
    $userPath = [Environment]::GetEnvironmentVariable("Path", "User")
    if (-not $userPath) { $userPath = "" }
    $parts = @($userPath -split ";" | Where-Object { $_ -and $_ -ne $InstallDir })
    [Environment]::SetEnvironmentVariable("Path", ((@($InstallDir) + $parts) -join ";"), "User")
    $env:OPENMUGEN_HOME = $InstallDir
    if (-not (($env:Path -split ";") -contains $InstallDir)) { $env:Path = "$InstallDir;$env:Path" }
}

Write-Host ""
Write-Host "OpenMugen $tag is installed in $InstallDir" -ForegroundColor Green
Write-Info ("Play: " + (Join-Path $InstallDir "openmugen.exe"))
if ($editorProgram) { Write-Info "Editor: $editorProgram, or from the game's Editor menu" }
if ($SetPath) { Write-Info "It is on your Path: new terminals find openmugen." }
