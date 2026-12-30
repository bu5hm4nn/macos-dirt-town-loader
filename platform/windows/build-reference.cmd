@echo off
setlocal
rem Windows uses the original loader's own project, not the Mac adapters.
rem Build only tracked files at the pinned revision, never install or launch.
set "repo=%~dp0..\.."
set "source=%~1"
if not defined source set "source=%repo%\..\veilednet-DirtTownModLoader"
set /p rev=<"%repo%\upstream\veilednet.rev"
set "head="
for /f %%i in ('git -C "%source%" rev-parse HEAD') do set "head=%%i"
if not "%head%"=="%rev%" (echo Wrong veilednet source revision & exit /b 1)
set "out=%repo%\build\windows-reference-%RANDOM%-%RANDOM%"
mkdir "%out%" || exit /b 1
set GIT_NO_REPLACE_OBJECTS=1
git -C "%source%" archive --format=tar --output="%out%\source.tar" "%rev%" || exit /b 1
pushd "%out%" || exit /b 1
tar -xf source.tar || goto fail
call tools\vsenv.bat || goto fail
call build.bat || goto fail
cl /nologo /std:c++20 /EHsc /W4 tests\catalog.cpp /Fe:build\catalog.exe || goto fail
build\catalog.exe || goto fail
echo Built reference: %CD%\build\v4\version.dll
popd
exit /b 0
:fail
popd
exit /b 1
