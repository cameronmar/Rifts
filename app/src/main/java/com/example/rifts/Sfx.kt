package com.example.rifts

import android.content.Context
import android.media.AudioAttributes
import android.media.SoundPool
import kotlin.random.Random

// The game's sound effects (res/raw/sfx_*.wav, made by tools/sfx/make_sfx.py).
// The engine queues effects by id (Renderer::Sfx, same order as `engineIds`);
// MainActivity drains the queue and plays them here. Combat sounds get a
// little random pitch so repeats don't sound stamped out.
class Sfx(context: Context) {
    private val pool = SoundPool.Builder()
        .setMaxStreams(10)
        .setAudioAttributes(AudioAttributes.Builder()
            .setUsage(AudioAttributes.USAGE_GAME)
            .setContentType(AudioAttributes.CONTENT_TYPE_SONIFICATION).build())
        .build()
    private val ids = HashMap<String, Int>()
    var volume = 1f

    // Renderer::Sfx order.
    private val engineIds = listOf("swing", "swing_heavy", "hit", "hit_heavy", "enemy_die", "hurt", "block", "parry",
        "dodge", "spell", "level_up", "quest", "coin")
    private val levels = mapOf("swing" to 0.55f, "swing_heavy" to 0.65f, "dodge" to 0.5f, "tap" to 0.4f, "quench" to 0.8f)
    private val varied = setOf("swing", "swing_heavy", "hit", "hit_heavy", "enemy_die", "hurt", "block", "dodge", "anvil", "anvil_dull")

    init {
        val all = engineIds + listOf("anvil", "anvil_dull", "quench", "steel_down", "tap", "amb_wind", "amb_night")
        for (n in all) {
            val res = context.resources.getIdentifier("sfx_$n", "raw", context.packageName)
            if (res != 0) ids[n] = pool.load(context, res, 1)
        }
    }

    fun play(name: String, gain: Float = 1f) {
        val id = ids[name] ?: return
        val v = (levels[name] ?: 0.8f) * gain * volume
        val rate = if (name in varied) 0.93f + Random.nextFloat() * 0.14f else 1f
        pool.play(id, v, v, 1, 0, rate)
    }

    fun playEngine(id: Int) { engineIds.getOrNull(id)?.let { play(it) } }

    // One ambient loop at a time, quiet under everything: "amb_night" (the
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
    fun pause() = pool.autoPause()
    fun resume() = pool.autoResume()
}
