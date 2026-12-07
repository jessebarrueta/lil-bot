import SwiftUI
import UniformTypeIdentifiers

struct Fader:View {
    let title:String
    let value:Double
    let range:ClosedRange<Double>
    let unit:String
    var precision=0
    let commit:(Double)->Void
    @State private var temporary:Double?
    @State private var editing=false
    var body:some View {
        VStack(spacing:3){
            HStack {
                Text(title).fontWeight(.medium)
                Spacer()
                Text((temporary ?? value).formatted(.number.precision(.fractionLength(precision)))+unit)
                    .monospacedDigit().foregroundStyle(sea)
            }.font(.subheadline)
            Slider(value:Binding(get:{min(range.upperBound,max(range.lowerBound,temporary ?? value))},
                                 set:{if editing {temporary=$0} else { commit($0) }}),in:range,onEditingChanged:{ active in
                editing=active
                if !active,let v=temporary {temporary=nil;commit(v)}
            }).accessibilityLabel(title)
        }
    }
}

struct Sound:View {
    @ObservedObject var s:Studio
    let presets=["Soft focus","Hard line","Velvet circuit","Neon lead","Low orbit"]
    func fader(_ i:Int,_ title:String,_ lo:Double=0,_ hi:Double=100,_ unit:String="%")->some View {
        Fader(title:title,value:Double(s.v[i]),range:lo...hi,unit:unit){s.set(i,Float($0))}
    }
    func menu(_ i:Int,_ name:String,_ labels:[String], offset:Int=0)->some View {
        HStack {
            Text(name).font(.subheadline)
            Spacer(minLength:4)
            Picker(name,selection:Binding(get:{Int(s.v[i])},set:{s.set(i,Float($0))})){
                ForEach(labels.indices,id:\.self){index in Text(labels[index]).tag(index+offset)}
            }.pickerStyle(.menu).tint(sea)
        }
    }
    var body:some View {
        VStack(alignment:.leading,spacing:14){
            VStack(spacing:12){
                HStack {
                    Text("Sound").font(.title2.bold())
                    Spacer()
                    Menu {
                        ForEach(presets.indices,id:\.self){i in Button(presets[i]){s.change{vpPreset(&$0.values,Int32(i))}}}
                    } label: {
                        let p=Int(vpMatch(s.v))
                        Label(p<0 || s.v[25]>0 ? "Custom":presets[p],systemImage:"dial.medium").font(.headline).foregroundStyle(ember)
                    }
                }
                Picker("Layer",selection:Binding(get:{Int(s.v[25])},set:{s.set(25,Float($0))})){
                    Text("Synth").tag(0); Text("Vocoder").tag(1);Text("Roll").tag(2)
                }.pickerStyle(.segmented)
                fader(1,"Tune intensity")
                fader(3,s.v[25]==0 ? "Synth blend":"Vocoder blend")
                Text(s.v[25]==0 ? "The synth follows your tuned vocal." : "At 100% you hear the vocoder alone. Lower the blend for more tuned lead.")
                    .font(.caption).foregroundStyle(.secondary).frame(maxWidth:.infinity,alignment:.leading)
                if s.v[25]==2 {Button("Edit vocoder notes →"){s.section=2}.frame(minHeight:40).foregroundStyle(ember)}
            }.tile()
            VStack(alignment:.leading,spacing:12){
                Text("Pitch correction").font(.headline)
                menu(8,"Key",keys)
                menu(9,"Scale",["Chromatic","Major","Minor","Major pentatonic","Minor pentatonic","Custom"])
                DisclosureGroup("Allowed notes"){
                    LazyVGrid(columns:Array(repeating:GridItem(.flexible()),count:4)){
                        ForEach(0..<12){n in
                            let on=vpMask(s.v) & (1<<n) != 0
                            Button(keys[n]){s.set(11+n,on ? 0:1)}
                                .frame(maxWidth:.infinity,minHeight:44).foregroundStyle(on ? Color.white:ink)
                                .background(on ? sea:paper,in:RoundedRectangle(cornerRadius:8))
                        }
                    }
                }
                menu(27,"Target",["Follow pitch","Anchor early note","Allow runs"])
                if s.v[27]>0 {fader(28,"Opening window",40,300," ms")}
                fader(2,"Retune speed",5,300," ms").disabled(s.v[1]>=100)
                Text("0% leaves pitch alone. 25% gives gentle correction. 100% locks hard.").font(.caption).foregroundStyle(.secondary)
            }.tile()
            VStack(alignment:.leading,spacing:14){
                Text(s.v[25]==0 ? "Synth":"Vocoder").font(.headline)
                if s.v[25]==0 {
                    menu(4,"Character",["Soft","Reed","Glass","Deep"])
                    fader(5,"Brightness")
                    fader(23,"Note hold",0,1000," ms")
                    fader(24,"Release",20,1200," ms")
                } else { fader(26,"Consonant clarity") }
                if s.v[25] != 2 { menu(6,"Octave",["Down","Unison","Up"],offset:-1) }
                fader(7,"Output",-24,6," dB")
            }.tile()
        }
    }
}

