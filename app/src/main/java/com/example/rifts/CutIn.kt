package com.example.rifts

import android.content.Context
import android.graphics.Color
import android.graphics.Typeface
import android.view.Gravity
import android.view.View
import android.view.animation.AccelerateInterpolator
import android.view.animation.DecelerateInterpolator
import android.widget.FrameLayout
import android.widget.TextView
import androidx.core.content.res.ResourcesCompat

// The cinematic skills' cut-in (docs/CINEMATIC.md, D): as an ultimate begins, the screen flashes
// and the skill's name sweeps across on the gold plaque, tilted, while the engine holds the world
// and brings the camera in close; as its blows land, the screen flashes again. The engine queues
// cues (Simulation::cineCue): a name shows the banner and a flash, "!" a flash alone.
// Takes no touches: the fight goes on under it.
class CutIn(context: Context) {
    private val ctx = context
    private val dp = context.resources.displayMetrics.density
    private fun px(v: Int) = (v * dp).toInt()

    private val flash = View(context).apply { setBackgroundColor(Color.WHITE); alpha = 0f }
    private val band = FrameLayout(context).apply {
        setBackgroundResource(R.drawable.ui_title_plaque)
        rotation = -6f
        alpha = 0f
    }
    private val name = TextView(context).apply {
        textSize = 30f
        setTextColor(Color.rgb(250, 226, 160))
        gravity = Gravity.CENTER
        typeface = ResourcesCompat.getFont(ctx, R.font.cinzel) ?: Typeface.DEFAULT_BOLD
        letterSpacing = 0.12f
        setShadowLayer(8f * dp, 0f, 2f * dp, Color.BLACK)
    }

    val view = FrameLayout(context).apply {
        isClickable = false
        isFocusable = false
        addView(flash, FrameLayout.LayoutParams(-1, -1))
        band.addView(name, FrameLayout.LayoutParams(-1, -1))
        // Low on the screen: the camera has the hero's head and shoulders above it.
        addView(band, FrameLayout.LayoutParams(px(560), px(86)).apply { gravity = Gravity.BOTTOM or Gravity.START; bottomMargin = px(70) })
    }

    fun cue(c: String) {
        flash.animate().cancel()
        flash.alpha = if (c == "!") 0.55f else 0.85f
        flash.animate().alpha(0f).setDuration(if (c == "!") 260 else 420).setInterpolator(DecelerateInterpolator()).start()
        if (c == "!") return
        name.text = c.uppercase()
        val w = view.width.toFloat().takeIf { it > 0f } ?: (800f * dp)
        val bandW = px(560).toFloat()
        band.animate().cancel()
        band.translationX = w
        band.alpha = 1f
        // In fast from the right, a held beat at the centre drifting slowly, then away to the left.
        band.animate().translationX((w - bandW) / 2f + 20f * dp).setDuration(170).setInterpolator(DecelerateInterpolator(2f)).withEndAction {
            band.animate().translationX((w - bandW) / 2f - 20f * dp).setDuration(520).setInterpolator(null).withEndAction {
                band.animate().translationX(-bandW - 40f * dp).alpha(0.6f).setDuration(160).setInterpolator(AccelerateInterpolator(2f)).start()
            }.start()
        }.start()
    }
}
