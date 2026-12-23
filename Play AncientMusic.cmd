@echo off
cd /d "%~dp0"
if not exist "build\temple_app.exe" (
    echo Build the project first using the instructions in README.md.
    pause
    exit /b 1
)
start "" "build\temple_app.exe" --studio
