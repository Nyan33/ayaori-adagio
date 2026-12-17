// SPDX-License-Identifier: AGPL-3.0-only
#include "ayplug_v2.h"
#include <vector>
#include <algorithm>
#include <cmath>
#include <functional>
#include <iostream>
#include <fstream>
#include <filesystem>
#include <stdexcept>
#include <sstream>
#include <iomanip>
#include <array>
#include <chrono>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <dlfcn.h>
#endif
#define CHECK(expr) do{if(!(expr)) throw std::runtime_error(#expr);}while(false)

using Sound=std::vector<float>;
using Score=std::vector<AyEvent>;
AyEvent on(unsigned t,float pitch,float v=.72f,unsigned id=1) {return {t,AY_ON,0,id,0,pitch,v,0};}
AyEvent off(unsigned t,unsigned id=1) {return {t,AY_OFF,0,id,0,0,0,0};}
AyEvent set(unsigned t,unsigned id,float value){return {t,AY_PARAMETER,AY_GLOBAL,id,0,value,0,0};}
AyEvent panic(unsigned t){return {t,AY_PANIC,AY_GLOBAL,0,0,0,0,0};}
const AyPluginV2* api;
struct Piano {
    void* p;
    explicit Piano(unsigned rate=48000):p(api->create(rate)){CHECK(p);}
    ~Piano(){api->destroy(p);}
    void change(unsigned id,float val){CHECK(api->set(p,id,val)==AY_OK);}
    float read(unsigned id){float x=-1;CHECK(api->get(p,id,&x)==AY_OK);return x;}
    Sound play(Score events,unsigned length,unsigned block=256) {
        api->reset(p);
        Sound out(length*2,-10.f);
        std::stable_sort(events.begin(),events.end(),[](auto a,auto b){return a.frame<b.frame;});
        unsigned next=0;
        for(unsigned pos=0;pos<length;pos+=block){
            auto n=std::min(block,length-pos);
            std::array<AyEvent,AY_MAX_EVENTS> slice;
            unsigned used=0;
            while(next<events.size() && events[next].frame<pos+n){
                CHECK(used<AY_MAX_EVENTS);
                auto e=events[next++]; e.frame-=pos;slice[used++]=e;
            }
            AyBlockV2 b{sizeof(b),n,pos,nullptr,out.data()+pos*2,slice.data(),used,0};
            CHECK(api->process(p,&b)==AY_OK);
        }
        CHECK(next==events.size());
        for(float x:out)CHECK(std::isfinite(x) && std::abs(x)<1.001f);
        return out;
    }
};
double energy(const Sound& x,unsigned start=0,unsigned end=0){
    if(end==0)end=unsigned(x.size()/2); CHECK(end>start && end*2<=x.size());
    double sum=0;
    for(unsigned i=2*start;i<2*end;i++)sum+=x[i]*x[i];
    return std::sqrt(sum/(2*(end-start)));
}
double estimateA4(const Sound& x) {
    double best=0,tone=0;
    for(int freq=4300;freq<=4500;++freq){
        double re=0,im=0;
        for(int i=1200;i<24800;i+=4){
            double angle=6.28318530718*(freq*.1)*i/48000;
            re+=x[2*i]*std::cos(angle);im+=x[2*i]*std::sin(angle);
        }
        double power=re*re+im*im;
        if(power>best){best=power;tone=.1*freq;}
    }
    return tone;
}
void refinement(){
    Piano x;
    x.change(5104,0);x.change(5105,0);
    // Strict monotonic attack energy (18–125 ms) in the midrange,
    // bass and high-treble trouble spot at every MIDI velocity.
    for(int key:{33,45,57,60,81,96}){
        double last=0;
        for(int vel=1;vel<=127;++vel){
            auto phrase=x.play({on(0,float(key),vel/127.f)},6000);
            auto attack=energy(phrase,864,6000);
            CHECK(attack>last);last=attack;
        }
    }
    std::cout<<"Velocity: 762 calibrated attack levels, strictly increasing\n";
    // Establish the two notes at the same pressure, then move one pedal
    // without crossing the loud mechanical threshold.
    auto held=x.play({on(0,51),set(1800,5108,.45),off(5600)},34000);
    auto down=x.play({on(0,51),set(1800,5108,.45),off(5600),set(7800,5108,.1)},34000);
    auto up=x.play({on(0,51),set(1800,5108,.12),off(5600),set(7800,5108,.54)},34000);
    auto out=x.play({on(0,51),set(1800,5108,.12),off(5600)},34000);
    CHECK(std::equal(held.begin(),held.begin()+15600,down.begin()));
    CHECK(std::equal(up.begin(),up.begin()+15600,out.begin()));
    CHECK(energy(held,18000,28000)>energy(down,18000,28000)*2);
    CHECK(energy(up,18000,28000)>energy(out,18000,28000)*2);
    CHECK(x.play({on(0,51),set(1800,5108,.12),off(5600),set(7800,5108,.54)},34000,113)==up);
    // Re-articulating a sustained note must retire its old voice even when
    // the pedal is then moved. A half-pedal must not pull back that voice.
    auto two=x.play({set(0,5108,1),on(0,60,.75f),off(5000),on(8000,60,.65f,2),set(9500,5108,.53)},52000);
    auto referenced=x.play({set(0,5108,1),on(0,60,.75f),off(5000),on(8000,60,.65f,2)},52000);
    CHECK(two==referenced);
    x.change(5108,0); // clear the previous test's full-pedal setting
    auto wet=x.play({set(0,5105,.6f),on(0,62,.68),off(4800)},120000);
    x.change(5105,0);
    auto dry=x.play({on(0,62,.68),off(4800)},120000);
    CHECK(std::equal(wet.begin(),wet.begin()+1658,dry.begin()));
    Sound reflected;reflected.resize(wet.size());
    std::transform(wet.begin(),wet.end(),dry.begin(),reflected.begin(),std::minus<float>{});
    const auto direct=energy(dry,1000,4800);
    const auto room=energy(reflected,20400,50400);
    const auto roomEnd=energy(reflected,72000,120000);
    // Keep an audible but restrained early room, with no long plateau.
    std::cout<<"Tenths-of-a-second room: "<<20*std::log10(room/direct)
             <<" dB from direct strike; final tail "<<20*std::log10(roomEnd/direct)<<" dB\n";
    CHECK(room>direct*.007f && room<direct*.09f && roomEnd<room*.032);
    std::cout<<"Held-note half-pedal, retired-voice isolation and natural room delay OK\n";
}
void tests(){
    CHECK(!api->create(7999) && !api->create(192001));
    CHECK(api->parameter_count==8 && !api->bind && api->flags==(AY_MIDI_V2|AY_GLIDE_V2));
    Piano x;
    x.change(5105,0);
    int keys=0;
    for(int n=21;n<=108;++n){
        double prev=0;
        for(float vel:{.18f,.61f,.99f}){
            double y=energy(x.play({on(0,float(n),vel)},9600));
            CHECK(y>prev && y>.0001);prev=y;++keys;
        }
    }
    std::cout<<"Velocity: "<<keys<<" key/layer checks passed\n";
    CHECK(energy(x.play({on(0,20),on(1,109)},4800))==0);
    const auto a=x.play({on(0,69)},26000);
    double hz=estimateA4(a);
    std::cout<<"A4: "<<hz<<" Hz\n";
    CHECK(std::abs(hz-440)<1.3);
    AyEvent slide{4800,AY_GLIDE,0,1,4800,69,0,0};
    auto bent=x.play({on(0,57),slide},40000);
    auto flat=x.play({on(0,57)},40000);
    CHECK(bent!=flat && std::equal(flat.begin(),flat.begin()+9600,bent.begin()));
    CHECK(x.play({on(0,57),slide},40000,43)==bent);
    slide.id=2;CHECK(x.play({on(0,57),slide},40000)==flat);
    slide.id=1;slide.lane=1;CHECK(x.play({on(0,57),slide},40000)==flat);
    std::cout<<"Timed pitch slide, lane/ID isolation and block invariance OK\n";
    const auto dry=x.play({on(0,54),off(7200)},48000);
    const auto half=x.play({on(0,54),set(1800,5108,.45),off(7200)},48000);
    x.change(5108,0);
    const auto wet=x.play({on(0,54),set(1800,5108,1),off(7200),set(43200,5108,0)},96000);
    CHECK(energy(wet,30000,42000)>energy(half,30000,42000));
    CHECK(energy(half,30000,42000)>energy(dry,30000,42000)*3);
    CHECK(energy(wet,92000,96000)<.00001);
    const auto recapture=x.play({on(0,54),off(7200),set(7900,5108,1),set(40000,5108,0)},48000);
    CHECK(energy(recapture,30000,39000)>energy(dry,30000,39000)*10);
    x.change(5104,0);auto quiet=x.play({set(1200,5108,1),set(23000,5108,0)},72000);
    CHECK(energy(quiet)==0);
    x.change(5104,.85f);auto mechanics=x.play({set(1200,5108,1),set(23000,5108,0)},72000);
    CHECK(energy(mechanics,0,1200)==0 && energy(mechanics,1200,23000)>1.e-5 && energy(mechanics,24000,66000)>1.e-5);
    x.change(5105,.53f);
    auto events=Score{on(200,48),on(500,55,.8f,2),off(1700),set(2300,5101,.15),off(2700,2),set(3200,5101,.48f),panic(18088)};
    auto ref=x.play(events,36000);
    CHECK(energy(ref,0,200)==0 && energy(ref,10000,17000)>.0001 && energy(ref,18088,36000)==0);
    CHECK(x.play(events,36000,37)==ref);
    std::cout<<"Pedal, lift, repedal, half pedal, mechanical mute, panic, block invariance OK\n";
    auto size=api->save(x.p,nullptr,0);
    CHECK(size==76);
    std::vector<uint8_t> saved(size);
    CHECK(api->save(x.p,saved.data(),size-1)==0 && api->save(x.p,saved.data(),size)==size);
    x.change(5101,.91f);saved[0]^=1;
    CHECK(api->load(x.p,saved.data(),size)==AY_INVALID && x.read(5101)==.91f);
    saved[0]^=1;
    CHECK(api->load(x.p,saved.data(),size)==AY_OK && x.play(events,36000)==ref);
    CHECK(api->set(x.p,5107,NAN)==AY_INVALID && api->set(x.p,5107,1.1f)==AY_INVALID);
    std::array<float,128> out;out.fill(1);
    AyEvent bad[]={set(0,5101,.23f),set(1,5102,1.2f)};
    AyBlockV2 b{sizeof(b),64,0,nullptr,out.data(),bad,2,0};
    CHECK(api->process(x.p,&b)==AY_INVALID && x.read(5101)==.48f);
    CHECK(std::all_of(out.begin(),out.end(),[](float f){return !f;}));
    std::cout<<"State, rejected edits, invalid render silence OK\n";
    for(unsigned rate:{8000,44100,48000,88200,96000,192000}){
        Piano other(rate);
        Score many;
        for(unsigned i=0;i<130;++i)many.push_back(on(i*29,21+i%88,.82f,i+1));
        many.push_back(panic(rate-4));
        CHECK(energy(other.play(many,rate))>.001);
    }
    std::cout<<"Six sample rates, 130-note overload OK\n";
    refinement();
}
void score(const char* midi,const char* path) {
    std::ifstream in(midi);
    CHECK(in);
    Score events;
    unsigned t,id,length;float key,vel;char cmd;
    CHECK(in>>length);
    while(in>>cmd>>t>>id>>key>>vel){
        switch(cmd){
            case 'n':events.push_back(on(t,key,vel,id));break;
            case 'r':events.push_back(off(t,id));break;
            case 'p':events.push_back(set(t,id,key));break;
            default: CHECK(false);
        }
    }
    CHECK(in.eof() && events.size()>=2);
    Piano x;
    auto result=x.play(events,length);
    std::ofstream out(path,std::ios::binary);
    out.write(reinterpret_cast<const char*>(result.data()),std::streamsize(result.size()*sizeof(float)));
    CHECK(out);
    std::cout<<events.size()<<" events; "<<length<<" stereo frames; RMS "<<energy(result)<<'\n';
}
int main(int argc,char** argv) try {
    CHECK(argc==2 || argc==4);
#ifdef _WIN32
    auto handle=LoadLibraryW(std::filesystem::path(argv[1]).wstring().c_str()); CHECK(handle);
    auto entry=reinterpret_cast<AyEntryV2>(GetProcAddress(handle,"ayaori_plugin_v2"));
#else
    auto handle=dlopen(argv[1],RTLD_NOW|RTLD_LOCAL);
    if(!handle)throw std::runtime_error(dlerror());
    auto entry=reinterpret_cast<AyEntryV2>(dlsym(handle,"ayaori_plugin_v2"));
#endif
    CHECK(entry && !entry(0) && !entry(1) && !entry(3));
    api=entry(2);
    CHECK(api && std::string(api->id)=="org.ayaori.adagio");
    if(argc==4)score(argv[2],argv[3]);else tests();
    return 0;
} catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
