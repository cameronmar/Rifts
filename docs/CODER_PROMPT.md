# Free Ground (Rifts): Coder Brief

*15 Nov 2026. This file supersedes DIRECTION.md (Unreal plan dropped) and DEV_BRIEF.md (stale). DEMO.md stays the record of what's built.*

## Decisions

- **Custom engine.** No Unreal, no Unity. Keep the C++ core and the Kotlin shell.
- **Platforms:** phones and PC first.
- **Full 3D.** RIFTS_2.5D_ART_DIRECTION.md is retired.
- **Camera is a player choice:**
  - Top-down: the performance mode, and the default on weaker phones.
  - Close third person: stronger phones and PC.
  - Full-body first person: stabilised. Big moves (dodges, heavy attacks, finishers) cut to third person and back.
- **Band battles are top-down only.** PvP can be first or third person.
- **Cutscenes run in engine** on a timeline player (camera tracks, animation, dialogue, audio, fades). No pre-rendered video.
- **AI-video trailers** are final polish, done as required.
- **Distance LOD:** far terrain and props drop to cheap low-detail versions or impostors. Only what's near the camera renders at full detail.

## Hygiene first

- Work only in `C:\dev\Future Foundries\Android apps\Rifts`. The copies in `C:\dev\Rifts` and `AndroidStudioProjects\Rifts` are old.
- Never copy `meshy.env` (the Meshy API key) into this repo.
- Don't commit or push until Cameron asks.
- **Canon fix in StoryData.h:** two lines say "charged jade". Modern rounds are **mana-steel cores in a ward jacket**. Jade is early history only.
- **Fix in DEMO.md:** it says Meshy only rigs two-legged models. That's wrong: Meshy has a "Quadruped Dog" rig. The Regal Beasts stay four-legged.

## Priorities

### 1. Foundation
1. Repo hygiene and the canon fixes above.
2. Port the GLES3 renderer behind bgfx (decided 15 Nov). bgfx is BSD 2-Clause: ship its licence text in the credits.
3. Performance: Eden runs at 34-45 fps now. Target a steady 60 on PC and mid-range phones, and 30 minimum on low-end phones in top-down. Add distance LOD and profile before optimising.

### 2. Play and look
1. The three camera modes, with a settings toggle and auto-switching.
2. Combat feel: hit-stop, impact, recovery frames, plus clear enemy roles (rusher, shield, ranged, caster, brute).
3. The cutscene timeline player.
4. Regal Beast animation on the quadruped rig. They don't move yet.
5. First-person polish.

### 3. Content loop
1. Freeing slave camps.
2. Legendaries that change moves, not just stats.
3. Rift runs.
4. **Living in Eden** (see below).
5. Act 2, plus an in-engine editor for placing quests and scenes.
6. Balance passes.

### 4. PC
- SDL3 desktop layer, keyboard and mouse, controller support, and in-engine UI to replace the Kotlin UI on PC.

### 5. Online
- Bands, PvP, player shops and village visits.

### 6. Final polish
- Trailers, store assets, accessibility.

## Living in Eden (free play)

Full spec: Systems Design doc, section "Living in Eden". Start this after the camera and combat-feel work.

1. **The free-play flag.** It's set when the collar breaks. Main-quest stages only advance when the player pursues them. The world waits.
2. **Guilds.** Guild data and a daily job board, starting with the Free Forge and the Wayfarers' Lodge. Five ranks each, built on OrderSystem/Settlement. Guild names are provisional.
3. **Property and shop ownership, plus the counter view:**
   - A fixed first-person camera on the desk that shows only the player's hands.
   - A customer queue (NPCs now, players later).
   - The sale screen: dialogue options (pitch, haggle, upsell, refuse), an inventory panel, and a haggle patience meter.
   - Repair and reforge minigames built on ForgeCraft/SmithingSystem. Reforge is harder and can fail.
   - About five first-person hand clips: rest, offer, take coin, inspect, hammer.
   - A hired clerk runs the shop when the player leaves the counter.
4. **Regional prices** in ShopSystem: supply and demand, price caps and recovery, and money sinks (rent, repairs, taxes, guild fees).
5. **Caravans and trade routes:** auto rules (sell above a price, keep a minimum stock) or manual management.
6. **The Settlement tab:**
   - Land purchase gated by standing with whoever controls the land.
   - Building levels (reuse Camp.h).
   - Staffing.
   - A ledger of profit and loss.
7. **Online player shops and village visits.** Leave these until the online stage.

Keep a shop day to about 10 minutes so it fits a phone session.

## Story

- Story content lives in `docs/STORYBOARD.md` (the master: seven acts, every scene and line) and `docs/story/` (the Broker and Skarn, companions, romances, side quests, banter, NPC chatter, the Expansion Plan). Section 5 of the storyboard is your story task list.

## How to work

- Ask Cameron before deleting files or making big structural changes.
- Update DEMO.md as features land.
