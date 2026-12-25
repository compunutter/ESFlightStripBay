# Builds the test programs into tests\bin. They do not need EuroScope to be running.
$ErrorActionPreference = 'Stop'
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$bin = Join-Path $PSScriptRoot 'bin'
$obj = Join-Path $bin 'obj'
New-Item -ItemType Directory -Force $obj | Out-Null
$source = Join-Path $PSScriptRoot '..\ESFlightStripBay'

# Everything but the files that need EuroScope.
$core = Get-ChildItem $source -Filter *.cpp | Where-Object { $_.BaseName -notin 'ESFlightStripBay', 'Plugin', 'FlightSource' }
$programs = Get-ChildItem $PSScriptRoot -Filter *.cpp
$files = (@($core) + @($programs) | ForEach-Object { "`"$($_.FullName)`"" }) -join ' '
$libraries = 'user32.lib gdi32.lib gdiplus.lib advapi32.lib shell32.lib ole32.lib'
$options = '/nologo /c /MP /O2 /MD /EHsc /W4 /std:c++17 /DWIN32 /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS'
$commands = @("call `"$vs\VC\Auxiliary\Build\vcvarsamd64_x86.bat`" >nul", "cl $options /Fo`"$obj\\`" $files")
$objects = ($core | ForEach-Object { "`"$obj\$($_.BaseName).obj`"" }) -join ' '
foreach ($program in $programs) {
	$commands += "link /nologo /out:`"$bin\$($program.BaseName).exe`" `"$obj\$($program.BaseName).obj`" $objects $libraries"
}

# The stand-in for EuroScope has the name of the real thing, so it has a folder to itself.
if (Test-Path "$PSScriptRoot\adapter\fake_euroscope.cpp") {
	$adapter = Join-Path $bin 'adapter'
	New-Item -ItemType Directory -Force $adapter | Out-Null
	$latin = [Text.Encoding]::GetEncoding(1252)
	$header = [IO.File]::ReadAllText("$source\sdk\EuroScopePlugIn.h", $latin)
	[IO.File]::WriteAllText("$adapter\EuroScopePlugIn.h", $header.Replace('__declspec ( dllimport )', '__declspec ( dllexport )'), $latin)
	$commands += "cl $options /W3 /wd4273 /I`"$adapter`" /Fo`"$adapter\\`" `"$PSScriptRoot\adapter\fake_euroscope.cpp`" `"$PSScriptRoot\adapter\run.cpp`""
	$commands += "link /nologo /dll /out:`"$adapter\EuroScopePlugInDll.dll`" `"$adapter\fake_euroscope.obj`" $objects $libraries"
	$commands += "link /nologo /out:`"$adapter\run.exe`" `"$adapter\run.obj`" $libraries"
}
$script = Join-Path $obj 'build.cmd'
Set-Content -Path $script -Encoding ascii -Value (@('@echo off') + ($commands | ForEach-Object { "$_`r`nif errorlevel 1 exit /b 1" }))
& cmd /c $script
exit $LASTEXITCODE
