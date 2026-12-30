# Status and roadmap

- [What works](#what-works)
- [Roadmap](#roadmap)

## What works

| Area       | Working                                                    | Missing |
|------------|------------------------------------------------------------|---------|
| Sprites    | SFF v1, SFF v2 (raw, RLE8, RLE5, LZ5, PNG8, PNG24, PNG32), ACT palettes | |
| Animation  | AIR with Clsn1/Clsn2, flips, scale, angle, additive and subtractive blend | |
| Characters | DEF, CNS, CMD, run and hop back, common triggers and state controllers, afterimages, PalFX/AllPalFX/BGPalFX, explods, helpers, projectiles, target controllers, reversals, trigger redirects, sound channels | Custom states: p2stateno uses the victim's own states, not the attacker's |
| Combat     | HitDef, hits, guarding, simple throws, falls, trips, ground bounce, air recovery, juggle points, hit priority, K.O., time over, Simul teams | |
| Stages     | Normal, parallax and animated BGs, shadows, reflections, vertical follow, zoom (zoomin, zoomout, startzoom) | |
| Sound      | SND effects, announcer and K.O. sounds, MP3/Ogg/WAV music for menus, stages and storyboards | MIDI, MOD and CD music |
| Interface  | Title, select, VS, options, rounds, lifebars, combo counter, FNT v1/v2 fonts | Survival co-op, Turns lifebar |
| Extras     | CPU opponent, CNS AI through AILevel, HD characters and stages (localcoord), intro and ending storyboards | HD screenpacks |

## Roadmap

- [x] Player movement
- [x] Hitbox and collision system
- [x] Sound effects
- [x] Character animations and scripting
- [x] Basic AI opponent
- [x] Classic title, character select and VS screens
- [x] Music
- [x] Helpers, projectiles and explods
- [x] Team and survival modes
- [x] Key configuration
- [x] HD characters and stages
- [x] Web build for the new engine
