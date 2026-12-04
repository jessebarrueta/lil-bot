#include "AmpEngine.h"
#include "Parameters.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
std::uint16_t u16(const unsigned char* p) { return static_cast<std::uint16_t>(p[0] | (p[1] << 8)); }
std::uint32_t u32(const unsigned char* p) { return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8) | (static_cast<std::uint32_t>(p[2]) << 16) | (static_cast<std::uint32_t>(p[3]) << 24); }
void put16(std::ostream& out, std::uint16_t x) { const char data[]{static_cast<char>(x),static_cast<char>(x>>8)}; out.write(data,2); }
void put32(std::ostream& out, std::uint32_t x) { const char data[]{static_cast<char>(x),static_cast<char>(x>>8),static_cast<char>(x>>16),static_cast<char>(x>>24)}; out.write(data,4); }
struct Recording { int rate=0; std::vector<float> left,right; };
Recording readWav(const std::filesystem::path& path) {
    const auto size=std::filesystem::file_size(path); if(size<44 || size>100*1024*1024) throw std::runtime_error("Expected a PCM WAV smaller than100MB");
    std::ifstream in(path,std::ios::binary); std::vector<unsigned char> bytes(static_cast<std::size_t>(size)); in.read(reinterpret_cast<char*>(bytes.data()),static_cast<std::streamsize>(bytes.size())); if(!in) throw std::runtime_error("Cannot read source WAV");
    if(std::string(reinterpret_cast<char*>(bytes.data()),4)!="RIFF" || std::string(reinterpret_cast<char*>(bytes.data()+8),4)!="WAVE") throw std::runtime_error("Expected RIFF WAVE");
    int channels=0,bits=0,format=0,rate=0,blockAlign=0; std::size_t dataStart=0,dataBytes=0;
    for(std::size_t at=12;at+8<=bytes.size();) {
        const auto n=static_cast<std::size_t>(u32(bytes.data()+at+4)); const auto start=at+8; if(n>bytes.size()-start) throw std::runtime_error("Truncated WAV chunk");
        const std::string name(reinterpret_cast<char*>(bytes.data()+at),4);
        if(name=="fmt " && n>=16) { format=u16(bytes.data()+start); channels=u16(bytes.data()+start+2); rate=static_cast<int>(u32(bytes.data()+start+4)); blockAlign=u16(bytes.data()+start+12); bits=u16(bytes.data()+start+14);
            if(format==65534 && n>=40 && u16(bytes.data()+start+16)>=22 && u16(bytes.data()+start+18)==bits) {
                constexpr unsigned char pcmGuid[]{1,0,0,0,0,0,16,0,128,0,0,170,0,56,155,113};
                if(std::memcmp(bytes.data()+start+24,pcmGuid,16)==0) format=1;
            }
        }
        if(name=="data") { dataStart=start; dataBytes=n; }
        at=start+n+(n%2);
    }
    if(format!=1 || (channels!=1&&channels!=2) || (bits!=16&&bits!=24&&bits!=32) || rate<8000 || rate>192000 || blockAlign!=channels*(bits/8) || dataBytes==0 || dataBytes%static_cast<std::size_t>(blockAlign)!=0) throw std::runtime_error("Renderer supports mono/stereo16/24/32-bit PCM WAV");
    const auto frames=dataBytes/static_cast<std::size_t>(blockAlign); Recording result; result.rate=rate; result.left.resize(frames); result.right.resize(frames);
    const auto sample=[&](std::size_t offset) {
        const auto* p=bytes.data()+offset;
        if(bits==16) return static_cast<float>(static_cast<std::int16_t>(u16(p)))/32768.f;
        if(bits==24) { std::int32_t x=static_cast<std::int32_t>(p[0]|(p[1]<<8)|(p[2]<<16)); if(x&0x800000) x-=0x1000000; return static_cast<float>(x)/8388608.f; }
        return static_cast<float>(static_cast<std::int32_t>(u32(p)))/2147483648.f;
    };
    for(std::size_t i=0;i<frames;++i) { const auto start=dataStart+i*static_cast<std::size_t>(blockAlign); result.left[i]=sample(start); result.right[i]=channels==2?sample(start+static_cast<std::size_t>(bits/8)):result.left[i]; }
    return result;
}
void writeWav(const std::filesystem::path& path,const Recording& audio) {
    const auto dataBytes=static_cast<std::uint32_t>(audio.left.size()*6); std::ofstream out(path,std::ios::binary); if(!out) throw std::runtime_error("Cannot create rendered WAV");
    out.write("RIFF",4); put32(out,36+dataBytes); out.write("WAVEfmt ",8); put32(out,16); put16(out,1); put16(out,2); put32(out,static_cast<std::uint32_t>(audio.rate)); put32(out,static_cast<std::uint32_t>(audio.rate)*6); put16(out,6); put16(out,24); out.write("data",4); put32(out,dataBytes);
    const auto sample=[&](float x) { const auto value=static_cast<std::int32_t>(std::llround(std::clamp(static_cast<double>(x),-1.0,8388607.0/8388608.0)*8388608)); const auto bits=static_cast<std::uint32_t>(value); const char data[]{static_cast<char>(bits),static_cast<char>(bits>>8),static_cast<char>(bits>>16)}; out.write(data,3); };
    for(std::size_t i=0;i<audio.left.size();++i) { sample(audio.left[i]); sample(audio.right[i]); }
    if(!out) throw std::runtime_error("WAV write failed");
}
}
int main(int argc,char** argv) {
    if(argc!=3) { std::cerr<<"Usage: amp-render-demo INPUT_PCM.wav OUTPUT_DIRECTORY\n"; return 2; }
    try {
        const auto source=readWav(argv[1]); const std::filesystem::path output(argv[2]); std::filesystem::create_directories(output);
        constexpr std::array<int,3> presets{{0,1,13}}; constexpr std::array<const char*,3> names{{"amp-native-warm-room.wav","amp-native-velvet-fuzz.wav","amp-native-deep-current.wav"}};
        for(std::size_t preset=0;preset<presets.size();++preset) {
            Recording rendered=source; rendered.left.resize(source.left.size()+static_cast<std::size_t>(source.rate)*4,0); rendered.right.resize(rendered.left.size(),0);
            amp::Engine engine; engine.prepare(source.rate,128,amp::Mode::Live); engine.applySnapshot(amp::factoryPresets()[static_cast<std::size_t>(presets[preset])].snapshot); engine.reset();
            double peak=0,energy=0;
            for(std::size_t at=0;at<rendered.left.size();at+=128) { const auto count=static_cast<int>(std::min<std::size_t>(128,rendered.left.size()-at)); float* p[]{rendered.left.data()+at,rendered.right.data()+at}; engine.process(p,2,count,107); }
            for(float sample:rendered.left) { if(!std::isfinite(sample)) throw std::runtime_error("Non-finite render"); peak=std::max(peak,std::abs(static_cast<double>(sample))); energy+=sample*sample; }
            writeWav(output/names[preset],rendered); std::cout<<names[preset]<<": "<<rendered.left.size()<<" frames, "<<source.rate<<" Hz stereo24-bit PCM, peak="<<peak<<", RMS="<<std::sqrt(energy/rendered.left.size())<<'\n';
        }
        return 0;
    } catch(const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
}
