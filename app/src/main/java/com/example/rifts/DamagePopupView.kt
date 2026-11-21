package com.example.rifts

import android.content.Context
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.view.View

/**
 * Floating combat numbers over the game view. Every frame it asks the engine
 * for this frame's popups (already projected to screen pixels: x, y, damage,
 * age 0..1, onPlayer) and draws them rising and fading - gold for damage
 * dealt, red for damage taken, "Dodged" / "Parried" for an avoided swing.
 */
class DamagePopupView(context: Context, private val source: () -> FloatArray?) : View(context) {

    private val density = resources.displayMetrics.density
    private val paint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        textAlign = Paint.Align.CENTER
        typeface = resources.getFont(R.font.cinzel)
        isFakeBoldText = true
    }
    private val outline = Paint(paint).apply {
        style = Paint.Style.STROKE
        strokeWidth = 3f * density
        color = Color.argb(200, 10, 8, 6)
    }

    private val tick = object : Runnable {
        override fun run() {
            invalidate()
            postOnAnimation(this)
        }
    }

    override fun onAttachedToWindow() {
        super.onAttachedToWindow()
        postOnAnimation(tick)
    }

    override fun onDetachedFromWindow() {
        removeCallbacks(tick)
        super.onDetachedFromWindow()
    }

    override fun onDraw(canvas: Canvas) {
        val data = source() ?: return
        var i = 0
        while (i + 4 < data.size) {
            val x = data[i]; val y = data[i + 1]; val dmg = data[i + 2]; val age = data[i + 3]; val onPlayer = data[i + 4] > 0.5f
            i += 5
            val alpha = (255 * (1f - age * age)).toInt().coerceIn(0, 255)
            val pop = if (age < 0.15f) 0.75f + age / 0.15f * 0.35f else 1.1f - (age - 0.15f) * 0.15f
            val text = when {
                dmg < -3.5f -> "Guard broken"
                dmg < -2.5f -> "Blocked"
                dmg < -1.5f -> "Parried"
                dmg < 0f -> "Dodged"
                else -> dmg.toInt().coerceAtLeast(1).toString()
            }
            paint.textSize = (if (dmg < 0f) 15f else 20f) * density * pop
            outline.textSize = paint.textSize
            paint.color = when {
                dmg < 0f -> Color.argb(alpha, 170, 220, 255)
                onPlayer -> Color.argb(alpha, 255, 90, 70)
                else -> Color.argb(alpha, 255, 214, 120)
            }
            outline.alpha = (alpha * 0.8f).toInt()
            canvas.drawText(text, x, y, outline)
            canvas.drawText(text, x, y, paint)
        }
    }
}
