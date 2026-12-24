#pragma once
#include <atomic>

#define GAME_NAME "cs2.exe"
#define CLIENT_DLL "client.dll"

#define DISABLE_TIMERS 1
#define USE_LOCALHOST 1

inline const Vector3 Screen = {
	static_cast<float>(GetSystemMetrics(SM_CXSCREEN)),
	static_cast<float>(GetSystemMetrics(SM_CYSCREEN)),
	0.f
};

inline const Vector3 ScreenCenter = {
	Screen.x / 2.f,
	Screen.y / 2.f,
	0.f
};

namespace Globals
{
	inline bool Running = false;
	inline uint64_t ClientBase = NULL;

	inline Matrix ViewMatrix;

	inline bool FuserMode = false;

	inline std::atomic<float> GameSensitivity{ 0.f };
	inline std::atomic<int> GameWidth{ 0 }, GameHeight{ 0 };

	inline std::atomic<bool> AimActive{ false }, TriggerActive{ false };
};

namespace ProcInfo
{
	inline bool DmaInitialized = NULL;
	inline bool KmboxInitialized = NULL;
	inline bool MainKeyboard = false;
};
