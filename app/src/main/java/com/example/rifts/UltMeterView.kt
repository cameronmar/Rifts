package com.example.rifts

import android.content.Context
import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.graphics.Canvas
import android.graphics.Paint
import android.graphics.Path
import android.graphics.RectF
import android.view.View
import kotlin.math.abs
import kotlin.math.cos
import kotlin.math.sin

// The ultimate's charge (UltCharge.h, docs/ULTIMATES.md): the stick's own ring, lit up bit by bit from the
// top as kills fill it. Full, it breathes. A streak shows as a count at its leading edge. Takes no touches.
class UltMeterView(context: Context) : View(context) {
    private val lit: Bitmap = BitmapFactory.decodeResource(resources, R.drawable.ui_joystick_ring_lit)
    private val dp = resources.displayMetrics.density
    private val paint = Paint(Paint.FILTER_BITMAP_FLAG or Paint.ANTI_ALIAS_FLAG)
    private val words = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = 0xFFFFE9B0.toInt()
        textAlign = Paint.Align.CENTER
        textSize = 13f * dp
        isFakeBoldText = true
        setShadowLayer(3f * dp, 0f, dp, 0xFF000000.toInt())
    }
    private val box = RectF()
    private val wedge = Path()
    private var want = 0f
    private var at = 0f
    private var streak = 0
    private var ready = false
    private var flash = 0f      // a kill's flare, 1 fading to 0
    private var last = 0L

    init { isClickable = false; isFocusable = false; importantForAccessibility = IMPORTANT_FOR_ACCESSIBILITY_NO }

    // Simulation::ultShown: per mille, streak, ready.
    fun set(word: Int) {
        val w = (word and 1023) / 1000f
        val s = (word shr 10) and 63
        val r = (word shr 16) and 1 == 1
        if (w == want && s == streak && r == ready) return
        if (w > want + 0.001f) flash = 1f
        want = w; streak = s; ready = r
        if (last == 0L) last = android.os.SystemClock.uptimeMillis()
        invalidate()
    }

    override fun onDraw(canvas: Canvas) {
        val now = android.os.SystemClock.uptimeMillis()
        val dt = ((now - last).coerceIn(0L, 100L)) / 1000f
        last = now
        at += (want - at) * (dt * 9f).coerceAtMost(1f)
        if (abs(want - at) < 0.002f) at = want
        flash = (flash - dt * 2.5f).coerceAtLeast(0f)
        if (at > 0.003f) {
            val breathe = if (ready) 0.5f + 0.5f * sin((now % 100000L) / 1000f * 5f) else 0f
            box.set(0f, 0f, width.toFloat(), height.toFloat())
            val room = width * 0.5f * (0.035f - 0.035f * maxOf(breathe, flash))   // it swells into its own margin
            box.inset(room, room)
            paint.alpha = if (ready) (205 + 50 * breathe).toInt() else (190 + 65 * flash).toInt()
            canvas.save()
            if (at < 0.999f) {
                wedge.reset()
                wedge.moveTo(width / 2f, height / 2f)
                wedge.arcTo(-width * 0.5f, -height * 0.5f, width * 1.5f, height * 1.5f, -90f, 359.9f * at, false)
                wedge.close()
                canvas.clipPath(wedge)
            }
            canvas.drawBitmap(lit, null, box, paint)
            canvas.restore()
        }
        if (streak >= 2 && !ready) {
            val a = Math.toRadians(-90.0 + 360.0 * at)
            val r = width * 0.41f
            canvas.drawText("x$streak", width / 2f + r * cos(a).toFloat(), height / 2f + r * sin(a).toFloat() + 5f * dp, words)
        }
        if (at != want || flash > 0f || ready) postInvalidateOnAnimation() else last = 0L
    }
}
