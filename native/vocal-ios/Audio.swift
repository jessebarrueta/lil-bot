import Foundation
import AVFoundation

struct Problem: LocalizedError {
    var errorDescription: String?
    init(_ message: String) { errorDescription = message }
}

let keys = ["C","C♯","D","D♯","E","F","F♯","G","G♯","A","A♯","B"]
func pitchName(_ pitch: Int) -> String { keys[pitch % 12] + String(pitch / 12 - 1) }

struct Note: Codable, Equatable {
    var start, end: Double
    var pitch: Int
    var c: VPNote { VPNote(start: start, end: end, pitch: Int32(clamping: pitch)) }
}
struct NotesFile: Codable {
    var version = 1
    var notes: [Note]
}
struct Take: Codable, Identifiable {
    var id: UUID
    var name: String
    var date = Date()
    var notes: [Note] = []
    var values = Take.defaults
    var seconds: Double
    var glideMs: Double?
    var wave: [Float]
    static var defaults: [Float] {
        var v = [Float](repeating: 0,count: Int(vpCount()))
        vpDefaults(&v)
        return v
    }
    static let root = URL.applicationSupportDirectory.appendingPathComponent("Takes")
    var folder: URL { Self.root.appendingPathComponent(id.uuidString) }
    var dry: URL { folder.appendingPathComponent("Original.wav") }
    func monophonic(_ score: [Note]) -> Bool {
        let sorted=score.sorted{$0.start<$1.start}
        return zip(sorted,sorted.dropFirst()).allSatisfy{$0.0.end <= $0.1.start}
    }
    func valid(_ score: [Note]) -> Bool {
        score.count <= 2048 && ((glideMs ?? 0)==0 || monophonic(score)) && score.allSatisfy { $0.end <= seconds+0.000001 && $0.end-$0.start >= 0.01999 }
          && vpValid(score.map(\.c),Int32(score.count)) != 0
    }
    func save() throws {
        try JSONEncoder().encode(self).write(to: folder.appendingPathComponent("take.json"),options: .atomic)
    }
    static func load(_ folder: URL) throws -> Take {
        let t = try JSONDecoder().decode(Take.self,from: Data(contentsOf: folder.appendingPathComponent("take.json")))
        guard t.id.uuidString == folder.lastPathComponent, t.values.count == Int(vpCount()),
              t.seconds > 0, t.valid(t.notes), FileManager.default.fileExists(atPath:t.dry.path) else {
            throw Problem("This project is incomplete.")
        }
        return t
    }
}

enum Audio {
    static func pcm(_ rate: Double,_ channels: Int,_ bits: Int = 24) -> [String:Any] {
        [AVFormatIDKey:kAudioFormatLinearPCM, AVSampleRateKey:rate, AVNumberOfChannelsKey:channels,
         AVLinearPCMBitDepthKey:bits, AVLinearPCMIsFloatKey:false, AVLinearPCMIsBigEndianKey:false,
         AVLinearPCMIsNonInterleaved:false]
    }

    // Decode in small blocks. No complete uncompressed take is retained in RAM.
    static func ingest(_ url: URL, name: String, id: UUID = UUID()) throws -> Take {
        let scoped = url.startAccessingSecurityScopedResource()
        defer { if scoped { url.stopAccessingSecurityScopedResource() } }
        let file = try AVAudioFile(forReading:url)
        let format = file.processingFormat, rate = format.sampleRate
        let channels = Int(format.channelCount)
        guard (1...2).contains(channels), (8000...96000).contains(rate),
              file.length > 0, Double(file.length) <= 180.1*rate else {
            throw Problem("Choose a mono or stereo take up to 3 minutes, at 8–96 kHz.")
        }
        var take = Take(id:id,name:name,seconds:0,wave:Array(repeating:0,count:120))
        try FileManager.default.createDirectory(at:take.folder,withIntermediateDirectories:true)
        var success = false
        defer { if !success { try? FileManager.default.removeItem(at:take.folder) } }
        let out = try AVAudioFile(forWriting:take.dry,settings:pcm(rate,channels))
        guard let buf=AVAudioPCMBuffer(pcmFormat:format,frameCapacity:8192) else { throw Problem("Cannot decode this recording.") }
        var frames = 0
        while Int64(frames)<file.length {
            try file.read(into:buf,frameCount:UInt32(min(8192,file.length-Int64(frames))))
            let length = Int(buf.frameLength)
            if length == 0 { break }
            guard Double(frames+length)<=180.1*rate else { throw Problem("Choose a take under three minutes.") }
            for ch in 0..<channels {
                let samples=buf.floatChannelData![ch]
                for i in stride(from:0,to:length,by:8) {
                    let bin=min(119,(frames+i)*120/Int(file.length))
                    take.wave[bin]=max(take.wave[bin],min(1,abs(samples[i])))
                }
            }
            try out.write(from:buf)
            frames += length
        }
        take.seconds=Double(frames)/rate
        guard take.seconds >= 0.05 else { throw Problem("This take is too short. Try again.") }
        try take.save()
        success=true
        return take
    }

