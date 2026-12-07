# Enormous Brain website recovery — December 6, 2026

The full website source is in [../site/](../site/). This includes the portfolio,
shared studio styling, Janine page, Amp Playground feature, and Vocal Playground
feature immediately below Amp.

The canonical repository is https://github.com/enormousbrain/enormousbrain.
Its GitHub integration returned `403 Resource not accessible by integration`
when writing. This dedicated branch in `jessebarrueta/lil-bot` preserves the
work remotely without changing the deployed site or other development branches.

## Verification and history

- All 198 recovered deployment files matched the SHA-1 source hashes of production
  deployment `dpl_2A1KSQNajtdgJAF3ZGyPMUzVWdxu` before committing.
- `production-source-manifest.json` records the complete deployment inventory.
- Git normalizes line endings for text files according to the original repository's
  `.gitattributes`; the original deployment hashes are retained separately.
- The website source commit is `ae89c90d7982c81411e2cd2a82a8a0c871ab6611`.
- `enormousbrain-history-2026-12-06.bundle` contains the complete website history,
  including the earlier portfolio commits and the recovered production commit.
- The bundle passed `git bundle verify`.
- Bundle SHA-256: `d627e669231b1d7a1f28ecbd41cfb1ce1b75a2e18e50021247782878d4310ad1`.

## Restore the original repository

Download the bundle from this directory, then:

```sh
git clone --branch sync/production-2026-12-06 enormousbrain-history-2026-12-06.bundle enormousbrain-restored
cd enormousbrain-restored
git remote set-url origin https://github.com/enormousbrain/enormousbrain.git
git fetch origin
git log --oneline HEAD..origin/main
```

Once canonical repository write access is available and any newer remote work has
been reconciled, `git push origin HEAD:main` can publish the recovered history.
Use a normal push; do not force-push over another session.

See [the repository map](../site/README.md#related-projects) for the robot,
Amp, Vocal, iPhone, Rover, backend, and Animation Studio repositories and branches.
The Amp/Vocal/iPhone work was already committed on its respective remote feature
branches during this audit. Those feature branches have not been merged here.
