@echo off
rem Build Ja2_AI using Visual Studio 2026 (MSBuild / toolset v145).
rem Uses ja2_VS2026.sln and *_VS2026.vcxproj (artifacts go to build\VS2026, lib\VS2026, bin\VS2026).
rem
rem Usage:
rem   build_vs2026.cmd [Debug|Release|MapEditor|MapEditorD|Release_WithDebugInfo] [extra MSBuild args...]

setlocal enabledelayedexpansion

set "CONFIG=%~1"
if "%CONFIG%"=="" set "CONFIG=Debug"

set "EXTRA_ARGS="
if not "%~1"=="" shift
:collect_args
if "%~1"=="" goto args_done
set "EXTRA_ARGS=%EXTRA_ARGS% %1"
shift
goto collect_args
:args_done

set "MSBUILD="
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"

if exist "%VSWHERE%" (
    for /f "usebackq delims=" %%I in (`"%VSWHERE%" -version "[18.0,19.0)" -products * -requires Microsoft.Component.MSBuild -find MSBuild\**\Bin\MSBuild.exe 2^>nul`) do (
        if not defined MSBUILD set "MSBUILD=%%I"
    )
)

if not defined MSBUILD (
    for %%E in (Enterprise Professional Community BuildTools) do (
        if not defined MSBUILD if exist "%ProgramFiles%\Microsoft Visual Studio\18\%%E\MSBuild\Current\Bin\MSBuild.exe" (
            set "MSBUILD=%ProgramFiles%\Microsoft Visual Studio\18\%%E\MSBuild\Current\Bin\MSBuild.exe"
        )
    )
)

if not defined MSBUILD (
    echo [build_vs2026] ERROR: Visual Studio 2026 MSBuild.exe not found.
    echo [build_vs2026] Ensure VS 2026 with "Desktop development with C++" is installed.
    exit /b 1
)

echo [build_vs2026] MSBuild="%MSBUILD%"
echo [build_vs2026] Solution=ja2_VS2026.sln Configuration=%CONFIG% Platform=Win32 (toolset v145)
"%MSBUILD%" "%~dp0ja2_VS2026.sln" /p:Configuration=%CONFIG% /p:Platform=Win32 /m /v:minimal /nologo %EXTRA_ARGS%
exit /b %ERRORLEVEL%
