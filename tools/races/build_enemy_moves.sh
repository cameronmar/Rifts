#!/bin/bash
# Each race's own moves and the fighting footwork (docs/ENEMY_AI.md), from
# tools/races/enemy_moves.glb: Meshy library actions 127 382 402 99 221 220 213 105
# 20 525 526 (and others unused) on a Meshy rig of the orc, 21 Nov 2026.
set -e
cd "$(dirname "$0")/../.."
export SRC=tools/races/enemy_moves.glb
LOCO="Walk_Fight_Back Cautious_Crouch_Walk_Left Cautious_Crouch_Walk_Right"
CLIPS="Shield_Push_Left Charged_Upward_Slash Reaping_Swing Triple_Combo_Attack $LOCO" tools/races/add_enemy_clips.sh game/orc_footsoldier.glb game/orc_captain.glb
CLIPS="Charged_Ground_Slam Jump_and_Slam_Back_Down $LOCO" tools/races/add_enemy_clips.sh game/frost_troll.glb
CLIPS="Run_and_Leap Triple_Combo_Attack $LOCO" tools/races/add_enemy_clips.sh game/bouda.glb hero/bouda.glb game/kobold.glb game/werewolf.glb
CLIPS="Leg_Sweep Triple_Combo_Attack $LOCO" tools/races/add_enemy_clips.sh game/lizardman.glb game/bog_lizard.glb
CLIPS="Reaping_Swing Charged_Upward_Slash Triple_Combo_Attack $LOCO" tools/races/add_enemy_clips.sh game/fallen.glb game/sythael.glb
