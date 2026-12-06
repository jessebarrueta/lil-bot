// Vocal-only streaming equivalent of dist/amps/vocals/vocoder.js.
// Reuse the pitch stage's immutable FFT tables. An extra window of fixed
// delay aligns bypass, lead and both carrier modes through automation.
struct VocalSpectrum {
    struct Frame {
        Stereo lead, synth, dry;
        double carrier = 0, gate = 0, roll = 0, rollGate = 0;
    };
    std::vector<Frame> frames;
    std::vector<double> mr, mi, cr, ci, bands, output;
    int n=0, pos=0;
    double rate=48000, phase=0, fade=0;
    bool right=false;
    std::uint32_t seed=127;
    void prepare(int size, double sr) {
        n=size; rate=sr;
        frames.resize(n); output.resize(n);
        mr.resize(n); mi.resize(n); cr.resize(n); ci.resize(n); bands.resize(n);
        for(int k=1;k<n/2;k++) bands[k]=16*std::log1p(k*rate/n/3200);
    }
    void reset() noexcept {
        std::fill(frames.begin(),frames.end(),Frame{});
        std::fill(output.begin(),output.end(),0);
        pos=0; phase=fade=0; right=false; seed=127;
    }
    static double saw(double t, double step) noexcept {
        double v=2*t-1;
        if(t<step) { const double a=1-t/step; v+=a*a; }
        if(t>1-step) { const double a=1+(t-1)/step; v-=a*a; }
        return v;
    }
    void render(PitchPedal& fft, double clarity) noexcept {
        double l=0,r=0,energy=0;
        for(const auto& f:frames) {
            l+=f.lead.l*f.lead.l; r+=f.lead.r*f.lead.r; energy+=f.carrier*f.carrier;
        }
        if(energy<1e-12 || std::max(l,r)<1e-12) return;
        if(right ? l>1.5*r : r>1.5*l) right=!right;
        for(int j=0;j<n;j++) {
            const auto& f=frames[(pos+j)&(n-1)];
            mr[j]=(right?f.lead.r:f.lead.l)*fft.window[j];
            cr[j]=f.carrier*fft.window[j]; mi[j]=ci[j]=0;
        }
        fft.fft(mr,mi); fft.fft(cr,ci);
        double mod[64]{}, car[64]{}, gain[64]{}, total=0, treble=0;
        for(int k=1;k<n/2;k++) {
            const int b=static_cast<int>(bands[k]);
            const double f=bands[k]-b, m=mr[k]*mr[k]+mi[k]*mi[k], c=cr[k]*cr[k]+ci[k]*ci[k];
            mod[b]+=m*(1-f); mod[b+1]+=m*f; car[b]+=c*(1-f); car[b+1]+=c*f;
            total+=m; if(k*rate/n>2500) treble+=m;
        }
        for(int b=0;b<64;b++) gain[b]=std::sqrt(mod[b]/(car[b]+n*n*.000008));
        const double air=clarity*std::min(1.,4*treble/(total+1e-12));
        cr[0]=ci[0]=cr[n/2]=ci[n/2]=0;
        for(int k=1;k<n/2;k++) {
            const int b=static_cast<int>(bands[k]);
            const double f=bands[k]-b, noise=k*rate/n>2000?air:0;
            const double g=(gain[b]*(1-f)+gain[b+1]*f)*(1-noise);
            cr[k]*=g; ci[k]*=g;
            if(noise>.001) {
                seed=seed*1664525u+1013904223u;
                const double angle=seed*(tau/4294967296.), a=std::hypot(mr[k],mi[k])*noise*1.8;
                cr[k]+=a*std::cos(angle); ci[k]+=a*std::sin(angle);
            }
            cr[n-k]=cr[k]; ci[n-k]=-ci[k];
        }
        fft.fft(cr,ci,true);
        for(int j=0;j<n;j++) output[(pos+j)&(n-1)]+=cr[j]*fft.window[j]/1.5;
    }
    void process(PitchPedal& fft, Stereo& lead, Stereo& synth, Stereo& dry,
                 int mode, double clarity, double hz, double roll, double gate) noexcept {
        auto& f=frames[pos];
        const double step=std::min(.39, (hz>0?hz:165)/rate);
        phase+=step; if(phase>=1) phase-=1;
        double wet=output[pos]*f.gate;
        output[pos]=0;
        if(std::abs(wet)>.8) wet=std::copysign(.8+.19*std::tanh((std::abs(wet)-.8)/.19),wet);
        std::swap(lead,f.lead); std::swap(synth,f.synth); std::swap(dry,f.dry);
        // Roll audio arrives on the input timeline. Delay it by one window
        // before modulation so that cycle boundaries follow the vocal audio.
        f.carrier=mode==2 ? f.roll : saw(phase,step);
        f.gate=mode==2 ? f.rollGate : 1;
        f.roll=roll; f.rollGate=gate;
        fade=std::clamp(fade+(mode?1.:-1.)/(.012*rate),0.,1.);
        synth=synth*(1-fade)+Stereo{wet,wet}*fade;
        pos=(pos+1)&(n-1);
        if((mode || fade>0) && pos%(n/4)==0) render(fft,clarity);
    }
};
