#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <mutex>
#include <vector>

namespace vocal {
struct Note { double start, end; int pitch; }; // Project quarter notes from PPQ zero.
using Score = std::vector<Note>;
inline bool validate(Score& notes) {
    if(notes.size()>2048) return false;
    for(const auto& n:notes)
        if(n.pitch<36 || n.pitch>84 || !(n.start>=0 && n.end<=65536 && n.end-n.start>=.001)) return false;
    std::stable_sort(notes.begin(),notes.end(),[](auto a,auto b){return a.start<b.start;});
    std::array<double,85> ends{};
    for(auto n:notes) {
        if(ends[n.pitch]>n.start || std::count_if(ends.begin(),ends.end(),[&](double t){return t>n.start;})>=8) return false;
        ends[n.pitch]=n.end;
    }
    return true;
}

// Triple buffer. The audio thread exchanges indices and only reads its own
// vector. Allocation, locking and reclamation stay with the state/UI writers.
class Roll {
    std::array<Score,3> buffers;
    int front=0, back=1;
    std::atomic<int> middle{2};
    std::mutex writers;
    Score latest;
    std::array<double,85> phase{};
public:
    std::atomic<unsigned> revision{0};
    bool replace(Score notes) {
        if(!validate(notes)) return false;
        std::lock_guard<std::mutex> lock(writers);
        latest=notes;
        buffers[back]=std::move(notes);
        back=middle.exchange(back|4)&3;
        ++revision;
        return true;
    }
    Score snapshot() { std::lock_guard<std::mutex> lock(writers); return latest; }
    void reset() noexcept { phase.fill(0); }
    void render(double beat, double bpm, double rate, double* carrier, double* gate, int size, double glideSeconds=0) noexcept {
        if(middle.load()&4) front=middle.exchange(front)&3;
        std::fill_n(carrier,size,0.); std::fill_n(gate,size,0.);
        const double delta=bpm/(60*rate);
        const auto& score=buffers[front];
        for(size_t index=0;index<score.size();++index) {
            const auto& n=score[index];
            const bool joinedBefore=glideSeconds>0 && index>0 && std::abs(score[index-1].end-n.start)<1e-8;
            const bool joinedAfter=glideSeconds>0 && index+1<score.size() && std::abs(n.end-score[index+1].start)<1e-8;
            const double ramp=std::min(n.end-n.start,glideSeconds*bpm/60);
            if(n.start>=beat+size*delta) break;
            if(n.end<=beat) continue;
            const auto sample=[&](double t){return static_cast<int>(std::clamp(std::ceil((t-beat)/delta-1e-6),0.,double(size)));};
            const int begin=sample(n.start), end=sample(n.end);
            const double baseStep=440*std::exp2((n.pitch-69)/12.)/rate;
            auto& t=phase[glideSeconds>0 ? 0 : n.pitch];
            if(!joinedBefore && n.start>=beat-delta*.5) t=0;
            for(int i=begin;i<end;i++) {
                const double at=beat+i*delta;
                double step=baseStep;
                if(joinedAfter && ramp>0 && at>n.end-ramp) {
                    const double fraction=1-(n.end-at)/ramp;
                    step*=std::exp2((score[index+1].pitch-n.pitch)*fraction/12.);
                }
                const double env=std::clamp(std::min(joinedBefore?1.:(at-n.start)*60/(bpm*.006),joinedAfter?1.:(n.end-at)*60/(bpm*.01)),0.,1.);
                double saw=2*t-1;
                if(t<step) { const double a=1-t/step; saw+=a*a; }
                if(t>1-step) { const double a=1+(t-1)/step; saw-=a*a; }
                t+=step; if(t>=1) t-=1;
                carrier[i]+=env*saw; gate[i]=std::max(gate[i],env);
            }
        }
    }
};
}
