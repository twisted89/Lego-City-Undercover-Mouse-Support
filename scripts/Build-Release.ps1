param([string]$Version = '1.0.1', [switch]$SkipPackage, [string]$GameFolder)
$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
Set-Location $repo
if (!(Get-Command cl.exe -ErrorAction SilentlyContinue))
{
	$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
	if (!(Test-Path $vswhere)) { throw 'Install Visual Studio 2026 C++ Build Tools (v145) and the Windows SDK.' }
	$installation = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
	if (!$installation) { throw 'No Visual Studio C++ installation found.' }
	& (Join-Path $installation 'Common7/Tools/Launch-VsDevShell.ps1') -Arch amd64 -HostArch amd64 -SkipAutomaticLocation
}
function Invoke-Checked([string]$Command, [string[]]$Arguments)
{
	& $Command @Arguments
	if ($LASTEXITCODE -ne 0) { throw "$Command exited with $LASTEXITCODE" }
}
New-Item -ItemType Directory -Force Release/obj | Out-Null
Invoke-Checked msbuild.exe @('lcu_mouse.vcxproj','/t:Rebuild','/p:Configuration=Release','/p:Platform=x64','/nologo','/verbosity:minimal')
$common = @('/nologo','/std:c++17','/EHsc','/W4','/MT','/DWIN32_LEAN_AND_MEAN','/FoRelease/obj/')
Invoke-Checked cl.exe ($common + @('/WX','src/tests/MouseCameraStateTests.cpp','src/camera/MouseCameraState.cpp','/Fe:Release/obj/MouseCameraStateTests.exe'))
Invoke-Checked './Release/obj/MouseCameraStateTests.exe' @()
Invoke-Checked cl.exe ($common + @('/WX','src/tests/ScannerModeStateTests.cpp','src/camera/ScannerModeState.cpp','/Fe:Release/obj/ScannerModeStateTests.exe'))
Invoke-Checked './Release/obj/ScannerModeStateTests.exe' @()
Invoke-Checked cl.exe ($common + @('/WX','src/tests/FreeRunTimerStateTests.cpp','src/game/FreeRunTimerState.cpp','/Fe:Release/obj/FreeRunTimerStateTests.exe'))
Invoke-Checked './Release/obj/FreeRunTimerStateTests.exe' @()
Invoke-Checked cl.exe ($common + @('/WX','/Isrc/third_party/minhook','src/tests/FreeRunTimerHooksTests.cpp','src/game/FreeRunTimerState.cpp','/Fe:Release/obj/FreeRunTimerHooksTests.exe'))
Invoke-Checked './Release/obj/FreeRunTimerHooksTests.exe' @()
Invoke-Checked cl.exe ($common + @('src/tests/RawInputLifecycleTests.cpp','src/input/RawInput.cpp','Setupapi.lib','User32.lib','/Fe:Release/obj/RawInputLifecycleTests.exe'))
Invoke-Checked './Release/obj/RawInputLifecycleTests.exe' @()
Invoke-Checked cl.exe ($common + @('/WX','/Isrc/third_party/mini','src/tests/SettingsTests.cpp','src/config/Settings.cpp','/Fe:Release/obj/SettingsTests.exe'))
Invoke-Checked './Release/obj/SettingsTests.exe' @()
Invoke-Checked cl.exe ($common + @('/WX','src/tests/MinimapCompassTests.cpp','src/game/MinimapCompass.cpp','/Fe:Release/obj/MinimapCompassTests.exe'))
Invoke-Checked './Release/obj/MinimapCompassTests.exe' @()
Invoke-Checked cl.exe ($common + @('/WX','src/tests/MouseDisguiseWheelTests.cpp','src/input/MouseDisguiseWheel.cpp','/Fe:Release/obj/MouseDisguiseWheelTests.exe'))
Invoke-Checked './Release/obj/MouseDisguiseWheelTests.exe' @()
if ($GameFolder)
{
	$gameExecutable = (Resolve-Path -LiteralPath (Join-Path $GameFolder 'LEGOLCUR_DX11.exe')).Path
	Invoke-Checked cl.exe ($common + @('/WX', '/Isrc/input', '/Isrc/config', '/Isrc/third_party/mini', '/Isrc/third_party/minhook',
		'src/tests/MouseDisguiseWheelNativeTests.cpp', 'src/input/MouseDisguiseWheel.cpp',
		'Release/obj/hook.obj', 'Release/obj/buffer.obj', 'Release/obj/trampoline.obj', 'Release/obj/hde64.obj',
		'/Fe:Release/obj/MouseDisguiseWheelNativeTests.exe', '/link', '/LTCG'))
	Invoke-Checked './Release/obj/MouseDisguiseWheelNativeTests.exe' @($gameExecutable)
	Invoke-Checked cl.exe ($common + @('/WX', '/Isrc/game', '/Isrc/third_party/minhook',
		'src/tests/FreeRunTimerNativeTests.cpp', 'Release/obj/FreeRunTimerHooks.obj',
		'Release/obj/FreeRunTimerState.obj', 'Release/obj/hook.obj', 'Release/obj/buffer.obj',
		'Release/obj/trampoline.obj', 'Release/obj/hde64.obj',
		'/Fe:Release/obj/FreeRunTimerNativeTests.exe', '/link', '/LTCG'))
	Invoke-Checked './Release/obj/FreeRunTimerNativeTests.exe' @($gameExecutable)
}
Invoke-Checked cl.exe ($common + @('/WX','src/tests/RedBrickPreferencesTests.cpp','src/config/RedBrickPreferences.cpp','/Fe:Release/obj/RedBrickPreferencesTests.exe'))
Invoke-Checked './Release/obj/RedBrickPreferencesTests.exe' @("Release/obj/red-brick-test-$([guid]::NewGuid()).ini")
Invoke-Checked cl.exe ($common + @('/WX','src/tests/ProxyLoaderTests.cpp','src/steam_proxy/ProxyLoader.cpp','/Fe:Release/obj/ProxyLoaderTests.exe'))
Invoke-Checked cl.exe ($common + @('/WX','src/tests/ProxyForwardingTests.cpp','/Fe:Release/obj/ProxyForwardingTests.exe'))
& (Join-Path $PSScriptRoot 'Test-Proxy.ps1')
& (Join-Path $PSScriptRoot 'Test-HookStartup.ps1')
if (!$SkipPackage)
{
	& (Join-Path $PSScriptRoot 'Package-Release.ps1') -Version $Version
	& (Join-Path $PSScriptRoot 'Test-Package.ps1') -Zip (Join-Path $repo "Release/packages/LegoCityUndercoverPlus.v$Version.zip")
}