struct RollEditor:View {
    @ObservedObject var s:Studio
    @State private var importNotes=false
    @State private var page=0.0
    @State private var high=57
    @State private var selected:Int?
    @State private var zoom=4.0
    private var t:Take {s.take!}
    private func focus(_ n:Note) {
        page=floor(n.start/zoom)*zoom
        high=min(84,max(45,n.pitch+4))
    }
    private func replace(_ score:[Note]){
        selected=nil;s.score(score)
        if let n=score.first { focus(n) }
    }
    var body:some View {
        if let take=s.take {
            VStack(alignment:.leading,spacing:12){
                HStack {
                    Text("Vocoder notes").font(.title2.bold())
                    Spacer()
                    Button("Undo"){
                        if let score=s.history.last, take.valid(score){_=s.history.popLast();selected=nil;s.score(score,undo:true)}
                    }.disabled(s.history.last.map{!take.valid($0)} ?? true)
                }
                HStack{
                    Button("Trace melody"){
                        s.render(trace:true){ result in
                            if result.melody.isEmpty {s.message="No stable pitch found. Try a solo vocal."}
                            else {replace(result.melody)}
                        }
                    }
                    Button("C major"){
                        replace([48,52,55].map{Note(start:0,end:take.seconds,pitch:$0)})
                        high=56
                    }.disabled((take.glideMs ?? 0)>0)
                    Menu {
                        Button("Replace from notes JSON"){importNotes=true}
                        Button("Clear notes"){replace([])}
                        ForEach([2,4,8,16],id:\.self){n in Button("\(n) seconds per page"){zoom=Double(n);page=floor(page/zoom)*zoom}}
                    } label:{Image(systemName:"ellipsis").frame(minWidth:30)}.accessibilityLabel("Roll options")
                }.buttonStyle(.bordered).font(.subheadline.bold())
                Text("Trace and C major replace the notes. Tap a lane to draw or tap a note to edit. Rests mute the vocoder.")
                    .font(.caption).foregroundStyle(.secondary)
                if take.values[25] != 2 && !take.notes.isEmpty {Button("Use these notes"){s.set(25,2)}}
                HStack {
                    arrow("chevron.left","Earlier"){page=max(0,page-zoom)}
                    Spacer(minLength:0)
                    Button("\(clock(page)) – \(clock(min(take.seconds,page+zoom)))"){
                        page=floor(min(s.seconds,take.seconds-0.001)/zoom)*zoom
                    }.font(.subheadline.monospacedDigit()).accessibilityHint("Go to playhead")
                    Spacer(minLength:0)
                    arrow("chevron.right","Later"){if page+zoom<take.seconds {page+=zoom}}
                    arrow("arrow.down","Lower"){high=max(45,high-8)}
                    arrow("arrow.up","Higher"){high=min(84,high+8)}
                }
                Toggle("Glide",isOn:Binding(get:{(take.glideMs ?? 0)>0},set:{ enabled in
                    if enabled && !take.monophonic(take.notes) {
                        s.message="Glide needs a single melody. Separate overlapping notes or trace the vocal first."
                    } else { s.change{$0.glideMs=enabled ? 120 : 0} }
                }))
                if let ms=take.glideMs, ms>0 {
                    Fader(title:"Glide time",value:ms,range:10...500,unit:" ms"){ value in s.change{$0.glideMs=value} }
                    Text("Touch two notes end to end to slide into the second. Leave a gap for a new attack.").font(.caption)
                }
                grid(take)
                HStack {
                    Menu {
                        ForEach(take.notes.indices,id:\.self){i in
                            let n=take.notes[i]
                            Button(pitchName(n.pitch)+" · "+String(format:"%.2fs",n.start)){selected=i;focus(n)}
                        }
                    } label:{Label("Select note",systemImage:"list.bullet")}
                    Spacer()
                    Button("Add note"){add(high-4,page)}
                }.font(.subheadline).frame(minHeight:44)
                Fader(title:"Vocoder blend",value:Double(take.values[3]),range:0...100,unit:"%"){s.set(3,Float($0))}
            }.tile()
            .sheet(isPresented:Binding(get:{selected != nil},set:{if !$0 {selected=nil}})){
                if let i=selected, take.notes.indices.contains(i) {
                    EditNote(note:take.notes[i],duration:take.seconds) { n in
                        var score=take.notes
                        if let n {score[i]=n;focus(n)} else {score.remove(at:i)}
                        guard take.valid(score) else {return false}
                        selected=nil;s.score(score);return true
                    }.presentationDetents([.medium,.large])
                }
            }
            .fileImporter(isPresented:$importNotes,allowedContentTypes:[.json]) { pick in
                do {
                    let url=try pick.get()
                    let scope=url.startAccessingSecurityScopedResource()
                    defer { if scope { url.stopAccessingSecurityScopedResource() } }
                    guard let size=try url.resourceValues(forKeys:[.fileSizeKey]).fileSize,size<=512000 else {
                        throw Problem("Choose a Vocal Playground notes file.")
                    }
                    let file=try JSONDecoder().decode(NotesFile.self,from:Data(contentsOf:url))
                    guard file.version==1, take.valid(file.notes) else { throw Problem("These notes don’t fit this take.") }
                    replace(file.notes)
                } catch {s.message=error.localizedDescription}
            }
            .onAppear {
                if let n=take.notes.first {
                    focus(n)
                    let chord=take.notes.filter{abs($0.start-n.start)<0.01 && abs($0.pitch-n.pitch)<10}
                    let top=chord.map(\.pitch).max() ?? n.pitch
                    high=min(84,max(high,top))
                }
            }
        }
    }
    func arrow(_ symbol:String,_ label:String,_ run:@escaping()->Void)->some View {
        Button(action:run){Image(systemName:symbol).frame(minWidth:30,minHeight:40)}.accessibilityLabel(label)
    }
    func add(_ pitch:Int,_ time:Double){
        var score=t.notes
        let a=min(time,t.seconds-0.025)
        score.append(Note(start:a,end:min(t.seconds,a+0.5),pitch:pitch))
        s.score(score)
        if score==t.notes { selected=score.count-1 }
    }
    func grid(_ take:Take)->some View {
        GeometryReader { proxy in
            let unit=Double(proxy.size.width-42)/min(zoom,take.seconds-page)
            Canvas { ctx,size in
                for i in 0..<10 {
                    let y=Double(i)*34
                    let name=pitchName(high-i),black=name.contains("♯")
                    ctx.fill(Path(CGRect(x:0,y:y,width:Double(size.width),height:33)),with:.color(black ? paper:.white))
                    ctx.fill(Path(CGRect(x:0,y:y,width:41,height:33)),with:.color(black ? ink:sea))
                    ctx.draw(Text(name).font(.caption.bold()).foregroundColor(.white),at:CGPoint(x:20,y:y+17))
                }
                for j in 0...Int(zoom*2) {
                    ctx.fill(Path(CGRect(x:42+Double(j)*unit/2,y:0,width:1,height:340)),with:.color(ink.opacity(0.12)))
                }
                for n in take.notes where n.end>page && n.start<page+zoom && n.pitch<=high && n.pitch>high-10 {
                    let a=max(page,n.start)
                    let r=CGRect(x:42+(a-page)*unit,y:Double(high-n.pitch)*34+2,width:max(4,(n.end-a)*unit-1),height:29)
                    ctx.fill(Path(roundedRect:r,cornerRadius:5),with:.color(sea))
                }
                if s.seconds>=page {
                    ctx.fill(Path(CGRect(x:42+(s.seconds-page)*unit,y:0,width:2,height:340)),with:.color(ember))
                }
            }.background(ink.opacity(0.12)).clipShape(RoundedRectangle(cornerRadius:12))
            .contentShape(Rectangle()).onTapGesture { point in
                let pitch=high-min(9,Int(point.y/34))
                let time=page+max(0,Double(point.x)-42)/unit
                if let i=take.notes.firstIndex(where:{$0.pitch==pitch && time >= $0.start && time<$0.end}) {selected=i}
                else {add(pitch,floor(time*8)/8)}
            }
        }.frame(height:340)
    }
}

