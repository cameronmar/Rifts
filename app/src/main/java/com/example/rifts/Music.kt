package com.example.rifts

import android.content.Context
import android.media.AudioAttributes
import android.media.MediaPlayer
import android.util.Log

// The music (res/raw/music_*.ogg, composed and rendered by tools/music/make_music.py).
// One track plays, looped; a change of track crossfades: the old one fades out while
// the new one fades in. MainActivity calls want(name) about every 30 ms with what
// fits (the start screen, the ground, a fight, ...) and tick() to move the fades.
// A fight's music holds a few seconds after the last enemy stops being a threat,
// so a lull between blows doesn't flip the music back and forth.
class Music(private val context: Context) {
    private class Voice(val name: String, val player: MediaPlayer) {
        var level = 0f      // current fade level 0..1
        var target = 1f
    }
    private val voices = ArrayList<Voice>()
    var volume = 0.6f
        set(v) { field = v; apply() }
    private var wanted: String? = null
    private var holdUntil = 0L
    private var pending: String? = null
    private var pendingSince = 0L
    private var paused = false

    fun want(name: String?) {
        val now = System.currentTimeMillis()
        val fight = name == "battle" || name == "boss"
        val current = wanted
        if (fight) holdUntil = now + 6000
        // Hold a fight's music through short lulls (but a boss may replace a battle at once).
        if (!fight && (current == "battle" || current == "boss") && now < holdUntil && name != null) return
        if (name == current) { pending = null; return }
        // Anything but a fight must be wanted for a moment first: while a zone loads the
        // ground can read wrong for a frame, and walking the camp's edge shouldn't flicker.
        if (!fight && name != null && current != null) {
            if (pending != name) { pending = name; pendingSince = now; return }
            if (now - pendingSince < 1500) return
        }
        pending = null
        wanted = name
        Log.i("RIFTS", "MUSIC: $current -> $name")
        for (v in voices) v.target = 0f
        if (name == null) return
        val again = voices.firstOrNull { it.name == name }
        if (again != null) { again.target = 1f; return }   // still fading out: bring it back
        val res = context.resources.getIdentifier("music_$name", "raw", context.packageName)
        if (res == 0) return
        val p = MediaPlayer.create(context, res,
            AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_GAME)
                .setContentType(AudioAttributes.CONTENT_TYPE_MUSIC).build(), 0) ?: return
        p.isLooping = true
        p.setVolume(0f, 0f)
        if (!paused) p.start()
        voices.add(Voice(name, p))
    }

    // dt in seconds. Fights fade in fast; everything else takes its time.
    fun tick(dt: Float) {
        val it = voices.iterator()
        while (it.hasNext()) {
            val v = it.next()
            val rate = when {
                v.target > v.level && (v.name == "battle" || v.name == "boss") -> dt / 0.8f
                v.target > v.level -> dt / 2.5f
                else -> dt / 2.0f
            }
            v.level = if (v.target > v.level) minOf(v.target, v.level + rate) else maxOf(v.target, v.level - rate)
            if (v.level <= 0f && v.target <= 0f) {
                try { v.player.stop() } catch (_: IllegalStateException) {}
                v.player.release()
                it.remove()
                continue
            }
            setVol(v)
        }
    }

    private fun setVol(v: Voice) {
        val g = volume * v.level * v.level   // a squared fade sounds even to the ear
        try { v.player.setVolume(g, g) } catch (_: IllegalStateException) {}
    }
    private fun apply() { for (v in voices) setVol(v) }

    fun pause() { paused = true; for (v in voices) try { if (v.player.isPlaying) v.player.pause() } catch (_: IllegalStateException) {} }
    fun resume() { paused = false; for (v in voices) try { v.player.start() } catch (_: IllegalStateException) {} }
}
