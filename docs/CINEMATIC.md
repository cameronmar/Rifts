# Cinematic combat

Cameron (21 Nov 2026): "our animations stick to real life, they are not cinematic. We need cinematic animations
like Solo Leveling's game or Final Fantasy that catch the eye."

The clips stay true to fencing (the style scripts in tools/warden). The look comes from layers on top of them.

## A. The cinematic layer: built, greatsword, short sword and twin blades

These clips are covered: `gs_`, `mt_`, `zw_`, `sp_`, `ss_` and `tb_` (`Simulation::cineClip`). Other weapons are unchanged.

- **Timing** (`Simulation::cineWarp`). The pose is drawn at a warped clip time. The clip's own time is untouched, so events, parries, chains and damage keep their times.
  - **Wind-up** (0 to the first `hit_open`): 62% of the way to the chamber in the first 45%, a held breath to 74% at 85%, then the snap into the cut.
    - The effect fades out when the wind-up is shorter than 0.37 s, and is gone below 0.12 s (chained cuts).
  - **Hit window** (`hit_open`..last `hit_close`): unchanged.
  - **Follow-through**: 55% of the recovery in its first 22%, then a slow settle.
  - **Fixed points**: the clip's start, the hit window and the clip's end. The blade trace, root motion and crossfades use the same warp, so the blade still hits what it's seen to hit.
- **Hit freeze.** The world runs at 3% speed for 65 ms, or 110 ms on a knockback blow.
  - It happens once per blow, however many enemies the blow cuts through.
  - The camera's jolt runs in real time.
- **Slow motion.** The last enemy falls at 30% speed for 0.7 s, easing back to full speed. A heavy blow's kill gets 0.25 s.
- **Camera.** A shake that dies away (strength squared) and a punch in toward the player of up to 9%.
- **Slash.**
  - On each blow: a crescent of light across it, a ring bursting out and a short flash (`SpellFx::slashCrescent`).
  - The blade trails last 0.3 s (0.24 before). They are brighter, and their hot edge runs past the tip.
  - The twin blades' left blade leaves its own trail.
- **Debug:** `am broadcast -a com.example.rifts.DEBUG --ez cine false` turns all of this off to compare.

## Next

- **B, enemy reactions:** stagger, knockback, launch, slam-down, with effects on the ground.
- **C, showpiece moves:** dash-strike, leaping slam, spinning cleave and an air combo for each weapon, on held presses and skills. Also bigger trunk twist and lunges in the combos.
- **D, skill and ultimate moments:** a short camera cut-in, a screen flash and the weapon glowing.
