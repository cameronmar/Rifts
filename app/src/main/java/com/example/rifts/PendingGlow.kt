package com.example.rifts

import android.graphics.Color
import android.graphics.drawable.Drawable
import android.graphics.drawable.GradientDrawable
import android.graphics.drawable.LayerDrawable
import android.widget.TextView

// A gold glow over a button while skill or attribute points wait to be
// committed (the HUD's SKL button, CHR's SKILLS tab). Keeps the button's own
// art underneath and puts it back when the points are committed or undone.
object PendingGlow {
    private val keyBg = R.id.btn_open_skills      // any stable id works as a tag key
    private val keyText = R.id.btn_close_skill_web

    fun set(b: TextView, on: Boolean) {
        if (on) {
            if (b.getTag(keyBg) != null) return
            val original: Drawable? = b.background
            b.setTag(keyBg, original ?: Unit)
            b.setTag(keyText, b.currentTextColor)
            val dp = b.resources.displayMetrics.density
            val glow = GradientDrawable().apply {
                cornerRadius = 6 * dp
                setColor(Color.argb(110, 0xE3, 0xB8, 0x5C))
                setStroke((2 * dp).toInt(), Color.rgb(0xF2, 0xD1, 0x6B))
            }
            b.background = if (original != null) LayerDrawable(arrayOf(original, glow)) else glow
            b.setTextColor(Color.rgb(0xFF, 0xE8, 0xA0))
        } else {
            val original = b.getTag(keyBg) ?: return
            b.background = original as? Drawable
            (b.getTag(keyText) as? Int)?.let { b.setTextColor(it) }
            b.setTag(keyBg, null); b.setTag(keyText, null)
        }
    }
}
