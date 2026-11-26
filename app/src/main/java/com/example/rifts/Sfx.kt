package com.example.rifts

import android.content.Context
import android.media.AudioAttributes
import android.media.SoundPool
import kotlin.math.sqrt
import kotlin.random.Random

// The game's sound effects (res/raw/sfx_*.wav, made by tools/sfx/make_sfx.py).
// The engine queues effects by id (Simulation::Sfx, same order as `engineIds`)
// with a gain and a pan when they happen somewhere in the world; MainActivity
// drains the queue and plays them here. Combat sounds get a little random
// pitch so repeats don't sound stamped out. Footsteps pick one of two takes.
class Sfx(context: Context) {
    private val pool = SoundPool.Builder()
        .setMaxStreams(16)
        .setAudioAttributes(AudioAttributes.Builder()
            .setUsage(AudioAttributes.USAGE_GAME)
            .setContentType(AudioAttributes.CONTENT_TYPE_SONIFICATION).build())
        .build()
    private val ids = HashMap<String, Int>()
    var volume = 1f

    // Simulation::Sfx order.
    private val engineIds = listOf("swing", "swing_heavy", "hit", "hit_heavy", "enemy_die", "hurt", "block", "parry",
        "dodge", "spell", "level_up", "quest", "coin",
        "swing_light", "swing_blunt", "swing_axe", "impact_blade", "impact_blunt", "impact_axe",
        "clang", "bow_release", "carbine", "carbine_charged", "chest_open", "door", "gate", "pick_rock",
        "harvest", "blip", "pickup", "menu_open", "menu_close", "error", "wolf_growl",
        "wolf_howl", "wolf_yelp", "dogs_bark", "kobold", "lizard_hiss", "orc_grunt", "beast_roar", "rift_open",
        "rift_close", "step_stubble", "step_grass", "step_dirt", "step_stone", "step_wood", "step_metal",
        "crumble",   // DIALOGUE_AND_STANDING: a soulless creature going to ash
        "body_thud") // cinematic combat B: a launched body slammed into the ground
    private val steps = listOf("stubble", "grass", "dirt", "stone", "wood", "metal")
    private val levels = mapOf("swing" to 0.55f, "swing_heavy" to 0.65f, "dodge" to 0.5f, "tap" to 0.4f, "quench" to 0.8f,
        "swing_light" to 0.5f, "swing_blunt" to 0.6f, "swing_axe" to 0.6f, "impact_blade" to 0.6f, "impact_blunt" to 0.7f,
        "impact_axe" to 0.65f, "blip" to 0.35f, "menu_open" to 0.35f, "menu_close" to 0.3f, "error" to 0.45f,
        "step" to 0.32f, "dogs_bark" to 0.5f, "wolf_howl" to 0.7f, "rift_open" to 1f, "rift_close" to 1f)
    private val varied = setOf("swing", "swing_heavy", "hit", "hit_heavy", "enemy_die", "hurt", "block", "parry", "dodge", "anvil", "anvil_dull",
        "swing_light", "swing_blunt", "swing_axe", "impact_blade", "impact_blunt", "impact_axe", "clang", "pick_rock",
        "wolf_growl", "wolf_yelp", "kobold", "lizard_hiss", "orc_grunt", "step", "body_thud")

    // name -> how many takes it has (tools/sfx/battle_sfx.py writes sfx_<name>, _2, _3).
    private val takes = HashMap<String, Int>()

    init {
        val all = engineIds.filter { !it.startsWith("step_") } +
            steps.flatMap { listOf("step_${it}0", "step_${it}1") } +
            listOf("anvil", "anvil_dull", "quench", "steel_down", "tap", "amb_wind", "amb_night",
                "loop_fire", "loop_engine", "loop_chute", "amb_insects",
                "approve", "disapprove", "interrupt", "collar_hum", "collar_crack")   // DIALOGUE_AND_STANDING
        for (n in all) {
            val res = context.resources.getIdentifier("sfx_$n", "raw", context.packageName)
            if (res != 0) ids[n] = pool.load(context, res, 1)
            for (k in 2..3) {
                val more = context.resources.getIdentifier("sfx_${n}_$k", "raw", context.packageName)
                if (more != 0) { ids["${n}_$k"] = pool.load(context, more, 1); takes[n] = k }
            }
        }
    }

