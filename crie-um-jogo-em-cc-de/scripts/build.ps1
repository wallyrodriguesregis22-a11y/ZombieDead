$ErrorActionPreference = "Stop"

$root = Split-Path -Parent $PSScriptRoot
$buildDir = Join-Path $root "build"
$source = Join-Path $root "src\main.cpp"
$installerSource = Join-Path $root "src\installer.cpp"
$output = Join-Path $buildDir "ZombieDeadlineFPS.exe"
$installerOutput = Join-Path $buildDir "ZombieDeadlineFPSSetup.exe"
$resourceScript = Join-Path $buildDir "installer_payload.rc"
$resourceOutput = Join-Path $buildDir "installer_payload.res"

New-Item -ItemType Directory -Force -Path $buildDir | Out-Null

$cl = Get-Command cl.exe -ErrorAction SilentlyContinue
$gpp = Get-Command g++.exe -ErrorAction SilentlyContinue

function New-InstallerResource {
    $payloadPath = $output.Replace('\', '/')
    Set-Content -Path $resourceScript -Value "101 RCDATA `"$payloadPath`"" -Encoding ASCII
}

function Assert-Success($message) {
    if ($LASTEXITCODE -ne 0) {
        throw $message
    }
}

function Invoke-MsvcBuild {
    & cl.exe /nologo /std:c++20 /EHsc /W4 /O2 /DUNICODE /D_UNICODE $source /Fe:$output /link user32.lib gdi32.lib winmm.lib /SUBSYSTEM:WINDOWS
    Assert-Success "Falha ao compilar o jogo."

    New-InstallerResource
    & rc.exe /nologo /fo $resourceOutput $resourceScript
    Assert-Success "Falha ao gerar recurso do instalador."

    & cl.exe /nologo /std:c++20 /EHsc /W4 /O2 /DUNICODE /D_UNICODE $installerSource $resourceOutput /Fe:$installerOutput /link user32.lib shell32.lib ole32.lib advapi32.lib /SUBSYSTEM:WINDOWS
    Assert-Success "Falha ao compilar o instalador."
}

$gameMsvcArgs = "/nologo /std:c++20 /EHsc /W4 /O2 /DUNICODE /D_UNICODE `"$source`" /Fe:`"$output`" /link user32.lib gdi32.lib winmm.lib /SUBSYSTEM:WINDOWS"
$rcArgs = "/nologo /fo `"$resourceOutput`" `"$resourceScript`""
$installerMsvcArgs = "/nologo /std:c++20 /EHsc /W4 /O2 /DUNICODE /D_UNICODE `"$installerSource`" `"$resourceOutput`" /Fe:`"$installerOutput`" /link user32.lib shell32.lib ole32.lib advapi32.lib /SUBSYSTEM:WINDOWS"

if ($cl) {
    Invoke-MsvcBuild
    exit 0
}

$vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"
if (Test-Path $vswhere) {
    $vsInstall = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if ($vsInstall) {
        $devCmd = Join-Path $vsInstall "Common7\Tools\VsDevCmd.bat"
        if (Test-Path $devCmd) {
            New-InstallerResource
            & cmd.exe /d /s /c "`"$devCmd`" -arch=x64 -host_arch=x64 && cl.exe $gameMsvcArgs && rc.exe $rcArgs && cl.exe $installerMsvcArgs"
            exit $LASTEXITCODE
        }
    }
}

if ($gpp) {
    & g++.exe -std=c++20 -O2 -Wall -Wextra -pedantic -municode $source -o $output -lgdi32 -luser32 -lwinmm -mwindows
    exit $LASTEXITCODE
}

throw "Nenhum compilador C++ encontrado. Instale 'Visual Studio Build Tools' ou 'MSYS2 MinGW 64-bit' e reinicie o VS Code."
