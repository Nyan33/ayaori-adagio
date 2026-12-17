// SPDX-License-Identifier: AGPL-3.0-only
#include "bank.h"
#include <bit>
#include <cmath>
#include <memory>
#include <span>
#include <stdexcept>
#include <array>
#include <algorithm>
#include <thread>
#include <atomic>
#include "aystate_v2.h"
#define STB_VORBIS_HEADER_ONLY
#include "../third_party/stb_vorbis.c"
#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
extern "C" IMAGE_DOS_HEADER __ImageBase;
#else
extern "C" const unsigned char adagio_bank_data[], adagio_bank_limit[];
#endif

namespace adagio {
using Bytes = std::span<const uint8_t>;
namespace {
Bytes embedded() {
#ifdef _WIN32
    HMODULE self=reinterpret_cast<HMODULE>(&__ImageBase);
    HRSRC res=FindResourceW(self,MAKEINTRESOURCEW(101),MAKEINTRESOURCEW(10));
    if(!res) return {};
    HGLOBAL data=LoadResource(self,res);
    if(!data) return {};
    auto bytes=static_cast<const uint8_t*>(LockResource(data));
    if(!bytes) return {};
    return {bytes,SizeofResource(self,res)};
#else
    return {adagio_bank_data,reinterpret_cast<uintptr_t>(adagio_bank_limit)
                             -reinterpret_cast<uintptr_t>(adagio_bank_data)};
#endif
}
void check(bool valid) {if(!valid) throw std::runtime_error("Adagio: invalid embedded take");}
void decode(Take& out,Bytes input) {
    using File=std::unique_ptr<stb_vorbis,decltype(&stb_vorbis_close)>;
    File f(stb_vorbis_open_memory(input.data(),int(input.size()),nullptr,nullptr),stb_vorbis_close);
    check(bool(f));
    auto info=stb_vorbis_get_info(f.get());
    check(info.sample_rate==32000 && info.channels==2);
    const uint32_t frames=stb_vorbis_stream_length_in_samples(f.get());
    check(frames>300 && frames<=32000*17);
    // One sentinel frame before and three after the take for cubic interpolation.
    out.pcm.resize(size_t(frames+4)*2);
    int got=stb_vorbis_get_samples_short_interleaved(f.get(),2,out.pcm.data()+2,int(frames*2));
    check(got>0 && uint32_t(got)==frames);
    out.frames=frames;
}
Bank unpack() {
    Bank ret{};
    auto all=embedded();
    auto u32=[&](){check(all.size()>=4);auto x=ay_get32_v2(all.data());all=all.subspan(4);return x;};
    check(u32()==0x31474441 && u32()==32000 && u32()==ret.size());
    std::array<Bytes,std::tuple_size_v<Bank>> packed{};
    for(size_t i=0;i<ret.size();++i) {
        auto n=u32();
        auto g=std::bit_cast<float>(u32()),c=std::bit_cast<float>(u32());
        check(n>=1000 && n<=500000 && n<=all.size() && g>0 && g<3 && std::abs(c)<=65);
        ret[i].gain=g/32768.f;
        ret[i].speed=std::exp2(-c/1200.f);
        packed[i]=all.first(n); all=all.subspan(n);
    }
    check(all.empty());
    // Bound startup concurrency. No decoder or loader runs in process/reset.
    std::atomic<size_t> next{0};
    std::atomic_bool failed{false};
    auto jobs=[&]() noexcept {
        try {
            for(size_t i=next.fetch_add(1);i<ret.size();i=next.fetch_add(1))
                decode(ret[i],packed[i]);
        } catch(...) {failed=true;}
    };
    {
        std::jthread a(jobs),b(jobs);
        jobs();
    }
    check(!failed);
    return ret;
}
}
const Bank& samples() {
    static const Bank shared=unpack();
    return shared;
}
}
