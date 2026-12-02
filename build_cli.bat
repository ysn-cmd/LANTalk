@echo off
REM LAN Sesli Sohbet - CLI (konsol) derleme
REM Gereksinim: MinGW-w64 (g++), PATH'te olmali

g++ -O2 -std=c++17 main_cli.cpp -o voicechat_cli.exe -lws2_32 -lole32

if %ERRORLEVEL% NEQ 0 (
    echo.
    echo Derleme basarisiz.
    exit /b 1
)
echo.
echo Derleme basarili: voicechat_cli.exe
