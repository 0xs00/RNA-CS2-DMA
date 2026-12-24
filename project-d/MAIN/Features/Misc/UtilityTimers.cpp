#include <Pch.hpp>
#include <SDK.hpp>
#include <Dma/ReadOnlyScatter.hpp>
#include "UtilityTimers.hpp"
#include "UtilityTimerCapture.hpp"
#include "UtilityTimerVisual.hpp"
#include <atomic>
#include <mutex>

namespace {
    std::mutex snapshotMutex;
    std::shared_ptr<const UtilityTimerCapture::Snapshot> latest;
    std::atomic<unsigned> enabled{0};
    std::once_flag started;
}
void UtilityTimers::Init()
{
    std::call_once(started,[] {
        std::thread([] {
            ScatterReads::ReadOnlyScatter read;
            SmokeVisibility::CaptureCache smokeCache;
            while (Globals::Running) {
                const uint64_t now=GetTickCount64();
                const auto camera=sdk.Latest();
                const unsigned flags=enabled.load(std::memory_order_relaxed)|(camera&&camera->visibilityWanted?8u:0u);
                const bool cameraReady = camera && camera->hasLocal && now-camera->capturedMs<300;
                std::shared_ptr<const SmokeVisibility::Snapshot> nextSmoke;
                bool captured = false;
                if (flags && cameraReady) {
                    auto next=std::make_shared<UtilityTimerCapture::Snapshot>();
                    *next=UtilityTimerCapture::Capture(
                        read,
                        Globals::ClientBase,(flags&9)!=0,(flags&2)!=0,now,(flags&4)!=0);
                    if((flags&8)&&next->smokeValid)nextSmoke=std::make_shared<SmokeVisibility::Snapshot>(
                        SmokeVisibility::Capture(read,Globals::ClientBase,next->globals,next->tick,next->smokeHead,next->smokeSources,now));
                    const bool wantSmoke = (flags & 1) != 0;
                    const bool wantFire = (flags & 2) != 0;
                    const bool wantRadius = (flags & 4) != 0;
                    const bool missingSmoke = wantSmoke && !next->smokeValid;
                    const bool missingFire = wantFire && !next->fireValid;
                    const bool missingRadius = wantRadius && !next->fireValid;
                    if (missingSmoke || missingFire || missingRadius) {
                        std::shared_ptr<const UtilityTimerCapture::Snapshot> prior;
                        { std::lock_guard lock(snapshotMutex); prior = latest; }
                        if (prior && now > prior->capturedMs && now - prior->capturedMs < 400) {
                            const float dt = (now - prior->capturedMs) / 1000.f;
                            size_t smokeCarry = 0;
                            bool anyFireCarry = false;
                            for (const auto& eff : prior->effects) {
                                if (eff.remaining <= dt)
                                    continue;
                                const auto decayed = UtilityTimerCapture::Effect{
                                    eff.kind, eff.position,
                                    std::max(0.05f, eff.remaining - dt),
                                    eff.duration };
                                if (missingSmoke && eff.kind == UtilityTimerCapture::Kind::Smoke) {
                                    next->effects.insert(next->effects.begin() + smokeCarry++, decayed);
                                } else if (missingFire && eff.kind == UtilityTimerCapture::Kind::Fire) {
                                    next->effects.push_back(decayed);
                                    anyFireCarry = true;
                                }
                            }
                            if (missingSmoke && smokeCarry) {
                                for (const auto& src : prior->smokeSources)
                                    next->smokeSources.push_back(src);
                            }
                            if (missingRadius && !prior->fireContours.empty()) {
                                for (const auto& contour : prior->fireContours)
                                    next->fireContours.push_back(contour);
                            }
                            (void)anyFireCarry;
                        }
                    }
                    {std::lock_guard lock(snapshotMutex);latest=std::move(next);}
                    captured = true;
                }
                if((flags&8)&&cameraReady)
                    nextSmoke=smokeCache.Update(std::move(nextSmoke),GetTickCount64());
                else smokeCache.Clear();
                if (captured)
                    SmokeVisibility::Publish(std::move(nextSmoke));
                else if (!flags) {
                    std::lock_guard lock(snapshotMutex);
                    latest = std::make_shared<UtilityTimerCapture::Snapshot>();
                    SmokeVisibility::Publish(nullptr);
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(33));
            }
        }).detach();
    });
}
void UtilityTimers::Draw(ImDrawList* list)
{
    const auto& settings=config.Misc.UtilityTimers;
    const unsigned flags=(settings.Smoke?1u:0u)|(settings.Molotov?2u:0u)|(settings.MolotovRadius?4u:0u);
    enabled.store(flags,std::memory_order_relaxed);
    if (!flags || !list) return;
    std::shared_ptr<const UtilityTimerCapture::Snapshot> frame;
    {std::lock_guard lock(snapshotMutex);frame=latest;}
    const auto camera=sdk.Latest();
    const uint64_t now=GetTickCount64();
    if (!frame || now-frame->capturedMs>800 || !camera || !camera->hasLocal || now-camera->capturedMs>400) return;
    const auto liveMatrix = sdk.LatestViewMatrix();
    const Matrix& vm = liveMatrix ? *liveMatrix : camera->viewMatrix;
    const auto viewport=ImGui::GetIO().DisplaySize;
    if(settings.MolotovRadius) for(const auto& outline:frame->fireContours) {
        UtilityTimerVisual::Radius(list,outline,vm,viewport.x,viewport.y);
    }
    for (const auto& effect:frame->effects) {
        const bool smoke=effect.kind==UtilityTimerCapture::Kind::Smoke;
        if (smoke ? !settings.Smoke : !settings.Molotov) continue;
        Vector2 screen;
        if (!sdk.WorldToScreen({effect.position.x,effect.position.y,effect.position.z+12.f},screen,vm) ||
            !std::isfinite(screen.x) || !std::isfinite(screen.y) || screen.x<0 || screen.x>viewport.x || screen.y<0 || screen.y>viewport.y) continue;
        UtilityTimerVisual::Badge(list,{screen.x,screen.y},smoke,effect.remaining/effect.duration);
    }
}
