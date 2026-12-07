#if targetEnvironment(simulator)
import AVFoundation
import SwiftUI

@MainActor func verify(_ s:Studio) async {
    let report=URL.documentsDirectory.appendingPathComponent("report")
    func mark(_ text:String) {try? Data(text.utf8).write(to:report,options:.atomic)}
    func check(_ value:Bool,_ msg:String)throws { if !value { throw Problem(msg) } }
    var stage="AAC fixture"
    do {
        mark("Takes")
        try check(cover != nil,"Bundled artwork")
        let mono=URL.temporaryDirectory.appendingPathComponent("Voice Memo.m4a")
        do {
            let aac=try AVAudioFile(forWriting:mono,settings:[
                AVFormatIDKey:kAudioFormatMPEG4AAC,AVSampleRateKey:44100,AVNumberOfChannelsKey:1,AVEncoderBitRateKey:64000])
            let samples=AVAudioPCMBuffer(pcmFormat:aac.processingFormat,frameCapacity:44100)!
            samples.frameLength=44100
            for i in 0..<44100 { samples.floatChannelData![0][i]=Float(0.1*sin(Double(i)*0.03)) }
            try aac.write(from:samples)
        }
        stage="Mono import"
        let memo=try Audio.ingest(mono,name:"Voice Memo")
        try check(abs(memo.seconds-1)<0.1,"M4A import")
        stage="Mono render"
        let memoMix=try Audio.render(memo)
        let memoFile=try AVAudioFile(forReading:memoMix.url)
        try check(memoFile.fileFormat.channelCount==1 && memoMix.peak>0.01,"Mono export")
        try FileManager.default.removeItem(at:memo.folder)
        try await Task.sleep(for:.seconds(4))
        let url=Bundle.main.url(forResource:"the-first-part-dry-vocal", withExtension:"wav")!
        stage="Stereo import"
        let t=try Audio.ingest(url,name:"The First Part")
        try s.reload(); s.select(t);s.set(25,1);s.section=1
        mark("Sound")
        stage="Follow render"
        let follow=s.take!
        let r=try await Task.detached{try Audio.render(follow)}.value
        try check(r.peak>0.01 && r.peak<=1 && r.melody.count>10,"Follow/trace")
        s.score(r.melody)
        try check(s.take!.notes.count==r.melody.count,"Trace")
        let chord=[48,52,55].map{Note(start:0,end:2,pitch:$0)}
        s.score(chord);s.section=2
        let loaded=try Take.load(t.folder)
        try check(loaded.notes==chord && loaded.values[25]==2,"Recall")
        try check(!loaded.valid(chord+chord),"Overlap validation")
        mark("Roll")
        stage="Chord render"
        let mixed=try await Task.detached{try Audio.render(loaded)}.value
        let audio=try AVAudioFile(forReading:mixed.url)
        let source=try AVAudioFile(forReading:url)
        try check(audio.length==source.length && audio.fileFormat.channelCount==2,"Stereo length")
        try check(audio.fileFormat.streamDescription.pointee.mBitsPerChannel==24,"Bit depth")
        let buf=AVAudioPCMBuffer(pcmFormat:audio.processingFormat,frameCapacity:4096)!
        audio.framePosition=144000
        try audio.read(into:buf)
        try check(mixed.peak>0.01 && (0..<4096).allSatisfy{abs(buf.floatChannelData![0][$0])<0.00001},"Chord rest")
        stage="Compare"
        s.result=mixed;s.togglePlay()
        try await Task.sleep(for:.seconds(1))
        try check(s.playing && s.seconds>0,"Playback")
        s.compare()
        try check(s.original && s.playing,"Compare")
        s.stop()
        let exchange=try JSONEncoder().encode(NotesFile(notes:loaded.notes))
        let notesBack=try JSONDecoder().decode(NotesFile.self,from:exchange)
        try check(notesBack.version==1 && notesBack.notes==chord,"JSON interchange")
        try await Task.sleep(for:.seconds(2))
        mark("PASS • \(r.melody.count) traced notes, chord, recall, 24-bit aligned WAV, playback and compare")
    } catch { mark("FAIL "+stage+" "+String(reflecting:error)+" "+error.localizedDescription) }
}
#endif
