@echo off
setlocal
cd /d "%~dp0"

set "SRCS=src\main.c src\http.c src\router.c src\store.c src\ui.c src\util.c"

where gcc >nul 2>nul
if %errorlevel%==0 (
    echo [SnipC] Building with GCC...
    gcc -std=c11 -Wall -Wextra -Wpedantic -O2 -o snipc.exe %SRCS% -lws2_32
    goto :done
)

where clang >nul 2>nul
if %errorlevel%==0 (
    echo [SnipC] Building with Clang...
    clang -std=c11 -Wall -Wextra -Wpedantic -O2 -o snipc.exe %SRCS% -lws2_32
    goto :done
)

where cl >nul 2>nul
if %errorlevel%==0 (
    echo [SnipC] Building with MSVC cl...
    cl /nologo /W4 /O2 /Fe:snipc.exe %SRCS% ws2_32.lib
    goto :done
)

echo [SnipC] Error: No C compiler found on PATH.
echo Install MinGW-w64 (GCC), LLVM (Clang), or Visual Studio Build Tools (cl):
echo   winget install BrechtSanders.WinLibs.POSIX.UCRT
exit /b 1

:done
if %errorlevel%==0 (
    echo [SnipC] Build succeeded! Run: snipc.exe 8080
) else (
    echo [SnipC] Build failed.
    exit /b 1
)
