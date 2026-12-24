#include "Pch.hpp"
#include "DMA.hpp"

bool DMA::Init()
{
    if (!mem.Init(GAME_NAME))
    {
        LOG_ERROR("Failed to initialize DMA");
        return false;
    }

    Globals::ClientBase = mem.GetBaseDaddy(CLIENT_DLL);
    if (!Globals::ClientBase || Globals::ClientBase == NULL)
    {
        LOG_ERROR("Failed to get ClientBase");
        return false;
    }

    ProcInfo::MainKeyboard = mem.GetKeyboard()->InitKeyboard();
    if (ProcInfo::MainKeyboard)
        LOG_INFO("Gaming PC keyboard: OK");
    else
        LOG_WARN("Gaming PC keyboard not found, only this PC's keyboard will work");

    if (!mem.FixCr3())
    {
        LOG_ERROR("Failed to fix CR3");
		return false;
    }

    ProcInfo::DmaInitialized = true;
    return true;
}
