#include <Pch.hpp>
#include <SDK.hpp>
#include <Dma/ReadOnlyScatter.hpp>
#include "Radar.hpp"
#include "RadarHud.hpp"
#include <atomic>
#include <condition_variable>

namespace
{
    class HudWorker
    {
        std::atomic<uint64_t> requestedAt{0}, client{0};
        std::mutex mutex;
        RadarHud::State state;
        RadarHud::Status status=RadarHud::Status::Waiting;
        std::jthread worker;
    public:
        HudWorker():worker([this](std::stop_token stop)
        {
            ScatterReads::ReadOnlyScatter scatter;
            auto read=[&](uint64_t at,void* out,size_t bytes) { return scatter.Read(at,out,bytes); };
            RadarHud::Reader reader(read);
            uint64_t panorama=0, nextModuleLookup=0;
            std::mutex sleepMutex;
            std::condition_variable_any wake;
            while (!stop.stop_requested())
            {
                const uint64_t now=GetTickCount64(), requested=requestedAt.load();
                int delay=100;
                if (requested && now>=requested && now-requested<200)
                {
                    RadarHud::State next;
                    auto nextStatus=RadarHud::Status::Invalid;
                    try
                    {
                        if (!panorama && now>=nextModuleLookup)
                        {
                            panorama=mem.GetBaseDaddy("panorama.dll");
                            nextModuleLookup=now+5000;
                        }
                        nextStatus=reader.Update(client.load(),panorama,now,next);
                    }
                    catch (const std::exception&) { next={}; }
                    {
                        std::lock_guard lock(mutex);
                        state=next; status=nextStatus;
                    }
                    delay=next.valid ? 16 : 200;
                }
                std::unique_lock lock(sleepMutex);
                wake.wait_for(lock,stop,std::chrono::milliseconds(delay),[]{return false;});
            }
        }) {}
        RadarHud::State Sample(bool enabled)
        {
            client.store(Globals::ClientBase);
            requestedAt.store(enabled ? GetTickCount64() : 0);
            std::lock_guard lock(mutex);
            return state;
        }
        const char* Status()
        {
            std::lock_guard lock(mutex);
            return RadarHud::StatusText(status);
        }
        void Shutdown()
        {
            requestedAt.store(0);
            worker.request_stop();
            if (worker.joinable()) worker.join();
        }
    };
    HudWorker& Source() { static HudWorker source; return source; }
}

const char* Radar::Status() { return Source().Status(); }
void Radar::Shutdown() { Source().Shutdown(); }

void Radar::Update(ImDrawList* dl)
{
    const auto& cfg=config.Misc.Radar;
    const auto hud=Source().Sample(cfg.Enabled);
    if (!cfg.Enabled || !dl) return;
    const auto frame=sdk.Latest();
    const auto now=GetTickCount64();
    if (!frame || !frame->hasLocal || !RadarHud::Fresh(hud,now) ||
        now<frame->capturedMs || now-frame->capturedMs>200) return;
    const auto display=ImGui::GetIO().DisplaySize;
    if (display.x<=0 || display.y<=0) return;
    const RadarHud::Point viewport{display.x,display.y};

    dl->PushClipRect({0,0},display,true);
    for (const auto& p:frame->radarPlayers)
    {
        if (p.index==frame->localIndex || (p.team!=2 && p.team!=3)) continue;
        if (!cfg.ShowTeam && !p.enemy) continue;
        if (!cfg.ShowDead && (p.health<=0 || p.dormant)) continue;
        RadarHud::Point screen;
        if (!RadarHud::Project(hud,{p.origin.x,p.origin.y},viewport,screen)) continue;
        const auto color=p.team==3 ? IM_COL32(96,169,255,255) : IM_COL32(236,170,64,255);
        const float radius=std::clamp(display.y/1080.f*2.6f,1.8f,7.8f);
        const ImVec2 at{screen.x,screen.y};
        dl->AddCircleFilled(at,radius+0.8f,IM_COL32(0,0,0,180),12);
        dl->AddCircleFilled(at,radius,p.dormant ? (color&0x00FFFFFF)|0x80000000 : color,12);
        if (p.enemy && p.visible && !p.dormant)
            dl->AddCircle(at,radius+1.6f,IM_COL32(255,255,255,230),12,1.2f);
    }
    dl->PopClipRect();
}
