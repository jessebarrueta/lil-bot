# Amp Studio: next experiment

The concept collection lives at `/amps/` within Lil Bot's deployment, publicly routed through `enormousbrain.com/lil-bot/amps/`. It uses Jesse's supplied QUAD / DUO / SUB concept visualization. There are no amp sales, audio playback, or camera features on that page yet.

## First playable version

Use Robot Studio's cream, charcoal, and orange palette and direct controls, with a Three.js amp and a Web Audio signal chain. Start with a single QUAD model and a single approved guitar stem. Preserve a usable HTML control surface when WebGL is unavailable.

1. **Play a riff.** An explicit Play button resumes the AudioContext. Decode a self-hosted, seamless stem and loop at defined sample positions. Show track, artist, tempo, and loop length. Pause stops the source; navigating away releases audio resources. Never autoplay sound.
2. **Find a tone.** Two effect presets feed parallel wet paths. The orange slider crossfades between them; a clean comparison keeps the loop position. Smooth gain and filter changes, keep output headroom, and limit the output. Show which parameters actually change. A browser effect demo illustrates the idea; it does not claim to reproduce unbuilt physical amps.
3. **Try gestures.** Camera access is optional and explicitly enabled. Process frames locally, show the camera's status, and stop every track on disable or navigation. One/two/three fingers can request presets on the next downbeat after a confidence threshold and debounce. Every action has a keyboard/touch equivalent. No camera upload or recording.
4. **Find the song.** Every supplied stem maps to the real Spotify track URL. Spotify is the outbound full-song destination; the demo plays Jesse's supplied audio independently.

## Content needed before playback ships

- One dry guitar stem Jesse is comfortable publishing on the open web, including permission for any collaborators' contributions.
- Exact loop start/end, sample rate, BPM and time signature; a short lossless source can be converted into web delivery formats.
- The song title, artist credit, and Spotify track URL. Do not invent these or use streaming-platform audio as demo source material.
- Two starting effect presets and a simple approved model of QUAD.

Later: stem picker, tempo-synced effects, preset sharing, and additional DUO/SUB visual studies. No storefront or pricing is implied by the concept page.
