#pragma once
#include <Overlay/Overlay.hpp>
#include "Offsets.hpp"

#include <atomic>
#include <mutex>
#include <memory>
#include <condition_variable>
#include <chrono>
#include <array>
#include <vector>

#include "BoneMap.hpp"

struct PlayerData
{
	int index = -1;
	uint64_t pawn = 0;
	Vector3 velocity{};
	int team = 0;
	int health = 0;
	int armor = 0;
	int money = 0;
	bool helmet = false;
	bool defuser = false;
	float eyeYaw = 0.f;
	int weaponDef = 0;
	bool enemy = false;
	bool dormant = false;
	bool visible = false;
	bool spotted = false;
	bool hasBones = false;
	uint8_t visibleRegions = 0;
	bool visibleBones[kBoneSlots]{};
	bool visibilityChecked = false;
	std::string name;
	Vector3 origin{};
	Vector3 bones[kBoneSlots]{};
};

struct SpectatorData
{
	std::string name;
	int mode = 0;
};

struct BombState
{
	bool planted = false;
	bool ticking = false;
	bool defused = false;
	bool exploded = false;
	bool beingDefused = false;
	int site = -1;
	float timerLength = 0.f;
	float timeToExplode = 0.f;
	float defuseTimeLeft = 0.f;
	Vector3 position{};
};

struct FastBones
{
	struct Entry
	{
		int index = -1;
		Vector3 origin{};
		Vector3 bones[kBoneSlots]{};
	};
	uint64_t capturedMs = 0;
	std::vector<Entry> players;

	const Entry* Find(int index) const
	{
		for (const auto& e : players)
			if (e.index == index) return &e;
		return nullptr;
	}
};

namespace VisibilityCheck { struct Recheck; }

enum class GameMode : int { Unknown, Classic, Deathmatch, ArmsRace };

inline const char* GameModeName(GameMode mode)
{
	switch (mode)
	{
	case GameMode::Classic:    return "Casual / Competitive";
	case GameMode::Deathmatch: return "Deathmatch";
	case GameMode::ArmsRace:   return "Arms Race";
	default:                   return "Unknown mode";
	}
}

struct SdkFrame
{
	uint64_t capturedMs = 0;
	GameMode gameMode = GameMode::Unknown;
	bool teammatesAreEnemies = false;
	std::shared_ptr<const VisibilityCheck::Recheck> recheck;
	std::string mapName;
	bool visMapMissing = false;
	Matrix viewMatrix{};
	Vector3 localOrigin{};
	int localTeam = 0;
	float localYaw = 0.f;
	float localPitch = 0.f;
	uint64_t localPawn = 0;
	int localWeaponDef = 0;
	uint64_t localWeapon = 0;
	float curTime = 0.f;
	bool  localMoveOk = false;
	Vector3 localVelocity{};
	uint32_t localFlags = 0;
	bool  localFlashed = false;
	float localFlashShare = 0.f;
	bool  localScoped = false;
	bool  localAccuracyOk = false;
	float localPenalty = 0.f;
	float localTurning = 0.f;
	bool hasLocal = false;
	bool visibilityWanted = false;
	int localIndex = -1;
	std::vector<PlayerData> radarPlayers;
	std::vector<PlayerData> players;
	std::vector<int> deadPlayerIndices;
	std::vector<SpectatorData> spectators;
	BombState bomb;
};

class SDK
{
public:

	bool Init();

	static SDK& Get()
	{
		static SDK instance;
		return instance;
	}

	void InitUpdateSdk()
	{
		thread([&]()
		{
			VMMDLL_SCATTER_HANDLE handle = mem.CreateScatterHandle();
			if (!handle)
			{
				LOG_ERROR("Failed to create SDK scatter handle");
				return;
			}

			while (Globals::Running)
			{
				this_thread::sleep_for(chrono::milliseconds(1));
				UpdateFrame(handle);
			}

			mem.CloseScatterHandle(handle);
		}).detach();

		InitViewMatrixUpdate();
		InitBoneUpdate();
	}

	std::shared_ptr<const FastBones> LatestBones() const
	{
		return m_LatestBones.load();
	}

