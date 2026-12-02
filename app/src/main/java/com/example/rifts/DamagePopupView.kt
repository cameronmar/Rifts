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
 * Also the player's nameplate (plate: "x|y|name|title"): their name, and the title they
 * wear (TitleTree.h) above it, over their head.
 */
class DamagePopupView(context: Context, private val plate: () -> String? = { null }, private val source: () -> FloatArray?) : View(context) {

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

    private val plateName = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        textAlign = Paint.Align.CENTER; typeface = resources.getFont(R.font.cinzel); textSize = 13f * density
        color = Color.rgb(237, 230, 214)
    }
    private val plateTitle = Paint(plateName).apply { textSize = 11f * density; color = Color.rgb(244, 221, 160) }
    private val plateLine = Paint(outline).apply { strokeWidth = 2.5f * density }

    private fun drawPlate(canvas: Canvas) {
        val p = plate()?.split("|") ?: return
        if (p.size < 3) return
        val x = p[0].toFloatOrNull() ?: return
        val y = p[1].toFloatOrNull() ?: return
        val title = p.getOrNull(3) ?: ""
        plateLine.textSize = plateName.textSize
        canvas.drawText(p[2], x, y, plateLine)
        canvas.drawText(p[2], x, y, plateName)
        if (title.isNotEmpty()) {
            val ty = y - plateName.textSize * 1.15f
            plateLine.textSize = plateTitle.textSize
            canvas.drawText(title, x, ty, plateLine)
            canvas.drawText(title, x, ty, plateTitle)
        }
    }

    override fun onDraw(canvas: Canvas) {
        drawPlate(canvas)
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
