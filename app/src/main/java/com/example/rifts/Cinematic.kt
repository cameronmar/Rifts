package com.example.rifts

import android.graphics.Color
import android.os.Handler
import android.os.Looper
import android.view.Gravity
import android.view.View
import android.widget.FrameLayout

// Cutscenes on screen (Renderer::cineCamera; Cameron, 22 Nov: "we also need to add some in-game
// cutscenes"). While a scene with camera shots is read, film bars slide in at the top and bottom, the
// HUD fades out of the way and the scene's lines read over the bottom bar; the engine's fades (to and
// from black or white) are drawn over the world. Everything sits under the dialogue panel, so the
// lines stay readable through a fade.
class Cinematic(
    private val root: FrameLayout,
    below: View,                         // the dialogue layer: the bars and fades go under it
    private val hud: View,
    private val state: () -> FloatArray, // {letterbox 0/1, fade 0..1, white 0/1}
    private val showing: () -> Boolean,  // the game is on screen (not a menu)
) {
    private val ctx = root.context
    private val top = View(ctx).apply { setBackgroundColor(Color.BLACK) }
    private val bottom = View(ctx).apply { setBackgroundColor(Color.BLACK) }
    private val fade = View(ctx).apply { setBackgroundColor(Color.BLACK); alpha = 0f }
    private val handler = Handler(Looper.getMainLooper())
    private var bars = 0f
    private var hudHidden = false

    init {
        val i = root.indexOfChild(below).coerceAtLeast(0)
        root.addView(fade, i, FrameLayout.LayoutParams(FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT))
        root.addView(top, i + 1, FrameLayout.LayoutParams(FrameLayout.LayoutParams.MATCH_PARENT, 0, Gravity.TOP))
        root.addView(bottom, i + 2, FrameLayout.LayoutParams(FrameLayout.LayoutParams.MATCH_PARENT, 0, Gravity.BOTTOM))
        for (v in listOf(fade, top, bottom)) { v.isClickable = false; v.isFocusable = false; v.visibility = View.GONE }
        handler.post(object : Runnable {
            override fun run() {
                tick()
                handler.postDelayed(this, 33)
            }
        })
    }

    private fun tick() {
        val s = try { state() } catch (e: Throwable) { floatArrayOf(0f, 0f, 0f) }
        val on = showing()
        val want = if (on && s[0] > 0.5f) 1f else 0f
        bars += (want - bars) * 0.18f
        if (kotlin.math.abs(want - bars) < 0.01f) bars = want
        val h = (root.height * 0.11f * bars).toInt()
        for (v in listOf(top, bottom)) {
            v.visibility = if (h > 0) View.VISIBLE else View.GONE
            val lp = v.layoutParams
            if (lp.height != h) { lp.height = h; v.layoutParams = lp }
        }
        // The HUD gives way to the shot (and comes back as the bars go).
        if (on && bars > 0f) { hud.alpha = 1f - bars; hudHidden = true }
        else if (hudHidden) { hud.alpha = 1f; hudHidden = false }
        val f = if (on) s[1] else 0f
        fade.visibility = if (f > 0.003f) View.VISIBLE else View.GONE
        fade.alpha = f
        fade.setBackgroundColor(if (s[2] > 0.5f) Color.WHITE else Color.BLACK)
    }
}
