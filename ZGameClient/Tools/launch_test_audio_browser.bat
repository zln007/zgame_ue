@echo off
setlocal
chcp 65001 >nul
cd /d "%~dp0.."

set "NODE_EXE=node"
where node >nul 2>nul
if errorlevel 1 (
    if exist "C:\Program Files\nodejs\node.exe" (
        set "NODE_EXE=C:\Program Files\nodejs\node.exe"
    ) else (
        echo [ERROR] Node.js not found. Please install Node.js or add it to PATH.
        pause
        exit /b 1
    )
)

"%NODE_EXE%" "%~dp0test_audio_browser.cjs" %*
if errorlevel 1 (
    echo.
    echo [ERROR] Tool exited with error code %errorlevel%.
    pause
    exit /b %errorlevel%
)
endlocal
