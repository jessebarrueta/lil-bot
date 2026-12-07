import SwiftUI
import AVFoundation

struct Export: Identifiable {
    var id=UUID()
    var url: URL
}

@MainActor final class Studio: ObservableObject {
    @Published var take: Take?
    @Published var projects: [Take] = []
    @Published var section=0
    @Published var recording=false
    @Published var playing=false
    @Published var busy=false
    @Published var original=false
    @Published var seconds=0.0
    @Published var progress=0.0
    @Published var level=0.0
    @Published var message: String?
    @Published var export: Export?
    @Published var result: Audio.Result?
    @Published var history=[[Note]]()
    @Published var pending=[URL]()
    @Published var loop=true {
        didSet { player?.numberOfLoops=loop ? -1 : 0 }
    }
    private var recorder: AVAudioRecorder?
    private var player: AVAudioPlayer?
    private var task: Task<Audio.Result,Error>?
    private var request=UUID()
    private let fm=FileManager.default
    private let session=AVAudioSession.sharedInstance()
    private let inbox=URL.applicationSupportDirectory.appendingPathComponent("Captures")
    var working: Bool { recording || busy }
    var rendering: Bool { task != nil }
    var v: [Float] { take?.values ?? Take.defaults }

    init() {
        do {
            for path in [Take.root,inbox] { try fm.createDirectory(at:path,withIntermediateDirectories:true) }
            try reload()
            if let latest=projects.first { select(latest) }
        } catch { message=error.localizedDescription }
    }
    func reload() throws {
        let list=try fm.contentsOfDirectory(at:Take.root,includingPropertiesForKeys:nil)
        projects=list.compactMap{try? Take.load($0)}.sorted{$0.date>$1.date}
        pending=try fm.contentsOfDirectory(at:inbox,includingPropertiesForKeys:nil).filter{$0.pathExtension=="wav"}
    }
    func stop() {
        player?.stop(); player=nil; playing=false
    }
    func cancel() {
        if task != nil { request=UUID(); task?.cancel();task=nil;busy=false }
    }
    func invalidate() {
        stop();cancel()
        if let r=result { try? fm.removeItem(at:r.url.deletingLastPathComponent()) }
        result=nil
    }
    func select(_ t:Take) {
        invalidate(); take=t; original=false; seconds=0;history=[]
    }
    func change(_ edit:(inout Take)->Void) {
        guard var t=take, !working else { return }
        edit(&t)
        do {
            try t.save()
            invalidate();take=t
            if let index=projects.firstIndex(where:{$0.id==t.id}) { projects[index]=t }
        } catch { message="Couldn’t save that change. "+error.localizedDescription }
    }
    func set(_ i:Int,_ value:Float) {
        change { t in
            if i>=11 && i<=22 {
                let mask=vpMask(t.values)
                for n in 0..<12 { t.values[11+n]=(mask & (1<<n))==0 ? 0 : 1 }
                t.values[9]=5
            }
            t.values[i]=value
            if i==25 && value>0 && t.values[3]==0 { t.values[3]=100 }
        }
    }
    func score(_ notes:[Note],undo:Bool=false) {
        guard let t=take, !working else {return}
        guard t.valid(notes) else {
            if (t.glideMs ?? 0)>0 && !t.monophonic(notes) { message="Glide allows one note at a time. Move or shorten the overlapping note.";return }
            message="Keep notes inside the take. Use up to eight pitches at once, with no overlap on the same key.";return
        }
        if !undo {
            history.append(t.notes)
            if history.count>32 { history.removeFirst() }
        }
        change { t in
            t.notes=notes;t.values[25]=2
            if t.values[3]==0 { t.values[3]=100 }
        }
    }
    func delete(_ t:Take) {
        do {
            try fm.removeItem(at:t.folder)
            if t.id==take?.id { invalidate();take=nil;seconds=0;history=[] }
            try reload()
        } catch { message=error.localizedDescription }
    }
    func ingest(_ url:URL,name:String?=nil) {
        guard !working else {return}
        busy=true; stop()
        let label=name ?? url.deletingPathExtension().lastPathComponent
        Task {
            defer {busy=false}
            do {
                let t=try await Task.detached { try Audio.ingest(url,name:label) }.value
                if url.deletingLastPathComponent().path==inbox.path { try? fm.removeItem(at:url) }
                select(t);try reload();section=1
            } catch {
                try? reload()
                message="Couldn’t open that take. "+error.localizedDescription
            }
        }
    }
    func record() {
        guard !working else {return}
        busy=true;stop()
        Task {
            defer { busy=false }
            guard await AVAudioApplication.requestRecordPermission() else {
                message="Allow microphone access in Settings to record. Files still works without it.";return
            }
            guard UIApplication.shared.applicationState != .background else { return }
            do {
                try session.setCategory(.record,mode:.measurement)
                try session.setActive(true)
                let url=inbox.appendingPathComponent(UUID().uuidString+".wav")
                let mic=try AVAudioRecorder(url:url,settings:Audio.pcm(session.sampleRate,1,16))
                mic.isMeteringEnabled=true
                guard mic.record(forDuration:180) else { throw Problem("The microphone couldn’t start.") }
                recorder=mic;seconds=0;level=0;recording=true
            } catch {
                try? session.setActive(false,options:.notifyOthersOnDeactivation)
                message=error.localizedDescription
            }
        }
    }
    func finish() {
        guard let mic=recorder else {return}
        mic.stop();recording=false;recorder=nil;seconds=0
        try? session.setActive(false,options:.notifyOthersOnDeactivation)
        ingest(mic.url,name:"Vocal \(Date().formatted(date:.abbreviated,time:.shortened))")
    }
    func interrupt() {
        if recording { finish() }
        else { cancel();stop() }
    }
    func tick() {
        if let mic=recorder {
            if !mic.isRecording { finish();return }
            mic.updateMeters();level=Double(max(0,min(1,(mic.peakPower(forChannel:0)+54)/54)))
            seconds=mic.currentTime
        } else if playing, let player {
            if player.isPlaying { seconds=player.currentTime }
            else { stop();seconds=0 }
        }
    }
    func seek(_ t:Double) { seconds=t;player?.currentTime=t }
    func compare() {
        let resume=playing
        stop(); original.toggle()
        if resume { togglePlay() }
    }
    func togglePlay() {
        guard let t=take else{return}
        if playing { stop();return }
        if original { play(t.dry) } else { render { self.play($0.url) } }
    }
    func play(_ url:URL) {
        do {
            try session.setCategory(.playback,mode:.default)
            try session.setActive(true)
            let p=try AVAudioPlayer(contentsOf:url)
            p.numberOfLoops=loop ? -1 : 0
            p.currentTime=seconds>=p.duration ? 0 : seconds
            guard p.play() else { throw Problem("Playback didn’t start.") }
            player=p;playing=true
        } catch {message=error.localizedDescription}
    }
    func render(trace:Bool=false,then:@escaping(Audio.Result)->Void) {
        guard let t=take, !working else{return}
        if !trace && t.values[25]==2 && t.notes.isEmpty && t.values[3]>0 {
            section=2; message="Draw notes, add a chord or trace the melody first. Rests mute the vocoder.";return
        }
        if let r=result, fm.fileExists(atPath:r.url.path) { then(r); return }
        stop();busy=true;progress=0
        let token=UUID();request=token
        let job=Task.detached(priority:.userInitiated) {
            try Audio.render(t) { fraction in
                Task { @MainActor in if token==self.request { self.progress=fraction } }
            }
        }
        task=job
        Task {
            do {
                let mix=try await job.value
                guard token==request else { try? fm.removeItem(at:mix.url.deletingLastPathComponent());return }
                task=nil;busy=false;result=mix;then(mix)
            } catch {
                if token==request { task=nil;busy=false;message=error.localizedDescription }
            }
        }
    }
    func shareNotes() {
        guard let t=take else{return}
        let url=URL.temporaryDirectory.appendingPathComponent("Vocal-notes.json")
        do {
            try JSONEncoder().encode(NotesFile(notes:t.notes)).write(to:url,options:.atomic)
            export=Export(url:url)
        } catch {message=error.localizedDescription}
    }
}