    struct Result {
        var url: URL
        var melody: [Note]
        var peak: Float
    }

    static func render(_ t: Take, progress: (Double)->Void = { _ in }) throws -> Result {
        let input=try AVAudioFile(forReading:t.dry)
        let format=input.processingFormat, rate=format.sampleRate
        let channels=Int(format.channelCount), length=Int(input.length)
        guard let engine=vpCreate(rate,t.values,t.notes.map(\.c),Int32(t.notes.count),t.glideMs ?? 0) else {
            throw Problem("Check the vocal and piano roll.")
        }
        defer { vpFree(engine) }
        let delay=Int(vpDelay(engine))
        let dir=URL.temporaryDirectory.appendingPathComponent("Mix-"+UUID().uuidString)
        try FileManager.default.createDirectory(at:dir,withIntermediateDirectories:true)
        var done=false
        defer { if !done { try? FileManager.default.removeItem(at:dir) } }
        let safe = String(t.name.prefix(40)).replacingOccurrences(of:"/",with:"-")
        let url=dir.appendingPathComponent(safe+" - Vocal.wav")
        let out=try AVAudioFile(forWriting:url,settings:pcm(rate,channels))
        let block=Int((rate/20).rounded())
        let buf=AVAudioPCMBuffer(pcmFormat:format,frameCapacity:UInt32(block))!
        var guide=[Note](), peak:Float=0
        for pos in stride(from:0,to:length+delay,by:block) {
            try Task.checkCancellation()
            let count=min(block,length+delay-pos)
            let read=max(0,min(count,length-pos))
            if read>0 {
                try input.read(into:buf,frameCount:UInt32(read))
                guard buf.frameLength==read else { throw Problem("The original recording is incomplete.") }
            }
            buf.frameLength=UInt32(count)
            let data=buf.floatChannelData!
            for c in 0..<channels { for i in read..<count { data[c][i]=0 } }
            let note=Int(vpProcess(engine,data[0],channels==2 ? data[1]:nil,Int32(count)))
            if (36...84).contains(note) && read>0 {
                let a=Double(pos)/rate, b=Double(pos+read)/rate
                if let n=guide.last, n.pitch==note, a-n.end<0.11 { guide[guide.count-1].end=b }
                else { guide.append(Note(start:max(a,guide.last?.end ?? 0),end:b,pitch:note)) }
            }
            let skip=min(count,max(0,delay-pos))
            if skip<count {
                for c in 0..<channels {
                    for i in skip..<count {
                        let v=data[c][i]
                        peak=max(peak,abs(v))
                        data[c][i-skip]=max(-1,min(1,v))
                    }
                }
                buf.frameLength=UInt32(count-skip)
                try out.write(from:buf)
            }
            if pos % (block*24)==0 { progress(Double(pos)/Double(length+delay)) }
        }
        // Match the browser's stable notes and leave room for consonants.
        guide=guide.filter{$0.end-$0.start>=0.09}
        for i in guide.indices {
            let previous=i>0 ? guide[i-1].end:0
            let next=i+1<guide.count ? guide[i+1].start:t.seconds
            guide[i].start=max(previous,guide[i].start-0.06)
            guide[i].end=min(next,guide[i].end+0.10)
        }
        done=true
        return Result(url:url,melody:guide,peak:peak)
    }
}
