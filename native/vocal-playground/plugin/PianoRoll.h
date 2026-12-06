#pragma once
#include "PluginProcessor.h"

class PianoRoll final : public juce::Component {
    VocalProcessor& proc;
    juce::TextButton prev{"<"}, next{">"}, here{"Playhead"}, up{"Higher"}, down{"Lower"},
                     open{"Import JSON"}, chord{"Add chord"}, undo{"Undo"}, erase{"Delete"}, trace{"Trace take"};
    juce::ComboBox span, snap;
    juce::Label first;
    juce::ToggleButton follow{"Follow"};
    double previousBeat=-1;
    std::unique_ptr<juce::FileChooser> chooser;
    vocal::Score notes, capture;
    std::vector<vocal::Score> history;
    vocal::Note original{};
    juce::String hint;
    unsigned revision=~0u;
    int high=62, selected=-1, drag=0;
    double origin=0, pressed=0, lastBeat=-1;
    bool armed=false, tracking=false;
    const juce::Colour dark{0xff29342f}, green{0xff376964}, orange{0xffb94723};
    static constexpr int x0=56,y0=120,row=20,rows=19;
    double beats() const { return span.getSelectedId(); }
    double scale() const { return (getWidth()-x0)/beats(); }
    double quantum() const { return snap.getSelectedId()==99?0:1./snap.getSelectedId(); }
    double rounded(double v) const { return quantum()>0 ? std::round(v/quantum())*quantum() : v; }
    double time(int x) const { return origin+(x-x0)/scale(); }
    int xAt(double t) const { return x0+int(std::round((t-origin)*scale())); }
    int pitch(int y) const { return std::clamp(high-(y-y0)/row,36,84); }
    static juce::String name(int p) { return juce::String(vocal::noteNames[p%12])+juce::String(p/12-1); }
    void page(double start) {
        origin=std::clamp(start,0.,65535.);
        first.setText(juce::String(origin+1,2),juce::dontSendNotification); repaint();
    }
    void range(int top) { high=std::clamp(top,36+rows-1,84); repaint(); }
    void commit(vocal::Score score, bool save=true) {
        auto old=proc.roll.snapshot();
        if(!proc.roll.replace(std::move(score))) {
            notes=old; selected=-1; hint="Check for overlapping keys, more than eight voices, or invalid notes."; repaint(); return;
        }
        if(save) {
            if(history.size()>=32) history.erase(history.begin());
            history.push_back(old);
        }
        revision=proc.roll.revision.load();
        notes=proc.roll.snapshot(); selected=-1; hint.clear();
        proc.updateHostDisplay(juce::AudioProcessorListener::ChangeDetails{}.withNonParameterStateChanged(true));
        repaint();
    }
    void remove() {
        if(selected<0) return;
        auto score=notes; score.erase(score.begin()+selected); commit(std::move(score));
    }
    void importFile(juce::File file,double start,double bpm) {
        if(!file.existsAsFile()) return;
        hint="Choose a notes JSON saved in the browser playground.";
        if(file.getSize()>512000) return;
        auto data=juce::JSON::parse(file.loadFileAsString());
        auto list=data["notes"];
        if(int(data["version"])!=1 || !list.isArray() || list.size()>2048 || !list.size()) return;
        auto number=[](juce::var v){return v.isDouble()||v.isInt()||v.isInt64()?double(v):-1.;};
        vocal::Score score;
        for(auto n:*list.getArray()) {
            double p=number(n["pitch"]), a=number(n["start"]), b=number(n["end"]);
            if(!(a>=0 && b<=180.001 && b>a && p>=36 && p<=84 && p==std::floor(p))) return;
            score.push_back({start+a*bpm/60,start+b*bpm/60,int(p)});
        }
        range(score.front().pitch+9); commit(std::move(score));
    }
    void finish() {
        proc.tracing.store(false); armed=tracking=false; trace.setButtonText("Trace take");
        capture.erase(std::remove_if(capture.begin(),capture.end(),[](auto n){return n.end-n.start<.055;}),capture.end());
        if(capture.empty()) { hint="No notes captured. Play a solo vocal with Hear original off."; return; }
        range(capture.front().pitch+9); page(std::floor(capture.front().start/beats())*beats());
        commit(std::move(capture));
    }
public:
    ~PianoRoll() override { proc.tracing.store(false); }
    explicit PianoRoll(VocalProcessor& p):proc(p) {
        for(auto* b:{&prev,&next,&here,&up,&down,&open,&chord,&undo,&erase,&trace}) addAndMakeVisible(*b);
        for(int s:{4,8,16,32}) span.addItem(juce::String(s)+" beats",s);
        span.setSelectedId(8,juce::dontSendNotification);
        snap.addItem("Free",99); snap.addItem("1/4",1); snap.addItem("1/8",2); snap.addItem("1/16",4);
        snap.setSelectedId(4,juce::dontSendNotification);
        addAndMakeVisible(span); addAndMakeVisible(snap); addAndMakeVisible(first);
        addAndMakeVisible(follow); follow.setTitle("Page with playback");
        first.setEditable(true,true); first.setColour(juce::Label::textColourId,dark);
        first.setColour(juce::Label::backgroundColourId,juce::Colours::white);
        first.setTitle("First project beat");
        first.onTextChange=[this]{double b=first.getText().getDoubleValue();page(std::isfinite(b)?b-1:0);};
        prev.onClick=[this]{page(origin-beats());}; next.onClick=[this]{page(origin+beats());};
        here.onClick=[this]{page(std::floor(proc.beat.load()/beats())*beats());};
        up.onClick=[this]{range(high+12);}; down.onClick=[this]{range(high-12);};
        chord.onClick=[this]{auto score=notes; for(int key:{48,52,55}) score.push_back({origin,origin+beats(),key});
                             range(61);commit(std::move(score));};
        undo.onClick=[this]{if(!history.empty()){auto old=history.back();history.pop_back();commit(old,false);}};
        erase.onClick=[this]{remove();};
        trace.onClick=[this]{
            if(armed) { finish(); return; }
            capture.clear(); proc.tracing.store(true); armed=true; lastBeat=-1; trace.setButtonText("Finish trace");
        };
        open.onClick=[this]{
            chooser=std::make_unique<juce::FileChooser>("Import browser notes at the first visible beat",juce::File{},"*.json");
            juce::Component::SafePointer<PianoRoll> safe(this);
            const double a=origin,b=proc.tempo.load();
            const auto rev=revision;
            chooser->launchAsync(juce::FileBrowserComponent::openMode|juce::FileBrowserComponent::canSelectFiles,
                [safe,a,b,rev](const juce::FileChooser& f){
                    if(safe && safe->proc.roll.revision.load()==rev) safe->importFile(f.getResult(),a,b);
                });
        };
        page(0);
    }
    void tick(bool fresh) {
        auto rev=proc.roll.revision.load();
        if(rev!=revision) {
            notes=proc.roll.snapshot(); revision=rev;
            selected=-1; drag=0; history.clear(); armed=tracking=false; proc.tracing.store(false);
            trace.setButtonText("Trace take"); hint.clear();
            if(!notes.empty()) {page(std::floor(notes.front().start/beats())*beats());range(notes.front().pitch+9);}
        }
        const double bpm=proc.tempo.load(), beat=proc.beat.load();
        if(armed && !isVisible()) finish();
        if(follow.getToggleState() && fresh && proc.playing.load() && beat!=previousBeat && !drag &&
           !first.isBeingEdited() && (beat<origin || beat>=origin+beats()))
            page(std::floor(beat/beats())*beats());
        previousBeat=beat;
        if(armed && tracking && (!fresh || !proc.playing.load() || beat<lastBeat-.005 || beat>lastBeat+1 || capture.size()>=2048)) finish();
        if(armed && fresh && proc.playing.load() && beat>lastBeat && beat>=0) {
            tracking=true;
            auto r=proc.reading();
            int key=r.targetNote;
            if(key<0 && r.frequency>0) key=int(std::round(69+12*std::log2(r.frequency/440.)));
            if(key>=36 && key<=84) {
                double a=std::max(0.,beat-.05*bpm/60);
                if(!capture.empty() && capture.back().pitch==key && a-capture.back().end<.08*bpm/60)
                    capture.back().end=beat;
                else capture.push_back({capture.empty()?a:std::max(a,capture.back().end),beat,key});
            }
            lastBeat=beat;
        }
        undo.setEnabled(!armed && !history.empty()); erase.setEnabled(!armed && selected>=0);
        chord.setEnabled(!armed); open.setEnabled(!armed); repaint();
    }
    void resized() override {
        prev.setBounds(0,2,33,30);first.setBounds(76,2,72,30);next.setBounds(154,2,33,30);
        here.setBounds(195,2,92,30);span.setBounds(294,2,116,30);snap.setBounds(462,2,88,30);
        down.setBounds(562,2,86,30);up.setBounds(655,2,90,30);
        follow.setBounds(652,41,92,32);
        trace.setBounds(0,42,114,30);open.setBounds(122,42,115,30);
        chord.setBounds(245,42,112,30);erase.setBounds(365,42,85,30);undo.setBounds(458,42,85,30);
    }
    void paint(juce::Graphics& g) override {
        auto label=[&](juce::String s,int x,int y,int w,int h=20){g.drawFittedText(s,x,y,w,h,juce::Justification::centredLeft,1);};
        g.setFont(juce::FontOptions(14)); g.setColour(dark);
        label("Beat",40,6,36);label("Snap",420,6,38);
        label(juce::String(proc.tempo.load(),1)+" BPM",556,48,92);
        label("Import replaces notes at the displayed beat and BPM. Trace replaces notes after playback. Undo restores them.",0,76,getWidth());
        for(int i=0;i<rows;i++) {
            int y=y0+i*row,p=high-i;
            bool black=name(p).containsChar('#');
            g.setColour(black?juce::Colour(0xffe6e2d6):juce::Colour(0xfffdfbf4));g.fillRect(0,y,getWidth(),row-1);
            g.setColour(black?dark:juce::Colours::white);g.fillRect(0,y,x0,row-1);
            g.setColour(black?juce::Colours::white:dark);label(name(p),6,y,48);
        }
        g.setColour(dark);g.fillRect(0,98,getWidth(),22);
        g.setColour(juce::Colours::white);label("Beat",5,99,45);
        juce::String message=hint;
        if(armed) message=tracking?"Monitoring Follow voice. Stop playback or click Finish trace to keep the notes.":"Play the vocal in Logic. Keep this window open through the phrase.";
        if(message.isEmpty()) message=notes.empty()?"Empty roll. Add a chord, trace a take or draw notes to hear the vocoder.":"Drag to draw or move. Drag the right edge to resize. Right-click to delete.";
        g.setColour(orange);label(message,0,506,getWidth());
        g.setColour(dark);label("Quarter-note beats from song start. C4 = MIDI 60. Rests mute the vocoder. The tuned lead keeps its melody.",0,531,getWidth());
        g.reduceClipRegion(x0,98,getWidth()-x0,402);
        for(int k=int(std::floor(origin*4)); k<=(origin+beats())*4;k++){
            int x=xAt(k*.25);
            g.setColour(dark.withAlpha(k%4?.09f:.3f));g.fillRect(x,y0,1,rows*row);
            if(k%(beats()>16?8:4)==0) {g.setColour(juce::Colours::white);label(juce::String(k/4+1),x+2,99,int(scale())*(beats()>16?2:1)-3);}
        }
        const auto& score=tracking?capture:notes;
        for(size_t i=0;i<score.size();i++){
            const auto n=score[i]; if(n.pitch>high || n.pitch<=high-rows || n.end<=origin || n.start>=origin+beats()) continue;
            int x=xAt(n.start),y=y0+row*(high-n.pitch),w=std::max(3,xAt(n.end)-x);
            g.setColour(int(i)==selected?orange:green);g.fillRoundedRectangle(float(x),float(y),float(w-1),19,3);
            g.setColour(juce::Colours::white);
            if(w>35) label(name(n.pitch),std::max(x,x0)+4,y,32);
            if(w>10) g.fillRect(x+w-5,y+5,1,9);
        }
        if(proc.beat.load()>=origin && proc.beat.load()<origin+beats()){
            g.setColour(orange);g.fillRect(xAt(proc.beat.load()),98,2,402);
        }
    }
    void mouseDown(const juce::MouseEvent& e) override {
        if(armed || e.x<x0 || e.y<y0 || e.y>=500) return;
        selected=-1;pressed=time(e.x);hint.clear();
        for(int i=int(notes.size())-1;i>=0;i--) {
            auto n=notes[size_t(i)];
            if(n.pitch==pitch(e.y) && e.x>=xAt(n.start) && e.x<std::max(xAt(n.start)+3,xAt(n.end))) {
                selected=i; original=n;
                if(e.mods.isPopupMenu()) { remove(); return; }
                drag=e.x>=xAt(n.end)-std::clamp((xAt(n.end)-xAt(n.start))/3,1,9)?2:1;
                repaint();return;
            }
        }
        if(e.mods.isPopupMenu()) return;
        double a=rounded(pressed); original={a,a+std::max(.5,quantum()),pitch(e.y)};
        selected=int(notes.size());notes.push_back(original);drag=3;repaint();
    }
    void mouseDrag(const juce::MouseEvent& e) override {
        if(!drag || selected<0 || e.getDistanceFromDragStart()<3) return;
        auto& n=notes[size_t(selected)];
        if(drag==1){
            n.start=std::max(0.,original.start+rounded(time(e.x)-pressed));
            n.end=n.start+(original.end-original.start);n.pitch=pitch(e.y);
        } else n.end=std::max(n.start+std::max(.01,quantum()),rounded(time(e.x)));
        repaint();
    }
    void mouseUp(const juce::MouseEvent& e) override {
        if(drag && selected>=0 && (drag==3 || e.getDistanceFromDragStart()>=3)){
            auto n=notes[size_t(selected)];commit(notes);
            for(size_t i=0;i<notes.size();i++) if(notes[i].pitch==n.pitch && notes[i].start==n.start) selected=int(i);
        }
        drag=0;
    }
};