    // pan: -1 left .. 1 right (equal power).
    fun play(name: String, gain: Float = 1f, pan: Float = 0f) {
        val step = name.startsWith("step_")
        val take = takes[name]?.let { Random.nextInt(it) + 1 } ?: 1
        val file = if (step) name + Random.nextInt(2) else if (take > 1) "${name}_$take" else name
        val id = ids[file] ?: return
        val kind = if (step) "step" else name
        val v = (levels[kind] ?: 0.8f) * gain * volume
        val l = v * sqrt((1f - pan) / 2f) * 1.414f
        val r = v * sqrt((1f + pan) / 2f) * 1.414f
        val rate = if (kind in varied) 0.93f + Random.nextFloat() * 0.14f else 1f
        pool.play(id, l.coerceIn(0f, 1f), r.coerceIn(0f, 1f), 1, 0, rate)
    }

    // An engine entry: id | gain << 8 | pan << 16 (Simulation::pushSfx).
    fun playEngine(packed: Int) {
        val name = engineIds.getOrNull(packed and 255) ?: return
        if (packed shr 8 == 0) { play(name); return }   // a plain id (the UI's own calls)
        val gain = ((packed shr 8) and 255) / 255f
        val pan = ((packed shr 16) and 255) / 127.5f - 1f
        play(name, gain, pan)
    }

    // One ambient bed at a time, quiet under everything: "amb_night" (the
    // prologue's midnight farm), "amb_wind" (the steppe, the wilds), or null.
    private var ambientName: String? = null
    private var ambientStream = 0
    var ambientLevel = 0.22f
    fun ambient(name: String?) {
        if (name == ambientName) return
        if (ambientStream != 0) pool.stop(ambientStream)
        ambientStream = 0
        ambientName = name
        val id = name?.let { ids[it] } ?: return
        ambientStream = pool.play(id, ambientLevel * volume, ambientLevel * volume, 0, -1, 1f)
        if (ambientStream == 0) ambientName = null   // not loaded yet: try again next time
    }

    // Looped sounds in the world (Renderer::updateSoundWorld): the nearest fire, the
    // header's engine, silo seven's chute (gain, pan each), and the night insects.
    private val loopNames = listOf("loop_fire", "loop_engine", "loop_chute")
    private val loopLevel = mapOf("loop_fire" to 0.45f, "loop_engine" to 0.5f, "loop_chute" to 0.35f, "amb_insects" to 0.18f)
    private val loopStreams = HashMap<String, Int>()
    fun loops(v: FloatArray?, on: Boolean) {
        if (v == null || v.size < 7) return
        for ((i, n) in loopNames.withIndex()) setLoop(n, if (on) v[i * 2] else 0f, v[i * 2 + 1])
        setLoop("amb_insects", if (on) v[6] else 0f, 0f)
    }
    private fun setLoop(name: String, gain: Float, pan: Float) {
        val stream = loopStreams[name] ?: 0
        if (gain < 0.01f) {
            if (stream != 0) { pool.stop(stream); loopStreams.remove(name); android.util.Log.i("RIFTS", "SFX: loop off $name") }
            return
        }
        val v = (loopLevel[name] ?: 0.4f) * gain * volume
        val l = (v * sqrt((1f - pan) / 2f) * 1.414f).coerceIn(0f, 1f)
        val r = (v * sqrt((1f + pan) / 2f) * 1.414f).coerceIn(0f, 1f)
        if (stream == 0) {
            val id = ids[name] ?: return
            val s = pool.play(id, l, r, 0, -1, 1f)
            if (s != 0) { loopStreams[name] = s; android.util.Log.i("RIFTS", "SFX: loop on $name") }
        } else pool.setVolume(stream, l, r)
    }

    fun pause() = pool.autoPause()
    fun resume() = pool.autoResume()
}
