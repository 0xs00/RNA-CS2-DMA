#pragma once
#include <Memory/Memory.h>

class DMA
{
private:

public:

	bool Init();

	static DMA& Get()
	{
		static DMA instance;
		return instance;
	}
};

inline DMA& dma = DMA::Get();

namespace Input
{
	inline bool RemoteDown(int vk)
	{
		static std::mutex keyboardMutex;
		std::lock_guard lock(keyboardMutex);
		return mem.GetKeyboard()->IsKeyDown(static_cast<uint32_t>(vk));
	}

	inline bool Down(int vk)
	{
		if (GetAsyncKeyState(vk) & 0x8000)
			return true;
		return ProcInfo::MainKeyboard && RemoteDown(vk);
	}

	inline bool Pressed(int vk)
	{
		static bool previous[256] = {};
		const bool down = Down(vk);
		const bool pressed = down && !previous[vk & 0xFF];
		previous[vk & 0xFF] = down;
		return pressed;
	}
}
