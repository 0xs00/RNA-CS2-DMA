#pragma once
#include "TrajectoryPhysics.hpp"
#include <cstdint>
#include <string>
struct ImDrawList;

namespace UtilityTrajectory
{
    struct Sample {
        uint64_t capturedMs=0;
        std::string map;
        TrajectoryPhysics::Input input;
        bool alive=false,throwing=false,valid=false;
        const char* captureStage="not_started";
        uint32_t readsAttempted=0,readsSucceeded=0,leftButton=0,rightButton=0;
        bool pinPulled=false;
        int health=0,weaponDefinition=0;
        float networkStrength=0;
    };
    void StartDiagnostics();
    void Process(const Sample& sample,bool enabled);
    void Draw(ImDrawList* list);
    std::string Status();
}
