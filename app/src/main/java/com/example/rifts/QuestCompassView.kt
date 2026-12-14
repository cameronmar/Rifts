package com.example.rifts

import android.content.Context
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.util.AttributeSet
import android.view.View
import kotlin.math.roundToInt

// The HUD's compass: a small dial whose gold needle points the way to the
// tracked quest's objective, as you see the screen (up = straight ahead of
// the camera), with how far it is under it. N (and the rim's sapphire) marks
// north. Dial and needle are pictures (tools/ui/kit_sheets.py).
// With nothing to point at (a fight that comes to you, another zone) the
// needle is hidden and the dial dims.
class QuestCompassView @JvmOverloads constructor(context: Context, attrs: AttributeSet? = null) : View(context, attrs) {
    private val dp = resources.displayMetrics.density
    private var has = false
    private var bearing = 0f     // degrees clockwise from the top of the screen
    private var shown = 0f       // the needle eases toward the bearing
    private var distance = 0f
    private var north = 0f       // where north is, degrees clockwise from the top

    private val dim = Paint(Paint.ANTI_ALIAS_FLAG or Paint.FILTER_BITMAP_FLAG)
    private val text = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        textAlign = Paint.Align.CENTER
        setShadowLayer(3f, 0f, 1f, Color.BLACK)
    }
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
        // The dial (steel and gold, its sapphire turned to north), dimmed with nothing to point at.
        dim.alpha = if (has) 255 else 150
        UiKit.drawSprite(canvas, context, R.drawable.hud_compass_dial, cx, cy, 2f * r, north, dim)
        run {
            val a = Math.toRadians(north.toDouble())
            val nr = r - 10f * dp
            text.textSize = 8f * dp
            text.color = goldLight
            canvas.drawText("N", cx + (Math.sin(a) * nr).toFloat(), cy - (Math.cos(a) * nr).toFloat() + 3f * dp, text)
        }
        if (has) {
            // The needle: gold to the objective, blued steel behind, a sapphire on its hub.
            UiKit.drawSprite(canvas, context, R.drawable.hud_compass_needle, cx, cy, 2f * (r - 3f * dp), shown)
            text.textSize = 9f * dp
            text.color = Color.rgb(0xED, 0xE6, 0xD6)
            val m = distance.roundToInt()
            canvas.drawText(if (m < 4) "here" else "$m m", cx, cy + r + 11f * dp, text)
        } else {
            UiKit.drawSprite(canvas, context, R.drawable.ui_stud_steel, cx, cy, 6f * dp, 0f, dim)
        }
    }
}
