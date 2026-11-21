package com.example.rifts

import android.content.Context
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.LinearGradient
import android.graphics.Paint
import android.graphics.Shader
import android.graphics.drawable.Drawable
import android.graphics.drawable.GradientDrawable
import android.graphics.drawable.LayerDrawable
import android.view.View

// The textured boxes every menu card, plate and small button uses (tools/ui/kit_variants.py), so no screen
// draws a flat outlined rectangle (Cameron, 21 Nov 2026: no plain 2D borders on menus).
object UiKit {
    enum class Box { PLAIN, LIT, VIOLET, HOLO, HOLO_LIT }

    fun box(ctx: Context, kind: Box): Drawable = ctx.getDrawable(when (kind) {
        Box.PLAIN -> R.drawable.ui_box
        Box.LIT -> R.drawable.ui_box_lit
        Box.VIOLET -> R.drawable.ui_box_violet
        Box.HOLO -> R.drawable.ui_box_holo
        Box.HOLO_LIT -> R.drawable.ui_box_holo_lit
    })!!

    // A colour swatch sitting in the steel-and-gold socket ring (lit when it's the chosen one).
    fun swatch(ctx: Context, fill: GradientDrawable, selected: Boolean, insetPx: Int): Drawable {
        fill.shape = GradientDrawable.OVAL
        val ring = ctx.getDrawable(if (selected) R.drawable.ui_badge_lit else R.drawable.ui_socket_ring)!!
        return LayerDrawable(arrayOf(ring, fill)).apply { setLayerInset(1, insetPx, insetPx, insetPx, insetPx) }
    }

    // A bar on a canvas: the recessed steel track (ui_bar_trough), then a glossy fill to `frac` of it,
    // lit from above like the HUD's bars. `from` lets a bar fill a second colour from part-way along.
    fun bar(c: Canvas, ctx: Context, w: Float, h: Float, frac: Float, colour: Int, from: Float = 0f, track: Boolean = true) {
        if (track) ctx.getDrawable(R.drawable.ui_bar_trough)?.apply { setBounds(0, 0, w.toInt(), h.toInt()); draw(c) }
        val inset = (h * 0.18f).coerceAtLeast(1.5f)
        val x0 = inset + (w - 2 * inset) * from.coerceIn(0f, 1f)
        val x1 = inset + (w - 2 * inset) * frac.coerceIn(0f, 1f)
        if (x1 - x0 < 1f) return
        val light = Color.rgb(minOf(255, Color.red(colour) + 70), minOf(255, Color.green(colour) + 70), minOf(255, Color.blue(colour) + 70))
        val dark = Color.rgb(Color.red(colour) * 5 / 10, Color.green(colour) * 5 / 10, Color.blue(colour) * 5 / 10)
        val p = Paint(Paint.ANTI_ALIAS_FLAG).apply {
            shader = LinearGradient(0f, inset, 0f, h - inset, intArrayOf(light, colour, dark), floatArrayOf(0f, 0.45f, 1f), Shader.TileMode.CLAMP)
        }
        val r = (h - 2 * inset) / 2
        c.drawRoundRect(x0, inset, x1, h - inset, r, r, p)
    }

    // A warm light behind something that wants attention: lighting, not an outline.
    fun glow(): Drawable = GradientDrawable().apply {
        gradientType = GradientDrawable.RADIAL_GRADIENT
        gradientRadius = 140f
        colors = intArrayOf(Color.argb(120, 0xF2, 0xD1, 0x6B), Color.argb(0, 0xE3, 0xB8, 0x5C))
    }
}

// Sets a background without letting a 9-patch's own padding replace the view's.
fun View.kitBackground(d: Drawable) {
    val l = paddingLeft; val t = paddingTop; val r = paddingRight; val b = paddingBottom
    background = d
    setPadding(l, t, r, b)
}
