@echo off
setlocal EnableExtensions
rem The directory and script retain the build_mingw name requested by the project.
rem Actual compiler is MSVC x64 because Windows C++/WinRT requires it.
set "ROOT=%~dp0.."
where cmake >nul 2>nul
if errorlevel 1 (
  echo CMake not found. Install Visual Studio C++ x64 tools and CMake. 1>&2
  exit /b 1
)
call "%ROOT%\build_main.bat"
if errorlevel 1 exit /b 1
cmake -S "%ROOT%" -B "%ROOT%\out\build\x64-release" -A x64 -DBUILD_TESTING=ON -DWEATHER_BUILD_MODULAR=OFF
if errorlevel 1 exit /b 1
cmake --build "%ROOT%\out\build\x64-release" --config Release
if errorlevel 1 exit /b 1
ctest --test-dir "%ROOT%\out\build\x64-release" -C Release --output-on-failure --no-tests=error
exit /b %errorlevel%
