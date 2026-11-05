package com.example.rifts

import android.content.Context
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.Path
import android.util.AttributeSet
import android.view.View
import kotlin.math.roundToInt

// The HUD's compass: a small dial whose gold needle points the way to the
// tracked quest's objective, as you see the screen (up = straight ahead of
// the camera), with how far it is under it. N marks north round the rim.
// With nothing to point at (a fight that comes to you, another zone) the
// needle is hidden and the dial dims.
class QuestCompassView @JvmOverloads constructor(context: Context, attrs: AttributeSet? = null) : View(context, attrs) {
    private val dp = resources.displayMetrics.density
    private var has = false
    private var bearing = 0f     // degrees clockwise from the top of the screen
    private var shown = 0f       // the needle eases toward the bearing
    private var distance = 0f
    private var north = 0f       // where north is, degrees clockwise from the top

    private val fill = Paint(Paint.ANTI_ALIAS_FLAG)
    private val stroke = Paint(Paint.ANTI_ALIAS_FLAG).apply { style = Paint.Style.STROKE }
    private val text = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        textAlign = Paint.Align.CENTER
        setShadowLayer(3f, 0f, 1f, Color.BLACK)
    }
    private val gold = Color.rgb(0xE3, 0xB8, 0x5C)
    private val goldLight = Color.rgb(0xF4, 0xDD, 0xA0)

    // v: Renderer::compass() = {has 0/1, bearing, metres, kind}; camYawDeg: the camera's turn.
    fun update(v: FloatArray?, northDeg: Float) {
        has = v != null && v.size >= 3 && v[0] > 0.5f
        if (has) { bearing = v!![1]; distance = v[2] }
        north = northDeg
        var d = bearing - shown
        while (d > 180f) d -= 360f
        while (d < -180f) d += 360f
        shown += if (Math.abs(d) > 90f) d else d * 0.5f
        invalidate()
    }

    override fun onDraw(canvas: Canvas) {
        super.onDraw(canvas)
        val labelSpace = 13f * dp
        val r = (minOf(width.toFloat(), height - labelSpace) / 2f) - 2f * dp
        if (r <= 0f) return
        val cx = width / 2f
        val cy = r + 2f * dp
        // The dial.
        fill.color = Color.argb(if (has) 190 else 120, 14, 13, 18)
        canvas.drawCircle(cx, cy, r, fill)
        stroke.color = if (has) gold else Color.argb(150, 0x8C, 0x6A, 0x2C)
        stroke.strokeWidth = 1.6f * dp
        canvas.drawCircle(cx, cy, r, stroke)
        // Ticks every 45 degrees from north, N in gold.
        for (k in 0 until 8) {
            canvas.save()
            canvas.rotate(north + k * 45f, cx, cy)
            stroke.strokeWidth = (if (k % 2 == 0) 1.6f else 1f) * dp
            stroke.color = Color.argb(160, 0xED, 0xE6, 0xD6)
            canvas.drawLine(cx, cy - r + 2f * dp, cx, cy - r + (if (k % 2 == 0) 6f else 4f) * dp, stroke)
            canvas.restore()
        }
        run {
            val a = Math.toRadians(north.toDouble())
            val nr = r - 10f * dp
            text.textSize = 8f * dp
            text.color = goldLight
            canvas.drawText("N", cx + (Math.sin(a) * nr).toFloat(), cy - (Math.cos(a) * nr).toFloat() + 3f * dp, text)
        }
        if (has) {
            canvas.save()
            canvas.rotate(shown, cx, cy)
            val tip = r - 5f * dp
            val path = Path().apply {
                moveTo(cx, cy - tip)
                lineTo(cx + 5f * dp, cy + 1f * dp)
                lineTo(cx, cy - 2f * dp)
                lineTo(cx - 5f * dp, cy + 1f * dp)
                close()
            }
            fill.color = gold
            canvas.drawPath(path, fill)
            stroke.color = Color.rgb(40, 28, 8); stroke.strokeWidth = 1f * dp
            canvas.drawPath(path, stroke)
            canvas.restore()
            fill.color = goldLight
            canvas.drawCircle(cx, cy, 2.2f * dp, fill)
            text.textSize = 9f * dp
            text.color = Color.rgb(0xED, 0xE6, 0xD6)
            val m = distance.roundToInt()
            canvas.drawText(if (m < 4) "here" else "$m m", cx, cy + r + 11f * dp, text)
        } else {
            fill.color = Color.argb(150, 0xB0, 0xAA, 0xA0)
            canvas.drawCircle(cx, cy, 2f * dp, fill)
        }
    }
}
