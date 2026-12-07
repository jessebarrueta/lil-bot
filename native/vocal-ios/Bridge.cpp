#include "Bridge.h"
#include "VocalParameters.h"
#include "Score.h"
#include <memory>

namespace {
static_assert(vocal::Count==29 && vocal::Source==25 && vocal::NoteC==11);
vocal::Values readValues(const float *v) {
    vocal::Values values{};
    for(size_t i=0;i<values.size();i++) values[i]=vocal::sanitize(i,v[i]);
    return values;
}
vocal::Score score(const VPNote* notes,int count) {
    vocal::Score result;
    for(int i=0;i<count;i++) result.push_back({notes[i].start,notes[i].end,notes[i].pitch});
    return result;
}
struct Render {
    amp::VocalEngine engine;
    vocal::Roll roll;
    double rate, frame=0;
    bool isRoll;
    double glide;
};
}
int vpCount() { return vocal::Count; }
void vpDefaults(float *v) {
    auto d=vocal::defaults(); std::copy(d.begin(),d.end(),v);
}
int vpMatch(const float *v) { return vocal::matchingPreset(readValues(v)); }
unsigned vpMask(const float *v) { return vocal::noteMask(readValues(v)); }
void vpPreset(float *v,int p) {
    if(p<0 || p>=5) return;
    v[vocal::Source]=0;
    for(size_t i=0;i<vocal::soundParameters.size();i++)
        v[vocal::soundParameters[i]]=vocal::presets()[p].sound[i];
}
int vpValid(const VPNote *n,int count) {
    if(count<0 || count>2048) return 0;
    try { auto s=score(n,count); return vocal::validate(s); } catch(...) { return 0; }
}
void* vpCreate(double rate,const float *values,const VPNote* n,int count,double glideMs) {
    if(!(rate>=8000 && rate<=96000) || !vpValid(n,count)) return nullptr;
    try {
        auto r=std::make_unique<Render>();
        const auto v=readValues(values);
        r->isRoll=v[vocal::Source]==2;
        r->rate=rate;
        auto notes=score(n,count);
        if(!(glideMs>=0 && glideMs<=500)) return nullptr;
        if(glideMs>0) {
            vocal::validate(notes);
            for(size_t i=1;i<notes.size();++i) if(notes[i].start<notes[i-1].end) return nullptr;
        }
        r->glide=glideMs/1000;
        r->roll.replace(std::move(notes));
        auto& e=r->engine;
        e.prepare(rate);
        e.setParameters(vocal::engineValues(v),v[vocal::SynthMix]*.01f,v[vocal::OutputDb],
                        vocal::tuningHardness(v),v[vocal::SynthHold]*.001f);
        e.setStudio(int(v[vocal::Source]),v[vocal::Clarity]*.01,int(v[vocal::Anchor]),v[vocal::Window]*.001);
        e.reset();
        return r.release();
    } catch(...) { return nullptr; }
}
int vpDelay(void *ptr) { return static_cast<Render*>(ptr)->engine.latencySamples(); }
int vpProcess(void *ptr,float *left,float *right,int count) {
    auto& r=*static_cast<Render*>(ptr);
    double carrier[512],gate[512];
    for(int i=0;i<count;i+=512) {
        int size=std::min(512,count-i);
        float *channels[]={left+i,right?right+i:nullptr};
        // At 60 beats per minute, one score unit is one second.
        if(r.isRoll) r.roll.render(r.frame/r.rate,60,r.rate,carrier,gate,size,r.glide);
        r.engine.process(channels,right?2:1,size,false,r.isRoll?carrier:nullptr,r.isRoll?gate:nullptr);
        r.frame+=size;
    }
    const auto p=r.engine.pitchReading();
    if(p.targetNote>=0) return p.targetNote;
    return p.frequency>0 ? int(std::round(69+12*std::log2(p.frequency/440.))) : -1;
}
void vpFree(void *p) { delete static_cast<Render*>(p); }
