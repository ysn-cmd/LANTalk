@echo off
REM LAN Sesli Sohbet - GUI derleme
REM Gereksinim: MinGW-w64 (g++), PATH'te olmali

g++ -O2 -std=c++17 -Iimgui main_gui.cpp ^
    imgui\imgui.cpp imgui\imgui_draw.cpp imgui\imgui_tables.cpp imgui\imgui_widgets.cpp ^
    imgui\imgui_impl_win32.cpp imgui\imgui_impl_dx11.cpp ^
    -o voicechat_gui.exe ^
    -lws2_32 -lole32 -ld3d11 -ldxgi -ld3dcompiler -lgdi32 -luser32 -ldwmapi

if %ERRORLEVEL% NEQ 0 (
    echo.
    echo Derleme basarisiz.
    exit /b 1
)
echo.
echo Derleme basarili: voicechat_gui.exe
