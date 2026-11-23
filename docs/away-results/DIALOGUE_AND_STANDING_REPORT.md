# Dialogue and Standing: build report

Branch `dialogue-standing` (from `gameplay-upgrade-1`), 24 Nov 2026. Brief: `docs/story/DIALOGUE_AND_STANDING.md` v3.
Not merged, not pushed.

## What works now

| § | Brief | State |
|---|---|---|
| 1 | 2–4 responses, vertical list, traits, size, conditions, effects, overrides | Done. Responses carry traits, size, flags, items, faction moves and per-NPC overrides |
| 1 | No farming | Done. Each choice point fires once per character (id = speaker + line, or a writer-set id) |
| 1 | Hidden vs locked | Done. Ordinary responses that fail are hidden; blue/red ones show greyed with a lock and the score they need |
| 2 | Seven traits, taste table, starting tastes | Done, all 14 NPCs as written. Minor NPCs use the farmer / merchant / guard / freed-captive templates |
| 3 | Scores −100..+100, no drift, starts, witnesses at half | Done |
| 3 | "Haska approves" lines in the band colour after the change | Done, under the box (or floating briefly if the scene closes) |
| 3 | Bands: Green / White / Amber / Red | Done: Amber gets a curt idle line; Red refuses everything except "Why don't you like me?", which gives the reason and an amends task. Finishing it sets −40 |
| 3 | Red exceptions | Main-story NPCs still play their story lines (no side quests from them at Red). Enemies never refuse |
| 4 | Six factions, quarter rule, direct moves | Done. Market prices and "barred at Red" are wired, but no zone belongs to a faction yet (see decisions) |
| 5 | Mercy and Iron, blue/red responses with thresholds, boss verdicts, reputation | Done in the rules. Boss verdicts have an API (`StoryDirector::bossVerdict`) but no boss asks the question yet |
| 6 | Interrupts, ~3 s, blue left / red right | Done. Two DRAFT ones in Act 1 (below) |
| 7 | Tagged options | Done: `[Farmer]`, order, origin, resistance rank (Unchained… Banner), `[Council: Green]`. Companion-only options use `ifFlag "party:Grell"` (no party system yet) |
| 8 | Mary's order flags kept apart | Done. The order-test choices carry no traits, so nothing reacts to them |
| 9 | Loyalty and the last battle | Rules and tests only (fates, roles, Muster). Act 7 doesn't exist yet |
| 10 | Gifts and favours | Done. Any known NPC's last line offers "Give a gift" and "Any small jobs?". A favour = clear three creatures, +2, once a day |
| 11 | Soul rule, ash piles | Done in code: soulless kills crumble after their death clip into a pile; LOOT on the action button; 2 minutes, then it blows away. **Not yet seen on the phone** |
| 12 | Dialogue box | Vertical list, band-coloured names, white/blue/red text, muted-gold tags. Android text is already vector-sharp; the frames are the existing textured 9-patch art |
| 13 | Audio | New synthesised sounds: crumble, approve, disapprove, interrupt, collar hum, collar crack (`make_sfx.py standing`, credited). Voices not started (see open items) |
| 14 | Data | `Standing.h` (rules + NPC table), `StoryChoice`/`StoryBeat` fields, save inside the story flags |

## Content touched

- Tagged: Vell's "What are you, child?" and "stay or go", Mary's thread. Witnesses set (Ardan, Haska).
- DRAFT, new: the Collar-Smith's "So. What happens to me now?" with a blue response (a mana stone) and a red one (3 steel), Act 1 threshold 10.
- DRAFT interrupts: "Help them over" (blue, the camp raid's gap, Mary watching) and "Hit him first" (red, Skarn at the Pens; Skarn approves).
- The collar-break lines now play the hum and the crack.
- Every DRAFT line is marked in `StoryData.h` / `StoryDirector.h` for the rewrite.

## Decisions I made (check these)

1. **The faction rule for witnesses.** "The witness rule doesn't apply" read as: only the NPC spoken to (and overrides) moves their faction; witnesses' half-changes don't.
2. **Mercy/Iron once per response.** Kind + Honest gives Mercy once, not twice.
3. **No faction owns a zone yet.** The camp market is the resistance's, and the player's town is Free Ground, so tying them to the Council (Amber at start) would have raised prices and blocked founding in Act 1. The hook (`Standing::zoneFaction`) is ready for Havenmere and the other Free Cities.
4. **Amends ask for things the game drops** (iron, steel, mana stones, parts), so a Red NPC can always be won back. Food, sweets, seeds and thread are in the gift tables but nothing drops them yet.
5. **Souls:** humans, Earth wolves and the Ironblood leave bodies. Fallen and angelic hosts also kept as bodies until the story says otherwise. Cael'haran crumble (born soulless). Bodies still vanish after the death clip as before; only the crumble is new.
6. **Dungeon halls keep their walk-over drops** (DUNGEON_HALLS design); ash piles are for the open world.

## Tested

- `tools/tests/host.sh`: the standing rules (bands, tastes, witnesses, quarter rule, no farming, gifts, favours, amends, verdicts, reputation, last battle, save). All pass.
- `tools/tests/host.sh dialogue` (new): drives StoryDirector on the PC through Vell's choice, the gift menu, Red refusal and amends with Tamsin, and Haska at Red. All pass.
- Phone (fresh character, `no_save`): Vell's choice shows as a vertical list; picking "I'm staying" showed "Mother Vell approves / Haska approves" in white and "Ardan approves" in amber. `--es live standing` printed the ledger. The user's save compared byte-identical afterwards.
- Fixed after the phone test: response text sat on the frame's end cap (more padding). Rebuilt, not re-checked on the phone.

## Debug aids

- `am broadcast -a com.example.rifts.DEBUG --es live standing`: prints the ledger.
- `--es live "standing Haska=-60"`, `"standing council=30"`, `"standing mercy=40"`: set a score.
- `--es live giftkit`: 5 iron, 5 steel, 3 mana stones, 5 parts to give away.
- Writers' conditions: `ifFlag "green:Haska"`, `"amber:council"`, `"mercy:25"`, `"iron:10"`.

## Not done

- Voices (§13): needs the provider chosen and its licence checked (open item 10), and the voice design notes (item 9). The engine work (SoLoud/miniaudio, buses, ducking) waits for that.
- Companions leaving the party at Red: there's no party system yet.
- The boss kill / trial / collar question, the collar wall count, and the cold variants of story scenes: content.
- Rewriting the STORYBOARD lines to fit the system.
- Seeing an ash pile on the phone.

The brief's open items 1–10 are all still open.
