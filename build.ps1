param(
    [string]$VcVars32,
    [string]$GameRoot
)
$ErrorActionPreference = 'Stop'
if (!$VcVars32) {
    $locator = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    $vs = & $locator -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (!$vs) { throw 'Install the Visual Studio C++ desktop tools or specify -VcVars32.' }
    $VcVars32 = Join-Path $vs 'VC\Auxiliary\Build\vcvars32.bat'
}
if (!(Test-Path -LiteralPath $VcVars32)) { throw 'Missing vcvars32.bat' }
if ($GameRoot) { $GameRoot = (Resolve-Path -LiteralPath $GameRoot).Path.TrimEnd('\') }
Push-Location (Join-Path $PSScriptRoot 'VisorMod')
try {
    python build_beam.py
    if ($LASTEXITCODE -ne 0) { throw 'Projector generation failed.' }
    $cl = 'cl /nologo /std:c++17 /O2 /MT /W4 /EHsc '
    $cmd = 'call "' + $VcVars32 + '" && rc /nologo Beam.rc && ' + $cl + '/LD VisorMod.cpp Beam.res /link /OUT:ToggleableDynamicFlashlight.asi && ' + $cl + 'test.cpp Beam.res && test.exe'
    if ($GameRoot) { $cmd += ' && ' + $cl + 'test_fmod.cpp && ' + $cl + 'test_beam.cpp' }
    cmd.exe /d /c $cmd
    if ($LASTEXITCODE -ne 0) { throw 'Build or unit tests failed.' }
    if ($GameRoot) {
        .\test_fmod.exe $GameRoot
        if ($LASTEXITCODE -ne 0) { throw 'FMOD test failed.' }
        .\test_beam.exe (Join-Path $GameRoot 'Build\Final\Bioshock2HD.exe')
        if ($LASTEXITCODE -ne 0) { throw 'D3D11 test failed.' }
    }
    $out = New-Item -ItemType Directory -Force -Path (Join-Path $PSScriptRoot 'Build\Final')
    Copy-Item -LiteralPath '.\ToggleableDynamicFlashlight.asi','..\ToggleableDynamicFlashlight.ini' -Destination $out.FullName -Force
} finally { Pop-Location }
