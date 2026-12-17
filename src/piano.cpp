// SPDX-License-Identifier: AGPL-3.0-only
#include "bank.h"
#include "ayeditor.h"
#include "parameters.h"
#include "aystate_v2.h"
#include <algorithm>
#include <memory>
#include <cmath>
#include <vector>
#include <array>

namespace adagio {
namespace {
constexpr uint32_t Tag=0x50474441;
struct LR {
    float l{},r{};
    LR operator*(float v) const {return {l*v,r*v};}
    LR& operator+=(LR v){l+=v.l;r+=v.r;return *this;}
};
float cubic(float a,float b,float c,float d,float t) {
    const float h=.5f*(c-a),k=b-c;
    return b+t*(h+t*(-3*k-2*h-.5f*(d-b)+t*(2*k+h+.5f*(d-b))));
}
struct Reader {
    const Take* data{};
    double pos{},step{};
    float scale{};
    bool done()const{return !data || pos>=data->frames;}
    void read(LR& out,double mul=1.) {
        if(done())return;
        auto at=static_cast<uint32_t>(pos);float t=float(pos-at);
        auto p=data->pcm.data()+size_t(2)*at;
        out.l+=scale*cubic(p[0],p[2],p[4],p[6],t);
        out.r+=scale*cubic(p[1],p[3],p[5],p[7],t);
        pos+=step*mul;
    }
};
// Calibrate the actual stereo pairs, not a theoretical crossfade: two takes
// can have different partial phases and the same linear mix can hollow a note.
// Compute once on create's worker from the same head of each recorded strike.
struct Blend {
    float a{},b{},cross{},reference{};
    float gain(float mix) const noexcept {
        float l=1.f-mix;
        return std::clamp(std::sqrt(reference/std::max(1.e-12f,l*l*a+mix*mix*b+2*l*mix*cross)),.62f,1.60f);
    }
};
using Profile=std::array<Blend,Keys*2>;
const Profile& velocityProfile(const Bank& bank) {
    static const Profile profile=[&]{
        Profile result{};
        for(unsigned key=0;key<Keys;++key){
            double e[3]{},c[2]{};
            Reader r[3]{};
            for(unsigned i=0;i<3;++i){
                auto& t=bank[3*key+i];r[i]={&t,0,t.speed,t.gain};
            }
            // Exclude the first 18 ms, which vary naturally in hammer noise,
            // and stop at 125 ms so a slow-decaying layer can't dominate.
            for(unsigned t=0;t<4000;++t){
                LR y[3]{};
                for(unsigned i=0;i<3;++i)r[i].read(y[i]);
                if(t<576)continue;
                for(unsigned i=0;i<3;++i)e[i]+=double(y[i].l)*y[i].l+double(y[i].r)*y[i].r;
                for(unsigned i=0;i<2;++i)c[i]+=double(y[i].l)*y[i+1].l+double(y[i].r)*y[i+1].r;
            }
            const float ref=float(std::cbrt(e[0]*e[1]*e[2]));
            for(unsigned pair=0;pair<2;++pair)result[2*key+pair]={float(e[pair]),float(e[pair+1]),float(c[pair]),ref};
        }
        return result;
    }();
    return profile;
}
struct Voice {
    Reader low{},high{};
    uint32_t lane{},id{},key{};
    float envelope{},velocity{},drop{1},dropTarget{1};
    bool held{},sustained{},retired{};
    uint64_t age{};
    float startPitch{};
    double bend=1.,target=1.,multiplier=1.;
    uint32_t remaining{};
};
struct Hall {
    // Orthogonal feedback network. Only delay indices and damping memories
    // are touched on reset: valid lengths prevent stale data after a panic.
    struct Line {
        std::vector<float> z; size_t p{},valid{}; float damping{},gain{};
        float pop(float pole){
            float wet=valid==z.size()?z[p]:0.f;
            damping+=pole*(wet-damping);
            if(std::abs(damping)<1.e-19f)damping=0;
            return damping;
        }
        void push(float x){
            z[p]=x;
            if(++p==z.size())p=0;
            if(valid<z.size())++valid;
        }
    };
    Line lines[8];
    float pole;
    explicit Hall(unsigned rate) {
        constexpr float times[]={.0173f,.0231f,.0289f,.0347f,.0427f,.0503f,.0577f,.0691f};
        for(size_t i=0;i<8;i++){
            auto& d=lines[i];d.z.resize(unsigned(times[i]*rate)|1);
            d.gain=std::pow(.001f,times[i]/1.72f);
        }
        pole=1.f-std::exp(-14137.167f/rate);
    }
    void reset(){for(auto& d:lines){d.p=d.valid=0;d.damping=0;}}
    LR run(LR in){
        float w[8]={},mean=0;
        for(int i=0;i<8;++i){w[i]=lines[i].pop(pole);mean+=w[i];}
        mean*=.25f;
        for(int i=0;i<8;++i){
            auto& d=lines[i];
            // Exchange a little stereo energy into the opposite side.
            const float exciteL=.82f*in.l+.18f*in.r,exciteR=.82f*in.r+.18f*in.l;
            float excitation=(i&1?exciteL:exciteR)*(i&2?.38f:-.38f);
            d.push(excitation+(w[(i+3)%8]-mean)*d.gain);
        }
        return {(w[1]-w[2]+w[4]-w[6])*.52f,(w[0]-w[3]+w[5]-w[7])*.52f};
    }
};
struct Piano {
    const Bank& bank;
    const Profile& profiles;
    double rate,ratio;
    float values[Count]{},smooth[Count]{},slew{};
    uint64_t now{};
    std::array<Voice,80> voices{};
    std::array<Reader,16> noises{};
    uint32_t noiseNext{},pedalDownVariant{},pedalUpVariant{};
    bool down{};
    Hall hall;
    LR dark{},body{},residual{};
    float residueDrop{},darkPole{},bodyPole{},dampSlew{};
    explicit Piano(unsigned sr):bank(samples()),profiles(velocityProfile(bank)),rate(sr),ratio(32000./sr),hall(sr) {
        for(unsigned i=0;i<Count;++i)values[i]=knobs[i].initial;
        slew=float(1-std::exp(-1./(.008*rate)));
        darkPole=float(1-std::exp(-13194.69/rate));
        bodyPole=float(1-std::exp(-1884.96/rate));
        dampSlew=float(1-std::exp(-1./(.004*rate)));
        residueDrop=float(std::exp(-1./(.0018*rate)));
        reset();
    }
    void reset(){
        voices={};noises={};now=0;down=values[Sustain]>=.62f;
        noiseNext=pedalDownVariant=pedalUpVariant=0;
        hall.reset();residual={};body={};dark={};
        std::copy_n(values,Count,smooth);
    }
    Reader reader(unsigned index,float gain,double pitch=1.) const {
        auto& t=bank[index];return {&t,0,ratio*t.speed*pitch,t.gain*gain};
    }
    void mechanism(unsigned i,float level){
        noises[noiseNext++%noises.size()]=reader(i,level);
    }
    void damp(Voice& v,float seconds){
        v.held=v.sustained=false;
        v.dropTarget=float(std::exp(-6.907755/(seconds*rate)));
    }
    void damper(Voice& v){
        if(v.retired)return;
        if(v.key>=89){v.sustained=true;v.dropTarget=1.f;return;}
        if(down && (v.sustained || v.envelope>.14f)){
            v.sustained=true;v.dropTarget=1.f;return;
        }
        const float reg=1.f+.70f*float(std::max(0,59-int(v.key)))/38.f;
        const float half=std::clamp(values[Sustain]/.62f,0.f,.995f);
        const float tail=(.115f+1.51f*values[Length]*values[Length])*reg*(1.f+3.4f*half*half);
        damp(v,tail);
    }
    void release(Voice& v){
        v.held=false;
        damper(v);
    }
    void pedal(float end){
        if(values[Sustain]==end)return;
        values[Sustain]=end;
        bool next=down?end>.48f:end>=.62f;
        if(next!=down){
            down=next;
            unsigned sample=down?Pedal+(pedalDownVariant++&1):Pedal+2+(pedalUpVariant++&1);
            mechanism(sample,down?.22f:.24f);
        }
        // A partial movement also acts on strings already in their decay,
        // not only on notes which begin or end after the automation event.
        for(auto& v:voices)if(v.id && !v.held && v.key<89)damper(v);
    }
    void start(const AyEvent& e) {
        int key=int(std::lround(e.value));
        if(key<21 || key>108)return;
        Voice* slot=nullptr;
        float least=1e6f;
        for(auto& v:voices) {
            if(!v.id){if(!slot || least>0){slot=&v;least=0;}continue;}
            if((e.id==v.id && e.lane==v.lane) ||
               (v.key==unsigned(key) && !v.held && v.sustained)){
                damp(v,.18f);v.retired=true;
            }
            float cost=(v.held?10.f:0.f)+v.envelope*v.velocity/(1.f+(now-v.age)/float(rate));
            if(cost<least){least=cost;slot=&v;}
        }
        if(!slot)return;
        auto& v=*slot;
        if(v.id){
            LR tail{};v.low.read(tail,v.bend);v.high.read(tail,v.bend);
            residual+=tail*v.envelope;
        }
        v={};v.id=e.id;v.lane=e.lane;v.key=unsigned(key);
        v.held=true;v.startPitch=e.value;v.age=now;v.envelope=1;
        float response=std::pow(e.velocity,1.8f-1.10f*values[Touch]);
        v.velocity=response;
        float mix=std::clamp((response-.15f)*2.46f,0.f,2.f);
        unsigned lo=mix>=1.f?1:0;mix-=lo;
        float amp=response*profiles[2*(key-21)+lo].gain(mix);
        double pitch=std::exp2((e.value-key)/12.);
        unsigned idx=3*(key-21)+lo;
        if(mix<1)v.low=reader(idx,amp*(1-mix),pitch);
        if(mix>0)v.high=reader(idx+1,amp*mix,pitch);
    }
    void parameter(unsigned i,float val) {
        if(i==Sustain){pedal(val);return;}
        if(i>=Count || values[i]==val)return;
        values[i]=val;
        if(i==Length)
            for(auto& v:voices)if(v.id && !v.held && !v.sustained)damper(v);
    }
    void event(const AyEvent& e) {
        if(e.kind==AY_PARAMETER){
            parameter(ay_index_v2(knobs,Count,e.id),e.value);
        }else if(e.kind==AY_PANIC)reset();
        else if(e.kind==AY_ON)start(e);
        else if(e.kind==AY_GLIDE){
            // A slide is scoped to one held placement. Resample the same take;
            // it must not retrigger a hammer, release, or neighbouring key.
            for(auto& v:voices)if(v.held && v.id==e.id && v.lane==e.lane){
                v.target=std::exp2((e.value-v.startPitch)/12.);
                v.remaining=e.duration;
                v.multiplier=std::pow(v.target/v.bend,1./v.remaining);
            }
        }else if(e.kind==AY_OFF)for(auto& v:voices)
            if(v.held && v.id==e.id && v.lane==e.lane){
                const float hold=std::min(1.f,float((now-v.age)/(.38*rate)));
                const float action=(.055f+.23f*v.velocity)*(.55f+.45f*hold)*(down?.74f:1.f);
                mechanism(Release+v.key-21,action);
                release(v);
            }
    }
    LR tick() {
        for(unsigned i=0;i<Count;++i)smooth[i]+=(values[i]-smooth[i])*slew;
        LR signal=residual;residual=residual*residueDrop;
        if(std::abs(residual.l)+std::abs(residual.r)<1.e-18f)residual={};
        for(auto& v:voices)if(v.id) {
            LR y{};v.low.read(y,v.bend);v.high.read(y,v.bend);
            if(v.remaining)v.bend=--v.remaining?v.bend*v.multiplier:v.target;
            signal+=y*v.envelope;
            v.drop+=(v.dropTarget-v.drop)*dampSlew;
            v.envelope*=v.drop;
            if(v.envelope<1.e-5f || (v.low.done() && v.high.done()))v={};
        }
        // A broad low-register body bump and a gentle shelf, both applied
        // to the captured string component; the key/pedal transients keep
        // their own balance. No added oscillators or invented piano notes.
        dark.l+=darkPole*(signal.l-dark.l);
        dark.r+=darkPole*(signal.r-dark.r);
        body.l+=bodyPole*(dark.l-body.l);
        body.r+=bodyPole*(dark.r-body.r);
        if(std::abs(dark.l)+std::abs(dark.r)<1.e-18f)dark={};
        if(std::abs(body.l)+std::abs(body.r)<1.e-18f)body={};
        const float tone=.43f+1.04f*smooth[Tone];
        const float bark=.088f*(1.f-smooth[Tone]);
        signal=signal*tone;signal+=dark*(1.f-tone+bark);signal+=body*(-bark);
        LR wet=hall.run(signal);
        signal+=wet*(.75f*smooth[Space]);
        LR clicks{};
        for(auto& n:noises)n.read(clicks);
        signal+=clicks*smooth[Action];
        const float mid=.5f*(signal.l+signal.r);
        const float side=.67f*smooth[Width]*(signal.l-signal.r);
        const float gain=1.18f*smooth[Level];
        auto out=[](float x){return x/std::sqrt(1.f+x*x);};
        ++now;
        return {out((mid+side)*gain),out((mid-side)*gain)};
    }
};
void* create(uint32_t rate) try {
    if(rate<8000 || rate>192000)return nullptr;
    return new Piano(rate);
}catch(...){return nullptr;}
void destroy(void* raw){delete static_cast<Piano*>(raw);}
void reset(void* raw){if(raw)static_cast<Piano*>(raw)->reset();}
int32_t get(const void* raw,uint32_t id,float* dst){
    unsigned i=ay_index_v2(knobs,Count,id);
    if(!raw || !dst || i==Count)return AY_INVALID;
    *dst=static_cast<const Piano*>(raw)->values[i];return AY_OK;
}
int32_t set(void* raw,uint32_t id,float val) {
    unsigned i=ay_index_v2(knobs,Count,id);
    if(!raw || i==Count || !ay_value_v2(knobs+i,val))return AY_INVALID;
    auto& p=*static_cast<Piano*>(raw);
    // Control-thread patch construction before frame 0 must match load().
    // Timed AY_PARAMETER changes still use the real-time action and smoothing.
    if(!p.now){
        p.values[i]=p.smooth[i]=val;
        if(i==Sustain)p.down=val>=.62f;
    }else p.parameter(i,val);
    return AY_OK;
}
uint32_t save(const void* raw,uint8_t* out,uint32_t cap){
    return raw?ay_save_params_v2(Tag,knobs,Count,static_cast<const Piano*>(raw)->values,out,cap):0;
}
int32_t load(void* raw,const uint8_t* bytes,uint32_t n){
    if(!raw || ay_load_params_v2(Tag,knobs,Count,static_cast<Piano*>(raw)->values,bytes,n)!=AY_OK)return AY_INVALID;
    reset(raw);return AY_OK;
}
int32_t process(void* raw,const AyBlockV2* b) {
    if(!raw || !ay_validate_block_v2(ayaori_plugin_v2(AY_ABI_V2),b))return ay_silence_v2(b,AY_INVALID);
    auto& p=*static_cast<Piano*>(raw);unsigned at=0;
    for(uint32_t i=0;i<b->frames;++i){
        while(at<b->count && b->events[at].frame==i)p.event(b->events[at++]);
        auto s=p.tick();b->output[2*i]=s.l;b->output[2*i+1]=s.r;
    }
    return AY_OK;
}
}
}
extern "C" AY_V2_EXPORT const AyPluginV2* ayaori_plugin_v2(uint32_t abi) {
    using namespace adagio;
    static const AyPluginV2 piano={AY_ABI_V2,sizeof(AyPluginV2),AY_INSTRUMENT_V2,AY_MIDI_V2|AY_GLIDE_V2,
        0,2,Count,0,"org.ayaori.adagio","Adagio","Ayaori",ADAGIO_VERSION,knobs,
        create,destroy,reset,process,get,set,save,load,nullptr};
    return abi==AY_ABI_V2?&piano:nullptr;
}
extern "C" AY_V2_EXPORT const AyTelemetryV1* ayaori_telemetry_v1(uint32_t abi) {
    using namespace adagio;
    static const AyTelemetryV1 keys{AY_EDITOR_ABI_V1,sizeof(AyTelemetryV1),88,0,"org.ayaori.adagio",
        [](const void* instance,uint8_t* output,uint32_t capacity)->uint32_t{
            if(!instance||!output||capacity<88)return 0;
            const auto& piano=*static_cast<const Piano*>(instance);
            std::fill_n(output,88,0);
            for(const auto& voice:piano.voices)if(voice.held){
                int n=std::clamp(int(voice.key+12*std::log2(voice.bend)+.5),21,108)-21;
                output[n]=std::max(output[n],uint8_t(1+126*voice.velocity));
            }
            return 88;
        }};
    return abi==AY_EDITOR_ABI_V1?&keys:nullptr;
}
