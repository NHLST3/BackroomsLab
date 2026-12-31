@echo off
rem ---------------------------------------------------------------------------
rem Fallback build script that only needs Visual Studio's C++ build tools
rem (no CMake required). The primary build path is CMakeLists.txt.
rem Usage: build_msvc.bat
rem ---------------------------------------------------------------------------
setlocal EnableExtensions
chcp 65001 >nul
set "ROOT=%~dp0"

set "VS="
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if defined BACKROOMS_VS_PATH set "VS=%BACKROOMS_VS_PATH%"
if not defined VS (
    if not exist "%VSWHERE%" (
        echo [error] vswhere.exe not found. Install Visual Studio with the C++ workload.
        exit /b 1
    )
    for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -prerelease -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VS=%%i"
)
if not defined VS (
    echo [error] Visual Studio C++ tools not found.
    exit /b 1
)
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 (
    echo [error] vcvars64.bat failed.
    exit /b 1
)

set "OUT=%ROOT%build_direct"
if not exist "%OUT%\obj\glfw" mkdir "%OUT%\obj\glfw"
if not exist "%OUT%\obj\app" mkdir "%OUT%\obj\app"
if not exist "%OUT%\shaders" mkdir "%OUT%\shaders"
copy /y "%ROOT%shaders\*" "%OUT%\shaders\" >nul

pushd "%ROOT%third_party\glfw\src"
cl /nologo /c /O2 /MD /W3 /D_GLFW_WIN32 /DUNICODE /D_UNICODE /DWINVER=0x0501 /D_CRT_SECURE_NO_WARNINGS ^
   /I "%ROOT%third_party\glfw\include" /I "%ROOT%third_party\glfw\src" ^
   /Fo"%OUT%\obj\glfw\\" ^
   context.c init.c input.c monitor.c platform.c vulkan.c window.c ^
   egl_context.c osmesa_context.c null_init.c null_monitor.c null_window.c null_joystick.c ^
   win32_time.c win32_thread.c win32_module.c win32_init.c win32_joystick.c win32_monitor.c ^
   win32_window.c wgl_context.c
if errorlevel 1 (
    popd
    echo [error] GLFW compilation failed.
    exit /b 1
)
popd

lib /nologo /OUT:"%OUT%\glfw3.lib" "%OUT%\obj\glfw\*.obj"
if errorlevel 1 (
    echo [error] failed to archive glfw3.lib.
    exit /b 1
)

pushd "%OUT%\obj\app"
cl /nologo /c /std:c++17 /EHsc /O2 /MD /utf-8 /W3 ^
   /DGLFW_INCLUDE_NONE /DNOMINMAX /DWIN32_LEAN_AND_MEAN /D_CRT_SECURE_NO_WARNINGS ^
   /I "%ROOT%src" /I "%ROOT%third_party\glm" /I "%ROOT%third_party\glad\include" /I "%ROOT%third_party\glfw\include" ^
   "%ROOT%src\main.cpp" "%ROOT%src\World.cpp" "%ROOT%src\Procedural.cpp" ^
   "%ROOT%src\Renderer.cpp" "%ROOT%src\Capture.cpp" "%ROOT%third_party\glad\src\glad.c"
if errorlevel 1 (
    popd
    echo [error] application compilation failed.
    exit /b 1
)
popd

cl /nologo /Fe:"%OUT%\BackroomsLab.exe" "%OUT%\obj\app\*.obj" "%OUT%\glfw3.lib" ^
   /link /SUBSYSTEM:CONSOLE opengl32.lib user32.lib gdi32.lib shell32.lib
if errorlevel 1 (
    echo [error] link failed.
    exit /b 1
)

echo.
echo [ok] built %OUT%\BackroomsLab.exe
exit /b 0
