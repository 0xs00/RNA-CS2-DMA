#pragma once
#include "../Dma/ScatterRead.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

enum class BoneID : int
{
	Origin = 0,
	Pelvis = 1,
	Spine0 = 2,
	Spine1 = 3,
	Spine2 = 4,
	Neck = 6,
	Head = 7,
	LeftClavicle = 8,
	LeftShoulder = 9,
	LeftElbow = 10,
	LeftHand = 11,
	RightClavicle = 12,
	RightShoulder = 13,
	RightElbow = 14,
	RightHand = 15,
	LeftHip = 17,
	LeftKnee = 18,
	LeftFootHeel = 19,
	RightHip = 20,
	RightKnee = 21,
	RightFootHeel = 22,
	Chest = 23,
	LeftFootToesT = 74,
	RightFootToesT = 77,
	LeftFootToesCT = 81,
	RightFootToesCT = 86,
};

constexpr int kBoneSlots = 87;

constexpr int kMaxModelBones = 256;
struct BoneMap
{
	std::array<int16_t, kBoneSlots> slot{};
	struct Run { uint16_t first, count; };
	std::vector<Run> runs;
	bool byName = false;
};

namespace BoneMaps
{
	struct NamedBone { BoneID id; const char* name; };
	inline constexpr NamedBone kNamedBones[] = {
		{ BoneID::Pelvis, "pelvis" },         { BoneID::Spine0, "spine_0" },
		{ BoneID::Spine1, "spine_1" },        { BoneID::Spine2, "spine_2" },
		{ BoneID::Chest, "spine_3" },         { BoneID::Neck, "neck_0" },
		{ BoneID::Head, "head_0" },
		{ BoneID::LeftClavicle, "clavicle_L" },  { BoneID::LeftShoulder, "arm_upper_L" },
		{ BoneID::LeftElbow, "arm_lower_L" },    { BoneID::LeftHand, "hand_L" },
		{ BoneID::RightClavicle, "clavicle_R" }, { BoneID::RightShoulder, "arm_upper_R" },
		{ BoneID::RightElbow, "arm_lower_R" },   { BoneID::RightHand, "hand_R" },
		{ BoneID::LeftHip, "leg_upper_L" },      { BoneID::LeftKnee, "leg_lower_L" },
		{ BoneID::LeftFootHeel, "ankle_L" },
		{ BoneID::RightHip, "leg_upper_R" },     { BoneID::RightKnee, "leg_lower_R" },
		{ BoneID::RightFootHeel, "ankle_R" },
		{ BoneID::LeftFootToesT, "ball_L" },     { BoneID::RightFootToesT, "ball_R" },
		{ BoneID::LeftFootToesCT, "ball_L" },    { BoneID::RightFootToesCT, "ball_R" },
	};

	inline bool ValidPtr(uint64_t p) { return p > 0x10000 && p < 0x7FFFFFFFFFFF; }

	inline void BuildRuns(BoneMap& map)
	{
		std::vector<int> used;
		for (int16_t s : map.slot) if (s >= 0) used.push_back(s);
		std::sort(used.begin(), used.end());
		used.erase(std::unique(used.begin(), used.end()), used.end());
		map.runs.clear();
		for (int s : used)
		{
			if (!map.runs.empty() && s - (map.runs.back().first + map.runs.back().count) <= 4)
				map.runs.back().count = static_cast<uint16_t>(s - map.runs.back().first + 1);
			else
				map.runs.push_back({ static_cast<uint16_t>(s), 1 });
		}
	}

	inline const std::shared_ptr<const BoneMap>& Default()
	{
		static const std::shared_ptr<const BoneMap> map = [] {
			auto m = std::make_shared<BoneMap>();
			m->slot.fill(-1);
			for (const auto& b : kNamedBones) m->slot[static_cast<int>(b.id)] = static_cast<int16_t>(b.id);
			BuildRuns(*m);
			return m;
		}();
		return map;
	}

