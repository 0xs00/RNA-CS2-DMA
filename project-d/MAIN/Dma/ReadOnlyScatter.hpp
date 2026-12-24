#pragma once
#include <Memory/Memory.h>
#include "ScatterRead.hpp"

namespace ScatterReads {
    class DmaBackend {
        VMMDLL_SCATTER_HANDLE handle=nullptr;
    public:
        using Count=DWORD;
        DmaBackend()=default;
        DmaBackend(const DmaBackend&)=delete;
        DmaBackend& operator=(const DmaBackend&)=delete;
        ~DmaBackend() {Reset();}
        bool Prepare(uint64_t address,void* buffer,DWORD bytes,DWORD* completed) {
            if(!handle)handle=mem.CreateScatterHandle();
            return handle && VMMDLL_Scatter_PrepareEx(handle,address,bytes,static_cast<PBYTE>(buffer),completed);
        }
        bool Finish() {return handle && mem.ExecuteReadScatter(handle);}
        void Reset() {if(handle)mem.CloseScatterHandle(handle);handle=nullptr;}
    };
    using ReadOnlyScatter=Reader<DmaBackend>;
}
