#include <SDK.hpp>

#include <Aimbot/Aimbot.hpp>
#include <Aimbot/Rcs.hpp>
#include <ESP/ESP.hpp>
#include <Misc/BombTimer.hpp>
#include <Misc/SpectatorList.hpp>
#include <Misc/GrenadeLineups.hpp>
#include <Misc/UtilityTimers.hpp>
#include <Misc/GrenadeEsp.hpp>
#include <Misc/Radar.hpp>

class Features
{
public:

	void InitAimbot()
	{
		thread([&]()
		{
			while (Globals::Running)
			{
				this_thread::sleep_for(chrono::milliseconds(4));

				aim.Update();
			}
		}).detach();
	}

	void InitTrigger()
	{
		thread([&]()
		{
			while (Globals::Running)
			{
				this_thread::sleep_for(chrono::milliseconds(1));
				aim.TriggerTick();
			}
		}).detach();
	}

	void InitRcs()
	{
		thread([&]()
		{
			while (Globals::Running)
			{
				this_thread::sleep_for(chrono::milliseconds(4));
				rcs.Tick();
			}
		}).detach();
	}

	static Features& Get()
	{
		static Features instance;
		return instance;
	}

	bool Init()
	{
		aim.Init();
		InitAimbot();
		InitTrigger();
		InitRcs();
		grenadeLineups.Init();
		UtilityTimers::Init();
		GrenadeEsp::Init();
		return true;
	}
};

inline Features& features = Features::Get();
