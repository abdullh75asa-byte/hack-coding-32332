#define IMGUI_DEFINE_MATH_OPERATORS
#include "cheat/Main/Cheat.hpp"
#include <thread>
#include <chrono>
#include <string>
#include <Windows.h>

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow)
{
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    HANDLE hSingle = CreateMutexA(nullptr, TRUE, "Global\\premium_menu_single_instance");
    if (GetLastError() == ERROR_ALREADY_EXISTS)
    {
        MessageBoxA(nullptr, "premium_menu zaten calisiyor.", "premium_menu", MB_OK | MB_ICONINFORMATION);
        return 0;
    }

    {
        char exePath[MAX_PATH] = {};
        if (GetModuleFileNameA(nullptr, exePath, MAX_PATH) > 0)
        {
            std::string dir(exePath);
            const size_t slash = dir.find_last_of("\\/");
            if (slash != std::string::npos) dir.resize(slash);
            if (!dir.empty()) SetCurrentDirectoryA(dir.c_str());
        }
    }

    HWND consoleWindow = GetConsoleWindow();
    if (consoleWindow != NULL) ShowWindow(consoleWindow, SW_HIDE);

    Cheat::CloseLog();

    std::thread cheatThread([&]() { Cheat::C_Start(); });
    cheatThread.detach();

    while (!g_Options.General.ShutDown)
        std::this_thread::sleep_for(std::chrono::milliseconds(100));

    std::this_thread::sleep_for(std::chrono::milliseconds(400));

    if (hSingle) { ReleaseMutex(hSingle); CloseHandle(hSingle); }
    return 0;
}