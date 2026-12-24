#include <Pch.hpp>
#include <SDK.hpp>
#include <Dma/ReadOnlyScatter.hpp>
#include "GrenadeEsp.hpp"
#include "GrenadeEspCapture.hpp"
#include "GrenadeEspVisual.hpp"
#include <atomic>
#include <deque>
#include <mutex>

namespace
{
    using GrenadeEspCapture::Vec;

    struct Item
    {
        int def = 0;
        int side = GrenadeEspVisual::Unknown;
        Vec position{};
        std::vector<Vec> trail;
    };
    struct Snapshot
    {
        uint64_t capturedMs = 0;
        std::vector<Item> items;
    };

    std::mutex snapshotMutex;
    std::shared_ptr<const Snapshot> latest;
    std::atomic<bool> enabled{ false };
    std::once_flag started;

    constexpr uint64_t kScanMs = 250;
    constexpr uint64_t kTrackMs = 16;
    constexpr uint64_t kTrailMs = 600;
    constexpr uint64_t kStillHideMs = 900;
    constexpr float kMaxJump = 1500.f;

    struct Tracked
    {
        GrenadeEspCapture::Projectile p;
        uint32_t thrower = 0xFFFFFFFF;
        int misses = 0;
        bool done = false;
        bool incendiary = false;
        uint64_t stillSince = 0;
        std::deque<std::pair<uint64_t, Vec>> trail;
    };

    float Dist(const Vec& a, const Vec& b)
    {
        const float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
        return std::sqrt(dx * dx + dy * dy + dz * dz);
    }

    int SideOf(uint32_t thrower, const std::vector<uint64_t>& entities, const SdkFrame& frame)
    {
        if (thrower == 0xFFFFFFFF || !thrower) return GrenadeEspVisual::Unknown;
        const size_t index = thrower & 0x7FFF;
        if (index >= entities.size() || !entities[index]) return GrenadeEspVisual::Unknown;
        const uint64_t pawn = entities[index];
        for (const auto& player : frame.radarPlayers)
        {
            if (player.pawn != pawn) continue;
            if (player.index == frame.localIndex) return GrenadeEspVisual::Self;
            return player.enemy ? GrenadeEspVisual::Enemy : GrenadeEspVisual::Team;
        }
        return GrenadeEspVisual::Unknown;
    }

    void Worker()
    {
        ScatterReads::ReadOnlyScatter read;
        GrenadeEspCapture::Scanner scanner;
        std::vector<Tracked> tracked;
        std::vector<uint64_t> entities;
        uint64_t nextScan = 0;
        while (Globals::Running)
        {
            const uint64_t now = GetTickCount64();
            const auto frame = sdk.Latest();
            const bool ready = frame && frame->hasLocal && now - frame->capturedMs < 300;
            if (!enabled.load(std::memory_order_relaxed) || !ready)
            {
                if (!tracked.empty() || latest)
                {
                    tracked.clear();
                    std::lock_guard lock(snapshotMutex);
                    latest.reset();
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
                continue;
            }

            if (now >= nextScan)
            {
                nextScan = now + kScanMs;
                auto scan = scanner.Scan(read, Globals::ClientBase);
                if (scan.ok)
                {
                    entities = std::move(scan.entities);
                    std::vector<Tracked> next;
                    for (const auto& p : scan.projectiles)
                    {
                        const auto it = std::find_if(tracked.begin(), tracked.end(), [&](const Tracked& t) {
                            return t.p.index == p.index && t.p.entity == p.entity;
                        });
                        if (it != tracked.end()) { it->p.scene = p.scene; next.push_back(std::move(*it)); }
                        else next.push_back(Tracked{ p });
                    }
                    tracked = std::move(next);
                }
            }

            std::vector<GrenadeEspCapture::Projectile> list;
            for (const auto& t : tracked) list.push_back(t.p);
            const auto samples = GrenadeEspCapture::Track(read, list);
            for (size_t i = 0; i < tracked.size(); ++i)
            {
                auto& t = tracked[i];
                const auto& s = samples[i];
                if (!s.ok) { ++t.misses; continue; }
                if (!t.trail.empty() && Dist(t.trail.back().second, s.position) > kMaxJump) { t.misses = 99; continue; }
                t.misses = 0;
                t.thrower = s.thrower;
                t.incendiary = s.incendiary;
                if (s.exploded || s.smoked) t.done = true;
                if (!t.trail.empty() && Dist(t.trail.back().second, s.position) < 0.5f)
                {
                    if (!t.stillSince) t.stillSince = now;
                    else if (now - t.stillSince > kStillHideMs) t.done = true;
                }
                else
                    t.stillSince = 0;
                t.trail.emplace_back(now, s.position);
                while (!t.trail.empty() && now - t.trail.front().first > kTrailMs) t.trail.pop_front();
            }
            std::erase_if(tracked, [](const Tracked& t) { return t.misses > 5; });

            auto next = std::make_shared<Snapshot>();
            next->capturedMs = now;
            for (const auto& t : tracked)
            {
                if (t.done || t.trail.empty()) continue;
                Item item;
                item.def = t.p.type == 46 && t.incendiary ? 48 : t.p.type;
                item.side = SideOf(t.thrower, entities, *frame);
                item.position = t.trail.back().second;
                for (const auto& [ms, pos] : t.trail) item.trail.push_back(pos);
                next->items.push_back(std::move(item));
            }
            {
                std::lock_guard lock(snapshotMutex);
                latest = std::move(next);
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(kTrackMs));
        }
    }
}

void GrenadeEsp::Init()
{
    std::call_once(started, [] { std::thread(Worker).detach(); });
}

void GrenadeEsp::Draw(ImDrawList* list)
{
    const bool on = config.Misc.UtilityTimers.GrenadeEsp;
    enabled.store(on, std::memory_order_relaxed);
    if (!on || !list) return;
    std::shared_ptr<const Snapshot> snap;
    {
        std::lock_guard lock(snapshotMutex);
        snap = latest;
    }
    const uint64_t now = GetTickCount64();
    if (!snap || snap->items.empty() || now - snap->capturedMs > 300) return;
    const auto liveMatrix = sdk.LatestViewMatrix();
    const auto camera = sdk.Latest();
    if (!liveMatrix && !camera) return;
    const Matrix& vm = liveMatrix ? *liveMatrix : camera->viewMatrix;
    auto project = [&](const Vec& p, ImVec2& out) {
        Vector2 s;
        if (!sdk.WorldToScreen({ p.x, p.y, p.z }, s, vm) || !std::isfinite(s.x) || !std::isfinite(s.y)) return false;
        out = ImVec2(s.x, s.y);
        return true;
    };
    for (const auto& item : snap->items)
    {
        std::vector<ImVec2> pts;
        pts.reserve(item.trail.size());
        for (const auto& p : item.trail)
        {
            ImVec2 s;
            if (project(p, s)) pts.push_back(s);
        }
        GrenadeEspVisual::Trail(list, pts.data(), static_cast<int>(pts.size()), item.side, Globals::FuserMode);
        ImVec2 at;
        if (project(item.position, at))
            GrenadeEspVisual::Item(list, at, item.def, item.side);
    }
}
