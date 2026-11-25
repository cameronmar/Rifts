# Sound credits

Every sound in the game is listed here with where it came from and its licence. Nothing goes in without a
clear licence.

## Made for Rifts (all of them, as of 23 Nov 2026)

Every file in `app/src/main/res/raw/sfx_*.wav` is synthesised from scratch by `tools/sfx/make_sfx.py` (noise,
pitched sweeps, inharmonic partials and formant filters). No samples, recordings or third-party libraries are
used, so there is nothing to attribute. They are the project's own work.

| Group | Files | Made by |
|---|---|---|
| Combat (original set) | swing, swing_heavy, enemy_die, hurt, dodge, spell | `python tools/sfx/make_sfx.py` |
| Battle, second pass (26 Nov 2026; three takes each: name, name_2, name_3) | hit, hit_heavy, impact_blade, impact_blunt, impact_axe, parry, clang, block | `python tools/sfx/battle_sfx.py` |
| Forge | anvil, anvil_dull, quench, steel_down | same |
| Rewards and UI | quest, level_up, coin, tap | same |
| Ambience beds | amb_wind, amb_night | same |
| Footsteps (two takes each) | step_stubble0/1, step_grass0/1, step_dirt0/1, step_stone0/1, step_wood0/1, step_metal0/1 | `python tools/sfx/make_sfx.py extras` |
| Weapons by class | swing_light, swing_blunt, swing_axe, bow_release, carbine, carbine_charged | same |
| Things you use | chest_open, door, gate, pick_rock, harvest, blip, pickup | same |
| UI | menu_open, menu_close, error | same |
| Creatures | wolf_growl, wolf_howl, wolf_yelp, dogs_bark, kobold, lizard_hiss, orc_grunt, beast_roar | same |
| The prologue | rift_open, rift_close, loop_engine (the header), loop_chute (silo seven's grain chute) | same |
| World loops | loop_fire (camp fires), amb_insects (night insects) | same |
| Dialogue standing (docs/story/DIALOGUE_AND_STANDING.md) | crumble (a soulless creature to ash), approve, disapprove, interrupt (the timed prompt), collar_hum, collar_crack | `python tools/sfx/make_sfx.py standing` |

## Music (26 Nov 2026)

Every file in `app/src/main/res/raw/music_*.ogg` is composed and synthesised from scratch by
`tools/music/make_music.py` (melodies and chords written in the script, rendered by its own synth: saws,
formants, additive plucks and drums, convolution reverb). No samples or third-party material.

| Track | Plays | Made by |
|---|---|---|
| music_title | the start screen and the character creator | `python tools/music/make_music.py title` |
| music_night | the prologue's farm at midnight | `... night` |
| music_steppe | the steppe and the wilds | `... steppe` |
| music_camp | near the Horizon Camp's fire | `... camp` |
| music_dungeon | silo seven and the dungeon halls | `... dungeon` |
| music_battle | a fight, once an enemy has noticed you | `... battle` |
| music_boss | a captain or stronger, or a story boss | `... boss` |

These are placeholder-quality originals: a composed or licensed score can replace any file with the same name.

Licence: project-owned (Future Foundries). Free to change or replace.

## Third-party sources

None yet. If a CC0 sound is ever added (Kenney, OpenGameArt, Freesound), list it here with its file name, the
source URL, the author and the licence before it ships.
