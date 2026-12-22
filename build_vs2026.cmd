@echo off
rem travnik: сборка мода через MSBuild из Visual Studio 2026.
rem Использует отдельные проекты *_VS2026.vcxproj (toolset v145) и солюшен
rem ja2_VS2026.sln; артефакты кладутся в lib\VS2026 / build\VS2026, не смешиваясь
rem с VS2022 (lib\VS2022 / build\VS2022).
rem
rem Требуется: Windows SDK 10.0.26100 (winget id Microsoft.WindowsSDK.10.0.26100)
rem и компонент "Desktop development with C++" в VS2026.
rem
rem Использование:  build_vs2026.cmd [Debug|Release|MapEditor|MapEditorD|Release_WithDebugInfo]

setlocal
set CONFIG=%~1
if "%CONFIG%"=="" set CONFIG=Debug

set MSBUILD="C:\Program Files\Microsoft Visual Studio\18\Community\MSBuild\Current\Bin\MSBuild.exe"

if not exist %MSBUILD% (
  echo [build_vs2026] Не найден MSBuild VS2026: %MSBUILD%
  echo [build_vs2026] Проверьте путь установки Visual Studio 2026.
  exit /b 1
)

echo [build_vs2026] Solution=ja2_VS2026.sln Configuration=%CONFIG% Platform=Win32 (toolset v145)
%MSBUILD% "%~dp0ja2_VS2026.sln" /p:Configuration=%CONFIG% /p:Platform=Win32 /m /v:minimal /nologo
exit /b %ERRORLEVEL%
