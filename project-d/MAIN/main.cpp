#include <Pch.hpp>

#include <Features.hpp>
#include <Misc/WebRadar/WebRadar.h>
#include <Misc/UtilityTrajectory.hpp>
#include <Misc/UtilityTimers.hpp>
#include <Misc/GrenadeEsp.hpp>
#include <Misc/StatusIndicator.hpp>
#include <Aimbot/Aimbot.hpp>
#include <Kmbox/Serial.hpp>
#include <ConfigProfiles.hpp>
#include <Overlay.hpp>
#include <Launcher/Launcher.hpp>
#include <timeapi.h>
#pragma comment(lib, "winmm.lib")

int main()
{
    timeBeginPeriod(1);

    if (HWND console = GetConsoleWindow())
        ShowWindow(console, SW_HIDE);

    SetConsoleTitleA("RNA - Debug");
    spdlog::set_level(spdlog::level::trace);

    Launcher::AttachLogSink();

    cout << "RNA\n";

    if (!c_exception_handler::setup())
    {
        LOG_ERROR("Failed to setup Exception Handler");
        this_thread::sleep_for(chrono::seconds(5));
        return 1;
    }

    if (!config.Init())
    {
        LOG_ERROR("Failed to initialize Config");
        this_thread::sleep_for(chrono::seconds(5));
        return 1;
    }
    LOG_INFO("Config in use: {}", ConfigProfiles::StartupLoad(config));

    for (;;)
    {
        if (!Launcher::Prompt())
            return 0;
        bool deviceFailed = false;
        const bool found = Launcher::WaitFor(GAME_NAME, 60, [&]
        {
            if (!mem.Init(GAME_NAME))
            {
                deviceFailed = !Memory::DeviceReady();
                return deviceFailed;
            }
            return mem.GetBaseDaddy(CLIENT_DLL) != 0;
        });
        if (deviceFailed)
        {
            LOG_ERROR("DMA failed");
            Launcher::Fail("DMA failed");
            return 1;
        }
        if (found)
            break;
        LOG_WARN("{} not found in 60 s", GAME_NAME);
        Launcher::Rearm("cs2.exe not found (60s)");
    }

    Globals::FuserMode = true;
    config.Fuser.Enabled = true;
    config.SaveToFile("configs/config.json");

    auto fail = [](const char* step)
    {
        LOG_ERROR("{}", step);
        Launcher::Fail(step);
    };

    Launcher::SetProgress(0.10f, "Kmbox");
    if (config.Kmbox.Backend == 0)
    {
        if (config.Kmbox.ComPort > 0 && KmboxSerial.AutoBaud(config.Kmbox.ComPort) == 0)
            LOG_WARN("MAKCU not found on COM{}; connect it from Config > Device", config.Kmbox.ComPort);
    }
    else if (config.Kmbox.Enabled)
    {
        if (Kmbox.InitDevice(config.Kmbox.Ip, config.Kmbox.Port, config.Kmbox.Uuid) != 0)
        {
            fail("Kmbox failed");
            return 1;
        }
        ProcInfo::KmboxInitialized = true;
    }

    Launcher::SetProgress(0.25f, "DMA");
    if (!dma.Init())
    {
        fail("DMA failed");
        return 1;
    }

    Launcher::SetProgress(0.55f, "SDK");
    if (!sdk.Init())
    {
        fail("SDK failed");
        return 1;
    }

    Launcher::SetProgress(0.75f, "Features");
    if (!features.Init())
    {
        fail("Features failed");
        return 1;
    }

    Launcher::SetProgress(0.90f, "Overlay");
    if (!overlay.Create())
    {
        fail("Overlay failed");
        return 1;
    }

    Launcher::SetProgress(1.00f, "Ready");
    Launcher::Close();

    LOG_INFO("Initialization complete! Press INSERT to open the menu");

    while (overlay.shouldRun)
    {
        TIMER("Global render");

        WebRadar::Tick();
        if (!overlay.StartRender())
            break;

        ImDrawList* drawList = overlay.GetBackgroundDrawList();
        if (drawList)
        {
            if (overlay.HasOpaqueBackground())
            {
                const ImVec2 sz = ImGui::GetIO().DisplaySize;
                drawList->AddRectFilled(ImVec2(0.f, 0.f), sz, IM_COL32(0, 0, 0, 255));
            }

            esp.Update(drawList);

            const auto fovFrame = sdk.Latest();
            const auto& fovCfg = config.Aim.For(fovFrame ? fovFrame->localWeaponDef : 0);
            if (fovCfg.DrawFov && fovCfg.AimbotFov > 0.f)
            {
                const auto& c = config.Aim.AimbotFovColor;
                drawList->AddCircle(
                    ImVec2(ScreenCenter.x, ScreenCenter.y),
                    fovCfg.AimbotFov,
                    ImGui::ColorConvertFloat4ToU32(c),
                    64, 1.5f);
            }

            bombTimer.Update(drawList);
            StatusIndicators::Draw(drawList, Overlay::shouldRenderMenu);
            spectatorList.Update(drawList);
            grenadeLineups.Update(drawList);
            UtilityTrajectory::Draw(drawList);
            UtilityTimers::Draw(drawList);
            GrenadeEsp::Draw(drawList);
            radar.Update(drawList);
        }

        if (overlay.shouldRenderMenu)
        {
            overlay.RenderMenu();
        }

        overlay.EndRender();
    }

    Radar::Shutdown();
    WebRadar::Shutdown();
	overlay.Destroy();

    Globals::Running = false;
    ExitProcess(0);
    return 0;
}
