# Vocal Playground Studio for iPhone

Standalone studio alpha for iOS 17 or later. Uses the same C++ tuning, synth
and vocoder as the Logic plug-in. There are no third-party build dependencies.

## Run on your iPhone

Open Vocal.xcodeproj on your Mac in Xcode 16 or newer with support for your
phone's iOS version. In the Vocal target, under Signing & Capabilities,
select your development team and keep automatic signing enabled. Connect and
select the iPhone as the run destination, follow any pairing and Developer
Mode prompts, and press Command-R.

This project uses com.enormousbrain.vocalplayground.ios. The simulator needs
no signing team. Installing through TestFlight requires an App Store Connect
record, an iOS distribution build and a TestFlight upload.

## Record and edit

- Takes offers Record, Files and a sample from The First Part by Jesse from
  the Future. Record requests microphone permission and stores a dry mono
  take. Keep the app in the foreground. Stop saves it and opens Sound.
- Files accepts audio readable by AVFoundation, including WAV and M4A.
  Mono and stereo, 8–96 kHz, up to three minutes. The app stores a 24-bit
  WAV copy. Imported files remain untouched.
- Sound has five presets, tuning and early-note anchoring, a synth and a
  vocoder. With the vocoder at 100% blend you hear it alone. Lower the
  blend to hear the tuned lead too. Play renders changes on demand.
- Notes edits the vocoder melody. Trace melody and C major replace the score.
  Undo restores earlier notes. Tap to draw or edit. The grid uses seconds.
  Open the ellipsis menu to import notes saved in the browser.
  The recording and score keep the same timing on export.
- Share opens the system share sheet. Use Save to Files or AirDrop for a
  processed 24-bit WAV, dry WAV or notes JSON. The notes open in the browser
  studio or in the Logic plug-in through Import JSON.

## Storage and limitations

Each project saves locally after import and after changes. The app performs
no upload and needs no account. Device backups and destinations you choose
in Files or Share are subject to your device settings. Removing the app
can remove its local projects. Export important work first.

Effects render after recording. There is no monitoring through effects,
background recording, or AUv3 extension. Trace approximates sung notes.
A roll rest mutes the vocoder. At full blend a rest is silent. Output above
full scale clips on export. Lower Output if the playback bar warns of clipping.

The demo stem and artwork remain the artist's property. Use your own dry
recordings for your releases.
