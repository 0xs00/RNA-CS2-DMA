#pragma once
#include <string>

namespace WebRadar
{
    constexpr unsigned short kPort = 22006;

    void Tick();
    void Shutdown();
    std::string Status();
    std::string Link();
}
