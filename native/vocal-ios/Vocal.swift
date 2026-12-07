import SwiftUI
import AVFoundation
import UniformTypeIdentifiers

let cover = Bundle.main.path(forResource:"the-first-part",ofType:"jpg").flatMap { UIImage(contentsOfFile:$0) }
let paper=Color(red:0.955,green:0.931,blue:0.876)
let ink=Color(red:0.14,green:0.18,blue:0.17)
let ember=Color(red:0.74,green:0.24,blue:0.095)
let sea=Color(red:0.17,green:0.39,blue:0.36)
func clock(_ s:Double)->String { String(format:"%d:%02d",Int(s)/60,Int(s)%60) }

extension View {
    func tile()->some View {
        padding(16).frame(maxWidth:.infinity,alignment:.leading)
            .background(.white.opacity(0.75),in:RoundedRectangle(cornerRadius:20))
    }
}

@main struct VocalApp: App {
    var body: some Scene {
        WindowGroup { StudioView().preferredColorScheme(.light) }
    }
}

struct Share: UIViewControllerRepresentable {
    let url:URL
    func makeUIViewController(context:Context)->UIActivityViewController {
        UIActivityViewController(activityItems:[url],applicationActivities:nil)
    }
    func updateUIViewController(_ controller:UIActivityViewController, context:Context) {}
}

