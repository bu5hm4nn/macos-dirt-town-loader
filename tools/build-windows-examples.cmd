@echo off
setlocal
rem Run in an x64 Visual Studio Developer Command Prompt. Builds only; never installs.
pushd "%~dp0.." || exit /b 1
where cl >nul 2>nul || (echo Run in an x64 Visual Studio Developer Command Prompt. & popd & exit /b 1)
if /I not "%VSCMD_ARG_TGT_ARCH%"=="x64" (echo Select the x64 target. & popd & exit /b 1)
call :build veilednet upstream || goto fail
call :build community upstream\community || goto fail
popd
exit /b 0
:build
for %%M in (machine_info route_preview) do (
    if not exist "build\windows-x64\%1\mods\%%M" mkdir "build\windows-x64\%1\mods\%%M" || exit /b 1
    copy /Y "examples\%%M\mod.toml" "build\windows-x64\%1\mods\%%M\mod.toml" >nul || exit /b 1
)
call :compile %1 %2 machine_info machine_info || exit /b 1
call :compile %1 %2 route_preview preview || exit /b 1
for %%F in (network.txt endpoints.txt LICENSE) do copy /Y "examples\route_preview\%%F" "build\windows-x64\%1\mods\route_preview\%%F" >nul || exit /b 1
exit /b 0
:compile
cl /nologo /std:c++17 /EHsc /O2 /W4 /LD /I"%2" /Fo"build\windows-x64\%1\%3.obj" /Fe"build\windows-x64\%1\mods\%3\%3.dll" "examples\%3\%4.cpp" || exit /b 1
exit /b 0
:fail
popd
exit /b 1
