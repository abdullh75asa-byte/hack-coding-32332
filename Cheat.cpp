// Cheat.cpp - overlay + menu + render loop
#define IMGUI_DEFINE_MATH_OPERATORS
#include "cheat/Main/Cheat.hpp"
#include "Utils/Render/Interface.hpp"
#include "Utils/Render/Overlay.hpp"
#include "cheat/Main/Features/playernames.hpp"
#include "cheat/Main/Features/player.hpp"
#include "cheat/Main/Features/silent.hpp"
#include "cheat/Main/Features/esp.hpp"
#include "cheat/Main/Features/radar.hpp"
#include "cheat/Main/Features/aim.hpp"
#include "cheat/Main/Features/triggerbot.hpp"
//#include "cheat/Main/Features/combat_feedback.hpp"
//#include "cheat/Main/Features/aim_warning.hpp"
#include "cheat/Main/config.hpp"
#include "cheat/Main/Options.hpp"

#include "menu_new/interface/menu_i.h"
#include "menu_new/interface/elements_manager.h"
#include "menu_new/interface/pages.h"
#include "menu_new/helpers/widgets.h"
#include "menu_new/helpers/notify.h"

#include "thirdparty/imgui/backends/imgui_impl_win32.h"
#include "thirdparty/imgui/backends/imgui_impl_dx11.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

#include <fstream>
#include <thread>
#include <chrono>

namespace Cheat { void RestoreSilent(); }

static std::ofstream g_CheatLog;

void CheatLog(const char* msg)
{
    if (!g_CheatLog.is_open())
        g_CheatLog.open("cheat_debug.log", std::ios::out | std::ios::trunc);
    if (g_CheatLog.is_open())
    {
        g_CheatLog << msg << std::endl;
        g_CheatLog.flush();
    }
}

bool STATUS = true;

namespace Cheat
{
    void CloseLog()
    {
        if (g_CheatLog.is_open()) g_CheatLog.close();
    }

    static bool g_CheatInitialized = false;
    static bool g_FeaturesStarted = false;
    static c_menu* g_Menu = nullptr;