struct StudioView: View {
    @StateObject private var s=Studio()
    @Environment(\.scenePhase) var phase
    @State private var choose=false
    @State private var remove:Take?
    @State private var rename=false
    @State private var name=""
    private let timer=Timer.publish(every:0.08,on:.main,in:.common).autoconnect()
    var body: some View {
        VStack(spacing:0) {
            HStack {
                Circle().fill(ember).frame(width:10)
                Text("Vocal Playground").font(.title3.bold())
                Spacer()
                Text("STUDIO").font(.caption.bold()).tracking(1.4).foregroundStyle(sea)
            }.padding(.horizontal).padding(.vertical,12).frame(height:52)
            Picker("Workspace",selection:$s.section) {
                Text("Takes").tag(0);Text("Sound").tag(1);Text("Notes").tag(2)
            }.pickerStyle(.segmented).padding(.horizontal).disabled(s.take==nil || s.working)
            ScrollView {
                VStack(spacing:14) {
                    if s.section==0 { takes }
                    if let t=s.take {
                        if s.section==1 { Sound(s:s).disabled(s.working) }
                        if s.section==2 { RollEditor(s:s).id(t.id).disabled(s.working) }
                    }
                }.padding()
            }.id(s.section)
            if s.busy {
                HStack {
                    if s.rendering {
                        ProgressView("Rendering on device",value:s.progress)
                        Button("Cancel") { s.cancel() }
                    } else { ProgressView();Text("Preparing take…") }
                }.padding().frame(maxWidth:.infinity).background(.white)
            } else if let t=s.take, !s.recording { transport(t) }
        }
        .background(paper).foregroundStyle(ink).tint(ember)
        .fileImporter(isPresented:$choose,allowedContentTypes:[.audio]) { result in
            do { s.ingest(try result.get()) } catch { s.message=error.localizedDescription }
        }
        .sheet(item:$s.export) { Share(url:$0.url).presentationDetents([.medium,.large]) }
        .alert("Vocal Playground",isPresented:Binding(get:{s.message != nil},set:{if !$0 { s.message=nil }})) {
            Button("OK"){s.message=nil}
        } message:{Text(s.message ?? "")}
        .alert("Name this take",isPresented:$rename) {
            TextField("Take name",text:$name)
            Button("Save"){if !name.isEmpty { s.change{$0.name=String(name.prefix(80))} }}
            Button("Cancel",role:.cancel){}
        }
        .confirmationDialog("Delete this take, original audio and notes?",isPresented:Binding(get:{remove != nil},set:{if !$0 {remove=nil}}),titleVisibility:.visible,presenting:remove) { t in
            Button("Delete "+t.name,role:.destructive){s.delete(t);remove=nil}
        }
        .onReceive(timer){_ in s.tick()}
        .onChange(of:phase){_,p in if p == .background { s.interrupt() }}
        .onReceive(NotificationCenter.default.publisher(for:AVAudioSession.interruptionNotification)){ n in
            if (n.userInfo?[AVAudioSessionInterruptionTypeKey] as? UInt)==AVAudioSession.InterruptionType.began.rawValue { s.interrupt() }
        }
        .onReceive(NotificationCenter.default.publisher(for:AVAudioSession.routeChangeNotification)){ n in
            if (n.userInfo?[AVAudioSessionRouteChangeReasonKey] as? UInt)==AVAudioSession.RouteChangeReason.oldDeviceUnavailable.rawValue { s.interrupt() }
        }
        .task {
            #if targetEnvironment(simulator)
            if CommandLine.arguments.contains("--verify") { await verify(s) }
            #endif
        }
    }
    private var takes: some View {
        VStack(alignment:.leading,spacing:16) {
            VStack(alignment:.leading,spacing:14) {
                Text(s.recording ? "RECORDING" : "NEW TAKE").font(.caption.bold()).tracking(2).foregroundStyle(.white.opacity(0.8))
                Text(s.recording ? clock(s.seconds) : "Sing it once.").font(.system(size:36,weight:.bold,design:.rounded)).monospacedDigit()
                if s.recording {
                    ProgressView(value:s.level).tint(.orange)
                    Text("Keep the app open. Stops at 3 minutes.").font(.subheadline)
                } else {
                    Text("Record a solo vocal or bring in a file. Shape the sound after the take.").font(.subheadline)
                }
                HStack {
                    action(s.recording ? "Stop & save":"Record",s.recording ? "stop.fill":"mic.fill",ember) {
                        if s.recording { s.finish() } else { s.record() }
                    }
                    if !s.recording { action("Files","folder.fill",sea){choose=true} }
                }.disabled(s.busy)
                if !s.recording { Text("Up to 3 minutes  ·  Mono or stereo").font(.caption) }
            }.padding(20).frame(maxWidth:.infinity,alignment:.leading).foregroundStyle(.white)
                .background(ink,in:RoundedRectangle(cornerRadius:24))
            VStack(alignment:.leading,spacing:12) {
                Button {
                    if let url=Bundle.main.url(forResource:"the-first-part-dry-vocal",withExtension:"wav") { s.ingest(url,name:"The First Part") }
                } label: {
                    HStack(spacing:14) {
                        (cover.map { Image(uiImage:$0) } ?? Image(systemName:"waveform")).resizable().frame(width:55,height:55).clipShape(RoundedRectangle(cornerRadius:9))
                        VStack(alignment:.leading,spacing:4){
                            Text("Try The First Part").font(.headline)
                            Text("Jesse from the Future · 30 sec").font(.caption)
                        }
                        Spacer(); Image(systemName:"chevron.right")
                    }.tile()
                }.buttonStyle(.plain)
                ForEach(s.pending,id:\.self){url in Button("Recover interrupted take"){s.ingest(url,name:"Recovered vocal")}.tile()}
                Text("Saved takes").font(.title2.bold())
                Text("Audio, sound settings and notes save on this iPhone. Share a copy to keep outside the app.").font(.subheadline).foregroundStyle(.secondary)
                ForEach(s.projects){ t in
                    HStack {
                        Button { s.select(t);s.section=1 } label:{
                            VStack(alignment:.leading,spacing:4){
                                Text(t.name).font(.headline).lineLimit(1)
                                Text(clock(t.seconds)+"  ·  "+t.date.formatted(date:.abbreviated,time:.shortened)).font(.caption)
                            }.frame(maxWidth:.infinity,alignment:.leading)
                        }.buttonStyle(.plain)
                        Menu {
                            Button("Rename"){s.select(t);name=t.name;rename=true}
                            Button("Delete",role:.destructive){remove=t}
                        } label:{Image(systemName:"ellipsis").frame(width:44,height:44)}.accessibilityLabel("Take options")
                    }.tile()
                }
            }.disabled(s.working)
        }
    }
    private func action(_ title:String,_ symbol:String,_ color:Color,run:@escaping()->Void)->some View {
        Button(action:run) { Label(title,systemImage:symbol).font(.headline).frame(maxWidth:.infinity,minHeight:54)
            .background(color,in:RoundedRectangle(cornerRadius:16)) }.buttonStyle(.plain)
    }
    private func transport(_ t:Take)->some View {
        VStack(spacing:4) {
            HStack {
                Text(t.name).lineLimit(1).fontWeight(.semibold)
                Spacer();Text(clock(s.seconds)+" / "+clock(t.seconds)).monospacedDigit()
            }.font(.caption)
            ZStack {
                Canvas { ctx,size in
                    let w=size.width/CGFloat(max(1,t.wave.count))
                    let peak=max(0.01,t.wave.max() ?? 1)
                    for (i,sample) in t.wave.enumerated(){
                        let h=max(2,CGFloat(sample/peak)*size.height)
                        ctx.fill(Path(CGRect(x:CGFloat(i)*w,y:(size.height-h)/2,width:w*0.7,height:h)),with:.color(sea.opacity(0.32)))
                    }
                }
                Slider(value:Binding(get:{min(s.seconds,t.seconds)},set:s.seek),in:0...t.seconds)
                    .accessibilityLabel("Playback position")
            }.frame(height:35)
            HStack {
                Button(action:s.togglePlay){Image(systemName:s.playing ? "pause.fill":"play.fill").frame(width:54,height:46)
                    .background(ember,in:Capsule()).foregroundStyle(.white)}.accessibilityLabel(s.playing ? "Pause":"Play")
                Button(action:s.compare){Text(s.original ? "Original":"Processed").font(.subheadline.bold()).frame(minHeight:44)}
                    .accessibilityHint("Switch between original and processed")
                Button { s.loop.toggle() } label:{Image(systemName:"repeat").frame(width:44,height:44).foregroundStyle(s.loop ? ember:.gray)}
                    .accessibilityLabel(s.loop ? "Loop on":"Loop off")
                Spacer(minLength:0)
                Menu {
                    Button("Processed WAV"){ s.render { s.export=Export(url:$0.url) } }
                    Button("Original WAV"){s.export=Export(url:t.dry)}
                    if !t.notes.isEmpty {Button("Piano roll JSON"){s.shareNotes()} }
                } label:{Label("Share",systemImage:"square.and.arrow.up").font(.subheadline.bold()).frame(minHeight:44)}
            }
            if (s.result?.peak ?? 0)>1 { Text("Clipping · lower Output and render again.").font(.caption).foregroundStyle(ember) }
        }.padding(.horizontal).padding(.vertical,10).background(.white)
    }
}