	static bool BoneNearBody(const Vector3& bone, const Vector3& origin)
	{
		const float dx = bone.x - origin.x, dy = bone.y - origin.y, dz = bone.z - origin.z;
		return dx * dx + dy * dy <= 64.f * 64.f && dz >= -24.f && dz <= 100.f;
	}

	static bool ApplyFastBones(const FastBones* fast, PlayerData& p, uint64_t now)
	{
		bool applied = false;
		const FastBones::Entry* e = fast && now - fast->capturedMs <= 100 ? fast->Find(p.index) : nullptr;
		if (e && !e->bones[(int)BoneID::Head].Zero())
		{
			const float dx = e->origin.x - p.origin.x, dy = e->origin.y - p.origin.y, dz = e->origin.z - p.origin.z;
			bool coherent = dx * dx + dy * dy + dz * dz <= 64.f * 64.f;
			for (int b = 0; b < kBoneSlots && coherent; ++b)
				if (!e->bones[b].Zero() && !BoneNearBody(e->bones[b], e->origin)) coherent = false;
			if (coherent)
			{
				p.origin = e->origin;
				for (int b = 0; b < kBoneSlots; ++b)
					if (!e->bones[b].Zero()) p.bones[b] = e->bones[b];
				applied = true;
			}
		}
		for (int b = 0; b < kBoneSlots; ++b)
			if (!p.bones[b].Zero() && !BoneNearBody(p.bones[b], p.origin)) p.bones[b] = Vector3{};
		return applied;
	}

	std::shared_ptr<const Matrix> LatestViewMatrix() const
	{
		return m_LatestViewMatrix.load();
	}

	uint64_t LatestViewMatrixMs() const { return m_LatestViewMatrixMs.load(); }
	static uint64_t SteadyMs()
	{
		return std::chrono::duration_cast<std::chrono::milliseconds>(
			std::chrono::steady_clock::now().time_since_epoch()).count();
	}

	std::shared_ptr<const SdkFrame> Latest()
	{
		std::lock_guard lock(m_Mutex);
		return m_Latest;
	}

	void PublishSnapshot(std::shared_ptr<const SdkFrame> frame)
	{
		{
			std::lock_guard lock(m_Mutex);
			m_Latest = std::move(frame);
		}
		m_FrameReady.notify_all();
	}

	std::shared_ptr<const SdkFrame> WaitForFrame(const std::shared_ptr<const SdkFrame>& previous,
		std::chrono::milliseconds timeout)
	{
		std::unique_lock lock(m_Mutex);
		m_FrameReady.wait_for(lock, timeout, [&] { return m_Latest != previous; });
		return m_Latest;
	}

	bool WorldToScreen(const Vector3& WorldPos, Vector2& ScreenPos, const Matrix& Matrix = Globals::ViewMatrix);

	std::string VisibilityStatus()
	{
		std::lock_guard lock(m_StatusMutex);
		return m_VisStatus;
	}

private:
	std::mutex m_StatusMutex;
	std::string m_VisStatus = "not started";
	void UpdateFrame(VMMDLL_SCATTER_HANDLE handle);
	void Publish(std::shared_ptr<SdkFrame> frame);
	void InitViewMatrixUpdate();
	void InitBoneUpdate();

	struct BoneTarget { int index; uint64_t boneArray; uint64_t scene; std::shared_ptr<const BoneMap> map; };
	std::atomic<std::shared_ptr<const std::vector<BoneTarget>>> m_BoneTargets{};
	std::atomic<std::shared_ptr<const FastBones>> m_LatestBones{};

	std::mutex m_Mutex;
	std::condition_variable m_FrameReady;
	std::shared_ptr<const SdkFrame> m_Latest = std::make_shared<SdkFrame>();

	std::atomic<std::shared_ptr<const Matrix>> m_LatestViewMatrix{};
	std::atomic<uint64_t> m_LatestViewMatrixMs{ 0 };

	uint64_t m_EntityList = 0;
	uint64_t m_Chunks[64]{};
	uint64_t m_LastListRefresh = 0;

	int m_LastState = -1;
	int m_LastCount = -1;
};

inline SDK& sdk = SDK::Get();