	inline std::shared_ptr<const BoneMap> FromNames(const std::unordered_map<std::string, int>& index)
	{
		if (!index.contains("pelvis") || !index.contains("head_0")) return nullptr;
		auto map = std::make_shared<BoneMap>();
		map->slot.fill(-1);
		for (const auto& b : kNamedBones)
			if (auto it = index.find(b.name); it != index.end() && it->second >= 0 && it->second < kMaxModelBones)
				map->slot[static_cast<int>(b.id)] = static_cast<int16_t>(it->second);
		map->byName = true;
		BuildRuns(*map);
		return map;
	}

	template<class Reader>
	std::shared_ptr<const BoneMap> ReadNames(Reader& read, uint64_t handle)
	{
		if (!ValidPtr(handle)) return nullptr;
		const uint64_t bases[2] = { handle, read.template Read<uint64_t>(handle) };
		for (uint64_t base : bases)
		{
			if (!ValidPtr(base)) continue;
			uint8_t blob[0x600]{};
			if (!read.Read(base, blob, sizeof(blob))) continue;
			int tried = 0;
			for (size_t off = 0; off + 16 <= sizeof(blob) && tried < 24; off += 8)
			{
				int32_t count = 0; uint64_t data = 0;
				std::memcpy(&count, blob + off, 4);
				std::memcpy(&data, blob + off + 8, 8);
				if (count < 16 || count > 512 || !ValidPtr(data)) continue;
				std::vector<uint64_t> names(static_cast<size_t>(count));
				if (!read.Read(data, names.data(), names.size() * 8)) continue;
				if (!ValidPtr(names[0])) continue;
				++tried;
				char first[24]{};
				if (!read.Read(names[0], first, sizeof(first) - 1)) continue;
				bool printable = first[0] != 0;
				for (char c : first) { if (!c) break; if (c < 0x20 || c > 0x7E) { printable = false; break; } }
				if (!printable) continue;

				std::vector<std::array<char, 32>> text(names.size());
				for (auto& t : text) t.fill(0);
				std::vector<ScatterReads::Request> reqs;
				reqs.reserve(names.size());
				for (size_t i = 0; i < names.size(); ++i)
					if (ValidPtr(names[i])) reqs.push_back({ names[i], text[i].data(), text[i].size() - 1 });
				if (reqs.size() < names.size() * 9 / 10) continue;
				read.Batch(reqs);
				std::unordered_map<std::string, int> index;
				for (size_t i = 0; i < names.size(); ++i)
				{
					text[i].back() = 0;
					if (text[i][0]) index.emplace(text[i].data(), static_cast<int>(i));
				}
				if (auto map = FromNames(index)) return map;
			}
		}
		return nullptr;
	}

	template<class V>
	bool PlausiblePose(const V* bones)
	{
		const auto dist = [&](BoneID a, BoneID b) {
			const V& p = bones[(int)a]; const V& q = bones[(int)b];
			if ((p.x == 0 && p.y == 0 && p.z == 0) || (q.x == 0 && q.y == 0 && q.z == 0)) return -1.f;
			const float dx = p.x - q.x, dy = p.y - q.y, dz = p.z - q.z;
			return std::sqrt(dx * dx + dy * dy + dz * dz);
		};
		const float torso = dist(BoneID::Head, BoneID::Pelvis);
		const float neck = dist(BoneID::Head, BoneID::Neck);
		const float hipL = dist(BoneID::LeftHip, BoneID::Pelvis), hipR = dist(BoneID::RightHip, BoneID::Pelvis);
		return torso > 10.f && torso < 60.f && neck >= 0.f && neck < 20.f &&
		       hipL >= 0.f && hipL < 25.f && hipR >= 0.f && hipR < 25.f;
	}

	template<class V>
	void CopyMapped(const BoneMap& map, const uint8_t* raw, size_t stride, V* bones)
	{
		for (int b = 0; b < kBoneSlots; ++b)
		{
			const int s = map.slot[b];
			if (s >= 0) std::memcpy(&bones[b], raw + s * stride, sizeof(float) * 3);
		}
	}
}
