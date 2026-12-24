#include <Pch.hpp>
#include <SDK.hpp>
#include <Menu/Theme.hpp>
#include "UtilityTrajectory.hpp"
#include "GrenadeLineups.hpp"
#include <mutex>
#include <atomic>
#include <spdlog/sinks/rotating_file_sink.h>

namespace {
    struct Frame { uint64_t capturedMs=0;int type=0;TrajectoryPhysics::Result result; };
    std::mutex snapshotMutex;
    std::shared_ptr<const Frame> latest;
    std::string status="Enable trajectory to load the current map.";
    TrajectoryPhysics::Mesh mesh;
    std::string loadedMap;
    uint64_t lastLoad=0;
    enum class TrajectoryDrawReason { NotCalled, Disabled, MenuOpen, NoPrediction, StalePrediction,
        EmptyPath, NoCamera, StaleCamera, Transparent, NoProjectedSegments, Drawing };
    std::atomic<TrajectoryDrawReason> diagnosticTrajectoryDrawReason{TrajectoryDrawReason::NotCalled};
    std::atomic<uint64_t> diagnosticDrawCalls{0},diagnosticDrawnFrames{0};
    std::atomic<uint64_t> diagnosticFrameAge{0},diagnosticCameraAge{0};
    std::atomic<int> diagnosticSegments{0},diagnosticWidth{0},diagnosticHeight{0};
    std::atomic<float> diagnosticAlpha{0};
    std::shared_ptr<spdlog::logger> diagnosticLogger;
    bool diagnosticsStarted=false;
    uint64_t lastDiagnosticMs=0;
    std::string diagnosticError;
    std::filesystem::path ExecutablePath() {
        wchar_t exe[32768]{};
        const DWORD count=GetModuleFileNameW(nullptr,exe,32768);
        if(!count||count>=32768)throw std::runtime_error("Cannot resolve executable path");
        return std::filesystem::path(exe);
    }
    const char* DrawReason(TrajectoryDrawReason state) {
        switch(state) {
        case TrajectoryDrawReason::NotCalled:return "draw_not_called";
        case TrajectoryDrawReason::Disabled:return "disabled";
        case TrajectoryDrawReason::MenuOpen:return "menu_open";
        case TrajectoryDrawReason::NoPrediction:return "no_prediction";
        case TrajectoryDrawReason::StalePrediction:return "stale_prediction";
        case TrajectoryDrawReason::EmptyPath:return "empty_path";
        case TrajectoryDrawReason::NoCamera:return "no_camera";
        case TrajectoryDrawReason::StaleCamera:return "stale_camera";
        case TrajectoryDrawReason::Transparent:return "transparent_color";
        case TrajectoryDrawReason::NoProjectedSegments:return "no_projected_segments";
        case TrajectoryDrawReason::Drawing:return "drawing";
        }
        return "unknown";
    }
    void WriteDiagnostic(const UtilityTrajectory::Sample& sample,bool enabled,uint64_t began) noexcept {
        try {
            const uint64_t now=GetTickCount64();
            if(!diagnosticLogger||(lastDiagnosticMs&&now-lastDiagnosticMs<1000))return;
            lastDiagnosticMs=now;
            std::shared_ptr<const Frame> frame;std::string state;
            {std::lock_guard lock(snapshotMutex);frame=latest;state=status;}
            const auto& in=sample.input;
            const json event={
                {"event","sample"},{"tick_ms",now},{"enabled",enabled},{"status",state},
                {"capture_stage",sample.captureStage},{"capture_age_ms",sample.capturedMs?now-sample.capturedMs:0},
                {"process_ms",now-began},{"error",diagnosticError},{"map",sample.map},{"alive",sample.alive},
                {"grenade_def",in.type},{"raw_weapon_def",sample.weaponDefinition},{"health",sample.health},
                {"throwing",sample.throwing},{"valid",sample.valid},
                {"reads_attempted",sample.readsAttempted},{"reads_succeeded",sample.readsSucceeded},
                {"pin",sample.pinPulled},{"left_state",sample.leftButton},{"right_state",sample.rightButton},
                {"network_strength",sample.networkStrength},{"strength",in.strength},
                {"eye",{in.eye.x,in.eye.y,in.eye.z}},{"velocity",{in.velocity.x,in.velocity.y,in.velocity.z}},
                {"pitch",in.pitch},{"yaw",in.yaw},{"loaded_map",loadedMap},{"mesh_ready",mesh.Ready()},
                {"triangles",mesh.Count()},{"points",frame?frame->result.path.size():0},
                {"bounces",frame?frame->result.bounces.size():0},{"ended",frame&&frame->result.ended},
                {"render_reason",DrawReason(diagnosticTrajectoryDrawReason.load(std::memory_order_relaxed))},
                {"draw_calls",diagnosticDrawCalls.load(std::memory_order_relaxed)},
                {"drawn_frames",diagnosticDrawnFrames.load(std::memory_order_relaxed)},
                {"render_prediction_age_ms",diagnosticFrameAge.load(std::memory_order_relaxed)},
                {"camera_age_ms",diagnosticCameraAge.load(std::memory_order_relaxed)},
                {"projected_segments",diagnosticSegments.load(std::memory_order_relaxed)},
                {"viewport",{diagnosticWidth.load(std::memory_order_relaxed),diagnosticHeight.load(std::memory_order_relaxed)}},
                {"color_alpha",diagnosticAlpha.load(std::memory_order_relaxed)}};
            diagnosticLogger->info("{}",event.dump());
            diagnosticLogger->flush();
        } catch(...) {}
    }
    struct DiagnosticScope {
        const UtilityTrajectory::Sample& sample;bool enabled;uint64_t began=GetTickCount64();
        ~DiagnosticScope() {WriteDiagnostic(sample,enabled,began);}
    };
    void Publish(std::shared_ptr<const Frame> next,const std::string& text) {
        std::lock_guard lock(snapshotMutex); latest=std::move(next);status=text;
    }
    bool ValidMap(const std::string& map) {
        if(map.empty()||map.size()>=64)return false;
        return std::all_of(map.begin(),map.end(),[](unsigned char c){return std::isalnum(c)||c=='_';});
    }
    std::filesystem::path CollisionFile(const std::string& map) {
        return ExecutablePath().parent_path()/"collision"/(map+".dmcol");
    }
}
void UtilityTrajectory::StartDiagnostics()
{
}
void UtilityTrajectory::Process(const Sample& sample,bool enabled)
{
    StartDiagnostics();
    DiagnosticScope diagnostic{sample,enabled};
    diagnosticError.clear();
    if(!enabled) { if(mesh.Ready())mesh={};loadedMap.clear();lastLoad=0;Publish({},"Trajectory disabled.");return; }
    if(!sample.alive||!ValidMap(sample.map)) { Publish({},"Waiting for a live map.");return; }
    try {
        const uint64_t now=GetTickCount64();
        if(loadedMap!=sample.map||(!mesh.Ready()&&now-lastLoad>5000)) {
            mesh={};loadedMap=sample.map;lastLoad=now;
            Publish({},"Loading static collisions for "+sample.map+"...");
            const std::string collisionMap=TrajectoryPhysics::CollisionMapFor(sample.map);
            if(!mesh.Load(CollisionFile(collisionMap),collisionMap)) {
                Publish({},"Missing/invalid collision cache: "+sample.map);return;
            }
        }
        if(!mesh.Ready()) {Publish({},"Missing/invalid collision cache: "+sample.map);return;}
        if(!sample.throwing||!sample.valid) {Publish({},sample.valid?"Ready: "+sample.map+" (static map).":"Hold and prepare a grenade to preview.");return;}
        if(GetTickCount64()-sample.capturedMs>300) {Publish({},"Waiting for fresh grenade data.");return;}
        auto next=std::make_shared<Frame>();next->capturedMs=sample.capturedMs;next->type=sample.input.type;
        next->result=TrajectoryPhysics::Simulate(mesh,sample.input);
        Publish(next,next->result.path.empty()?"Invalid grenade data; prediction hidden.":"Predicting against "+sample.map+" (static map).");
    } catch(const std::exception& e) {
        diagnosticError=e.what();
        mesh={};Publish({},"Collision data unavailable; prediction hidden.");
        LOG_WARN("Utility trajectory: {}",e.what());
    }
}
std::string UtilityTrajectory::Status() { std::lock_guard lock(snapshotMutex);return status; }
void UtilityTrajectory::Draw(ImDrawList* list)
{
    diagnosticDrawCalls.fetch_add(1,std::memory_order_relaxed);
    diagnosticSegments.store(0,std::memory_order_relaxed);
    diagnosticFrameAge.store(0,std::memory_order_relaxed);
    diagnosticCameraAge.store(0,std::memory_order_relaxed);
    diagnosticWidth.store(static_cast<int>(ImGui::GetIO().DisplaySize.x),std::memory_order_relaxed);
    diagnosticHeight.store(static_cast<int>(ImGui::GetIO().DisplaySize.y),std::memory_order_relaxed);
    diagnosticAlpha.store(config.Misc.Trajectory.Color[3],std::memory_order_relaxed);
    auto reason=[](TrajectoryDrawReason value){diagnosticTrajectoryDrawReason.store(value,std::memory_order_relaxed);};
    if(!config.Misc.Trajectory.Enabled) {reason(TrajectoryDrawReason::Disabled);return;}
    if(Overlay::shouldRenderMenu) {reason(TrajectoryDrawReason::MenuOpen);return;}
    std::shared_ptr<const Frame> frame;{std::lock_guard lock(snapshotMutex);frame=latest;}
    if(!frame) {reason(TrajectoryDrawReason::NoPrediction);return;}
    const auto frameAge=GetTickCount64()-frame->capturedMs;diagnosticFrameAge.store(frameAge,std::memory_order_relaxed);
    if(frameAge>300) {reason(TrajectoryDrawReason::StalePrediction);return;}
    if(frame->result.path.size()<2) {reason(TrajectoryDrawReason::EmptyPath);return;}
    const auto sdkFrame=sdk.Latest();
    if(!sdkFrame) {reason(TrajectoryDrawReason::NoCamera);return;}
    const auto cameraAge=GetTickCount64()-sdkFrame->capturedMs;diagnosticCameraAge.store(cameraAge,std::memory_order_relaxed);
    if(cameraAge>300) {reason(TrajectoryDrawReason::StaleCamera);return;}
    const auto& view=sdkFrame->viewMatrix;
    auto project=[&](TrajectoryPhysics::Vec p,ImVec2& out) {
        Vector2 screen;
        if(!sdk.WorldToScreen({p.x,p.y,p.z},screen,view)||!std::isfinite(screen.x)||!std::isfinite(screen.y))return false;
        out={screen.x,screen.y};return true;
    };
    const auto& color=config.Misc.Trajectory.Color;
    const ImU32 tint=ImGui::ColorConvertFloat4ToU32({color[0],color[1],color[2],color[3]});
    auto drawPath=[&](const TrajectoryPhysics::Result& result,const std::string& name) {
        ImVec2 previous{};bool previousValid=false;int segments=0;
        for(const auto& point:result.path) {
            ImVec2 current{};const bool valid=project(point,current);
            if(valid&&previousValid) {++segments;list->AddLine(previous,current,IM_COL32(0,0,0,150),3.5f);list->AddLine(previous,current,tint,1.6f);}
            previous=current;previousValid=valid;
        }
        for(const auto& bounce:result.bounces) {
            ImVec2 p;if(project(bounce,p)) {list->AddCircleFilled(p,3.5f,IM_COL32(0,0,0,180),12);list->AddCircleFilled(p,2.4f,IM_COL32(255,255,255,230),12);}
        }
        if(!result.ended||result.path.empty())return segments;
        const auto end=result.path.back();
        const float radius=frame->type==45?144.f:(frame->type==46||frame->type==48)?120.f:frame->type==44?200.f:24.f;
        ImVec2 ring[40];bool visible=true;
        for(int i=0;i<40;++i) {const float a=i*6.2831853f/40.f;visible=project(end+TrajectoryPhysics::Vec{std::cos(a)*radius,std::sin(a)*radius,1},ring[i])&&visible;}
        if(visible) {list->AddPolyline(ring,40,IM_COL32(0,0,0,160),ImDrawFlags_Closed,3.5f);list->AddPolyline(ring,40,tint,ImDrawFlags_Closed,1.5f);}
        ImVec2 label;if(project(end+TrajectoryPhysics::Vec{0,0,8},label)) {
            const auto size=Theme::TitleFont()->CalcTextSizeA(12,FLT_MAX,0,name.c_str());
            Theme::TextOutlined(list,Theme::TitleFont(),12,{label.x-size.x*.5f,label.y-size.y},tint,name.c_str());
        }
        return segments;
    };
    const std::string name=GrenadeLineups::TypeName(frame->type);
    const int segments=drawPath(frame->result,name);
    diagnosticSegments.store(segments,std::memory_order_relaxed);
    reason(color[3]<=0?TrajectoryDrawReason::Transparent:segments?TrajectoryDrawReason::Drawing:TrajectoryDrawReason::NoProjectedSegments);
    if(segments)diagnosticDrawnFrames.fetch_add(1,std::memory_order_relaxed);
}
