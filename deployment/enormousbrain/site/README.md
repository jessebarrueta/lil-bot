# Enormous Brain website

This repository contains the main portfolio, its shared styles, the Janine page,
and their existing assets and downloads.

## Related projects

| Project | Repository and branch |
| --- | --- |
| Main website and Janine page | `enormousbrain/enormousbrain` |
| Lil-Bot and Robot Studio | `jessebarrueta/lil-bot`, `main` |
| Amp Playground and native plugins | `jessebarrueta/lil-bot`, `feat/amp-native-plugin` |
| Vocal Playground and Studio plugins | `jessebarrueta/lil-bot`, `feat/vocal-playground-studio` |
| Vocal Studio for iPhone | `jessebarrueta/lil-bot`, `feat/vocal-iphone` |
| Rover / Singing Friend | `jessebarrueta/singing-ai-friend`, `main` |
| Rover / Singing Friend backend | `jessebarrueta/talking-box`, `main` |
| Animation Studio | `jessebarrueta/animation-studio`, `studio/song-first` |

## Source recovery, December 6, 2026

The 198 source files recovered from `EnormousBrain_Vocal_Launch_Source_2026-12-06.zip`
were checked against production deployment `dpl_2A1KSQNajtdgJAF3ZGyPMUzVWdxu`.
Every file matched its deployment SHA-1. The source includes the December website
styling, Janine page, Amp feature, and Vocal feature immediately below Amp.
Earlier portfolio commits remain in this Git history, and source/build files
absent from the deployment snapshot have been retained.

The production website was published from static source. Its Vercel project-level
proxy routes are managed separately from `vercel.json`; in particular,
`/lil-bot/(.*)` points to `https://lil-bot.vercel.app/$1`. Do not replace those
routes or deploy a historical homepage while restoring this repository.

The historical webpack configuration is retained for provenance. Check its asset
copy list before using it for a new deployment: the published site also includes
`js/studio.js` and `sitemap.xml`.