struct EditNote:View {
    @State var note: Note
    let duration:Double
    let apply:(Note?)->Bool
    private func move(_ amount:Double) {
        let offset=max(-note.start,min(duration-note.end,amount))
        note.start+=offset;note.end+=offset
    }
    @State private var invalid=false
    @Environment(\.dismiss) var dismiss
    var body:some View {
        NavigationStack {
            Form {
                Picker("Pitch",selection:$note.pitch) {
                    ForEach(36...84,id:\.self){ Text(pitchName($0)).tag($0) }
                }.pickerStyle(.menu)
                Stepper("Transpose  ·  "+pitchName(note.pitch),value:$note.pitch,in:36...84)
                HStack {
                    Text("Start (seconds)")
                    TextField("Start",value:$note.start,format:.number).multilineTextAlignment(.trailing).keyboardType(.decimalPad)
                }
                HStack {
                    Text("End (seconds)")
                    TextField("End",value:$note.end,format:.number).multilineTextAlignment(.trailing).keyboardType(.decimalPad)
                }
                Stepper("Move  ·  ⅛ second",onIncrement:{move(0.125)},onDecrement:{move(-0.125)})
                Stepper("Length  ·  ⅛ second",onIncrement:{note.end=min(duration,note.end+0.125)},
                        onDecrement:{note.end=max(note.start+0.02,note.end-0.125)})
                if invalid { Text("Use at least 0.02 s, within the take (\(duration,specifier:"%.3f") s). Avoid overlapping the same pitch.").foregroundStyle(ember) }
                Button("Delete note",role:.destructive){_=apply(nil)}
            }
            .navigationTitle("Edit note").navigationBarTitleDisplayMode(.inline)
            .toolbar {
                ToolbarItem(placement:.cancellationAction){Button("Cancel"){dismiss()}}
                ToolbarItem(placement:.confirmationAction){Button("Save"){invalid = !apply(note)}}
            }
        }.tint(ember)
    }
}
