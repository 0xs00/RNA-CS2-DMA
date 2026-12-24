#pragma once
#include <cstdint>
#include <cstring>
#include <limits>
#include <span>
#include <vector>

namespace ScatterReads {
    struct Request {
        uint64_t address;
        void* buffer;
        size_t size;
        bool success=false;
    };
    template<class Backend> class Reader {
        Backend backend;
    public:
        Reader()=default;
        Reader(const Reader&)=delete;
        Reader& operator=(const Reader&)=delete;
        void Batch(std::span<Request> requests) {
            if(requests.empty())return;
            std::vector<typename Backend::Count> counts(requests.size(),0);
            for(size_t i=0;i<requests.size();++i) {
                auto& r=requests[i];r.success=false;
                if(!r.buffer || !r.size || r.size>std::numeric_limits<typename Backend::Count>::max())continue;
                std::memset(r.buffer,0,r.size);
                r.success=backend.Prepare(r.address,r.buffer,static_cast<typename Backend::Count>(r.size),&counts[i]);
            }
            const bool executed=backend.Finish();
            if(!executed)backend.Reset();
            for(size_t i=0;i<requests.size();++i) {
                auto& r=requests[i];
                r.success=r.success && executed && counts[i]==r.size;
                if(!r.success && r.buffer && r.size && r.size<=std::numeric_limits<typename Backend::Count>::max())std::memset(r.buffer,0,r.size);
            }
        }
        bool Read(uint64_t address,void* buffer,size_t bytes) {
            Request r{address,buffer,bytes};Batch({&r,1});return r.success;
        }
        bool operator()(uint64_t address,void* buffer,size_t bytes) {return Read(address,buffer,bytes);}
        template<class T> T Read(uint64_t address) {T value{};Read(address,&value,sizeof(value));return value;}
    };
}
