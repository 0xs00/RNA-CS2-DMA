#pragma once
#include <functional>

namespace Launcher
{
    void AttachLogSink();

    bool Prompt();

    bool WaitFor(const char* what, int seconds, const std::function<bool()>& find);

    void Rearm(const char* label);

    void SetProgress(float pct, const char* label);

    void Fail(const char* label);

    void Close();
}