    void C_Start()
    {
        CheatLog("C_Start() called");

        g_Options.Exploit.rocket_boost = false;
        g_Options.Exploit.jump = false;
        g_Options.Exploit.parachute = false;

        CheatLog("Waiting for FiveM...");

        int attempts = 0;
        bool notified = false;
        const int kMaxAttempts = 45;

        while (!C_Five.IsInitialized())
        {
            attempts++;

            if (attempts <= 3 || (attempts % 15) == 0)
            {
                char buf[96];
                snprintf(buf, sizeof(buf), "FiveM init attempt %d/%d", attempts, kMaxAttempts);
                CheatLog(buf);
            }

            C_Five.Initialize();

            if (C_Five.IsInitialized()) break;

            if (attempts == 15 && !notified)
            {
                notified = true;
                CheatLog("still waiting for FiveM - is the game running and are you in a server?");
            }

            if (attempts >= kMaxAttempts)
            {
                CheatLog("FiveM not found after 90s - aborting");
                MessageBoxA(nullptr,
                    "FiveM bulunamadi (90 saniye).\n\nAyrinti: cheat_debug.log",
                    "premium_menu", MB_OK | MB_ICONERROR);
                Cheat::CloseLog();
                return;
            }

            std::this_thread::sleep_for(std::chrono::seconds(2));
        }

        CheatLog("FiveM initialized!");

        CheatLog("Setting up overlay...");
        M_base::Overlay::Setup(C_Five.GetPid());
        M_base::Overlay::Initialize();
        CheatLog("Overlay initialized!");

        CheatLog("Starting feature threads...");

        std::thread([]() { Cheat::Silent::run(); }).detach();
        std::thread([]() { Cheat::Aim::run(); }).detach();
        std::thread([]() { Cheat::Triggerbot::run(); }).detach();
        //std::thread([]() { Cheat::CombatFeedback::HitlogLoop(); }).detach();
        //std::thread([]() { Cheat::AimWarning::AimWarningLoop(); }).detach();

        Cheat::PlayerNames::Initialize();
        Cheat::PlayerNames::StartUpdateThread();
        Cheat::Player::StartFeatureThreads();

        g_FeaturesStarted = true;
        CheatLog("All feature threads started!");

        if (M_base::Overlay::IsInitialized())
        {
            ImGui::CreateContext();
            ImGuiIO& io = ImGui::GetIO();
            io.IniFilename = NULL;
            io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;

            ImGui_ImplWin32_Init(M_base::Overlay::GetOverlayWindow());
            ImGui_ImplDX11_Init(M_base::Overlay::dxGetDevice(), M_base::Overlay::dxGetDeviceContext());

            g_Menu = create_menu();
            g_Menu->setup_data(M_base::Overlay::dxGetDevice());
            g_Menu->setup_imgui();

            MGR->esp_p = true;

            MGR->add_tab("Aim Assist", "aim");
            MGR->add_subtab("Aim Bot", pages::aimbot);
            MGR->add_subtab("Silent Aim", pages::silent);
            MGR->add_subtab("Trigger Bot", pages::trigger);

            MGR->add_tab("Visuals", "eye");
            MGR->add_subtab("Visuals", pages::visuals);
            MGR->add_subtab("Colors", pages::visuals_colors);
            MGR->add_subtab("Friends", pages::visuals_friends);

            MGR->add_tab("Player", "player");
            MGR->add_subtab("General", pages::player_general);
            MGR->add_subtab("Other", pages::player_freecam);
            MGR->add_subtab("Players", pages::player_players);

            MGR->add_tab("Vehicle", "car");
            MGR->add_subtab("Vehicle", pages::vehicle);
            MGR->add_subtab("Repair", pages::vehicle_repair);
            MGR->add_subtab("Vehicles", pages::vehicle_vehicles);

            MGR->add_tab("Weapon", "weapon");
            MGR->add_subtab("Modifiers", pages::weapon_modifiers);
            MGR->add_subtab("Weapon", pages::weapon_weapon);

            MGR->add_tab("Radar", "radar");
            MGR->add_subtab("Radar", pages::radar);
            MGR->add_subtab("Colors", pages::radar_colors);
            MGR->add_subtab("Around", pages::radar_around);

            MGR->add_tab("Settings", "settings");
            MGR->add_subtab("Settings", pages::settings);
            MGR->add_subtab("Config", pages::settings_config);

            M_base::Overlay::SetupWindowProcHook([](HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) -> LRESULT {
                return ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam);
                });

            M_base::Overlay::SetInteractive(true);

            g_CheatInitialized = true;
            CheatLog("Entering main render loop...");

            MSG Message;
            ZeroMemory(&Message, sizeof(Message));
            bool menuVisible = true;

            while (Message.message != WM_QUIT)
            {
                ImColor silentfovcolor(g_Options.Silent.SilentFovColor[0], g_Options.Silent.SilentFovColor[1], g_Options.Silent.SilentFovColor[2], g_Options.Silent.SilentFovColor[3]);
                ImColor aimfovcolor(g_Options.Aimbot.AimbotFovColor[0], g_Options.Aimbot.AimbotFovColor[1], g_Options.Aimbot.AimbotFovColor[2], g_Options.Aimbot.AimbotFovColor[3]);

                while (::PeekMessage(&Message, nullptr, 0U, 0U, PM_REMOVE))
                {
                    ::TranslateMessage(&Message);
                    ::DispatchMessage(&Message);
                    if (Message.message == WM_QUIT) break;
                }

                {
                    static bool menuKeyWasDown = false;
                    bool insDown = (GetAsyncKeyState(g_Options.General.MenuKey) & 0x8000) != 0;
                    bool delDown = (GetAsyncKeyState(VK_DELETE) & 0x8000) != 0;
                    bool anyDown = insDown || delDown;
                    if (anyDown && !menuKeyWasDown && (!g_Menu || g_Menu->splash_finished()))
                    {
                        menuVisible = !menuVisible;
                        CheatLog(menuVisible ? "Menu shown" : "Menu hidden");
                        M_base::Overlay::SetInteractive(menuVisible);
                    }
                    menuKeyWasDown = anyDown;
                }

                ImGui::GetIO().MouseDrawCursor = menuVisible;

                static bool streamon = false;
                if (g_Options.General.StreamProof != streamon)
                {
                    streamon = g_Options.General.StreamProof;
                    SetWindowDisplayAffinity(M_base::Overlay::GetOverlayWindow(), streamon ? WDA_EXCLUDEFROMCAPTURE : WDA_NONE);
                }

                M_base::Overlay::UpdateWindowPos();

                ImGui_ImplDX11_NewFrame();
                ImGui_ImplWin32_NewFrame();
                ImGui::NewFrame();

                C_Five.UpdateEntityList();

                if (!STATUS) exit(0);
                else
                {
                    static bool shouldDrawOverlay = true;
                    static auto lastFocusCheck = std::chrono::steady_clock::now();

                    if (g_Options.General.HideOnAltTab)
                    {
                        auto now = std::chrono::steady_clock::now();
                        if (std::chrono::duration_cast<std::chrono::milliseconds>(now - lastFocusCheck).count() > 100)
                        {
                            HWND foregroundWindow = GetForegroundWindow();
                            HWND fivemHwnd = M_base::Overlay::GetTargetWindow();
                            HWND overlayHwnd = M_base::Overlay::GetOverlayWindow();
                            shouldDrawOverlay = (foregroundWindow == fivemHwnd || foregroundWindow == overlayHwnd);
                            lastFocusCheck = now;
                        }
                    }
                    else shouldDrawOverlay = true;

                    if (menuVisible)
                    {
                        g_Menu->draw();
                        g_Menu->end();

                        if (MGR->close_requested)
                        {
                            CheatLog("Close requested via menu");
                            g_Options.General.ShutDown = true;
                            std::this_thread::sleep_for(std::chrono::milliseconds(1200));
                            PostQuitMessage(0);
                            break;
                        }
                    }

                    if (g_Menu) g_Menu->watermark();

                    notify::watch();
                    notify::draw();

                    if (!Cheat::IsReady() || C_Five.GetEntitiyList().empty())
                    {
                        char dbg[224];
                        snprintf(dbg, sizeof(dbg),
                            "HAZIR DEGIL | build=%d base=%llX replay=%llX world=%llX peds=%zu",
                            C_Five.buildNumber,
                            (unsigned long long)C_Five.GetModuleBase(),
                            (unsigned long long)C_Five.ReplayInterface,
                            (unsigned long long)C_Five.World,
                            (size_t)C_Five.GetEntitiyList().size());
                        ImGui::GetForegroundDrawList()->AddText(ImVec2(14, 14), IM_COL32(255, 90, 90, 255), dbg);
                    }

                    if (shouldDrawOverlay)
                    {
                        Cheat::ESP::run();
                        Cheat::ESP::DrawActiveFeatures();
                        Cheat::ESP::DrawDamageHitmarker();
                        Cheat::Radar::run();

                        // Cheat::CombatFeedback::DrawFloatingDamage();
                       // Cheat::CombatFeedback::DrawHitmarker();
                       // Cheat::AimWarning::DrawAimWarningHUD();

                        const ImVec2 dc = ImGui::GetIO().DisplaySize;

                        if (g_Options.Silent.drawFov && g_Options.Silent.enable)
                            ImGui::GetBackgroundDrawList()->AddCircle(ImVec2(dc.x / 2, dc.y / 2), (float)g_Options.Silent.fov, silentfovcolor, 500, 1.5f);

                        if (g_Options.Aimbot.drawFov && g_Options.Aimbot.enable)
                            ImGui::GetBackgroundDrawList()->AddCircle(ImVec2(dc.x / 2, dc.y / 2), (float)g_Options.Aimbot.fov, aimfovcolor, 500, 1.5f);

                        if (g_Options.Silent.enable && g_Options.Silent.showLockedBone && Cheat::Silent::HasCurrentTarget())
                        {
                            Vector3D targetPos = Cheat::Silent::GetCurrentTargetPos();
                            ImVec2 screenPos = C_Five.WorldToScreen(targetPos);
                            if (screenPos.x > 0 && screenPos.y > 0 && screenPos.x < dc.x && screenPos.y < dc.y)
                            {
                                ImColor whiteColor(1.0f, 1.0f, 1.0f, 1.0f);
                                ImGui::GetBackgroundDrawList()->AddCircleFilled(screenPos, 4.0f, ImColor(0, 0, 0, 160), 24);
                                ImGui::GetBackgroundDrawList()->AddCircleFilled(screenPos, 3.0f, whiteColor, 24);
                            }
                        }
                    }
                }

                ImGui::Render();
                M_base::Overlay::dxRefresh();
                ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
                M_base::Overlay::dxGetSwapChain()->Present(1, 0);

                if (g_Options.General.ShutDown) break;

                if (g_Options.General.ThreadDelay > 0.1f)
                    std::this_thread::sleep_for(std::chrono::duration<double, std::milli>(g_Options.General.ThreadDelay));
            }

            CheatLog("Exiting render loop");
            Cheat::RestoreSilent();
            Cheat::C_Stop();
        }
    }

    void C_Stop()
    {
        CheatLog("Stopping cheat...");

        ImGui_ImplDX11_Shutdown();
        ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext();

        M_base::Overlay::ShutDown();
        M_base::Overlay::dxShutDown();
        M_base::mem::DetachProcess();

        g_CheatInitialized = false;
        g_FeaturesStarted = false;

        CheatLog("Cheat stopped");
    }

    bool IsReady()
    {
        return g_CheatInitialized && C_Five.IsInitialized();
    }
}