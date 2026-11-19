package com.example.rifts

import android.content.Context
import android.graphics.Color
import android.graphics.Typeface
import android.graphics.drawable.GradientDrawable
import android.view.Gravity
import android.view.View
import android.view.animation.DecelerateInterpolator
import android.widget.FrameLayout
import android.widget.GridLayout
import android.widget.LinearLayout
import android.widget.TextView
import androidx.core.content.res.ResourcesCompat

// The lion head's menu: tapping the lion on the HUD's plate drops this panel
// under it with the screens that used to sit in a row by the map (character,
// inventory, skills, the forge, the HQ, the menu, and the portal when there's
// a fight to go back to). A tap outside closes it. Each entry runs what the
// old row's button did. `badge` lights the Skills entry and the lion while
// skill points wait to be committed.
class LionMenu(context: Context, private val paused: (Boolean) -> Unit) {
    class Entry(val id: String, val title: String, val about: String, val run: () -> Unit, val shown: () -> Boolean = { true })

    private val ctx = context
    private val dp = context.resources.displayMetrics.density
    private var entries = listOf<Entry>()
    private var badge = false
    private val grid = GridLayout(context).apply { columnCount = 3 }
    private val panel = LinearLayout(context).apply {
        orientation = LinearLayout.VERTICAL
        setPadding(px(12), px(10), px(12), px(12))
        background = GradientDrawable().apply {
            setColor(Color.argb(236, 14, 12, 10)); cornerRadius = 10 * dp
            setStroke((1.6f * dp).toInt(), Color.rgb(222, 180, 92))
        }
        isClickable = true
        addView(TextView(context).apply {
            text = "MENU"; textSize = 13f; setTextColor(Color.rgb(236, 196, 104))
            typeface = ResourcesCompat.getFont(context, R.font.cinzel) ?: Typeface.DEFAULT_BOLD
            letterSpacing = 0.15f
            setPadding(px(4), 0, 0, px(6))
        })
        addView(grid)
    }
    private val dot = View(context).apply {
        background = GradientDrawable().apply { shape = GradientDrawable.OVAL; setColor(Color.rgb(255, 210, 90)); setStroke((1.5f * dp).toInt(), Color.rgb(90, 50, 10)) }
        visibility = View.GONE
    }

    // Full screen: the dim behind the panel takes the tap that closes it.
    val view = FrameLayout(context).apply {
        visibility = View.GONE
        setBackgroundColor(Color.argb(90, 0, 0, 0))
        setOnClickListener { hide() }
        addView(panel, FrameLayout.LayoutParams(px(474), -2).apply { leftMargin = px(12); topMargin = px(84) })
    }
    // The badge over the lion, added to the HUD's layer by the caller.
    val badgeView: View get() = dot

    fun setEntries(list: List<Entry>) { entries = list }
    fun setBadge(on: Boolean) { badge = on; dot.visibility = if (on) View.VISIBLE else View.GONE; if (view.visibility == View.VISIBLE) build() }
    fun showing() = view.visibility == View.VISIBLE

    fun toggle() = if (showing()) hide() else show()

    fun show() {
        build()
        paused(true)   // the fight waits while the menu's open
        view.visibility = View.VISIBLE
        view.alpha = 0f
        view.animate().alpha(1f).setDuration(140).start()
        panel.translationY = -24f * dp; panel.scaleY = 0.9f; panel.pivotY = 0f
        panel.animate().translationY(0f).scaleY(1f).setDuration(200).setInterpolator(DecelerateInterpolator()).start()
    }

    fun hide() {
        if (!showing()) return
        paused(false)
        view.animate().alpha(0f).setDuration(120).withEndAction { view.visibility = View.GONE }.start()
    }

    private fun build() {
        grid.removeAllViews()
        for (e in entries.filter { it.shown() }) {
            val lit = badge && e.id == "skills"
            val tile = LinearLayout(ctx).apply {
                orientation = LinearLayout.VERTICAL
                gravity = Gravity.CENTER_VERTICAL
                setPadding(px(10), px(5), px(8), px(5))
                background = GradientDrawable().apply {
                    setColor(if (lit) Color.argb(230, 92, 64, 18) else Color.argb(220, 30, 24, 16)); cornerRadius = 6 * dp
                    setStroke((1.2f * dp).toInt(), if (lit) Color.rgb(255, 214, 110) else Color.argb(180, 170, 136, 70))
                }
                isClickable = true
                setOnClickListener { view.visibility = View.GONE; paused(false); e.run() }
                addView(TextView(ctx).apply {
                    text = e.title; textSize = 12f; setTextColor(Color.rgb(250, 230, 180))
                    typeface = ResourcesCompat.getFont(ctx, R.font.cinzel) ?: Typeface.DEFAULT_BOLD
                })
                addView(TextView(ctx).apply { text = if (lit) "Points to commit" else e.about; textSize = 9f; setTextColor(Color.rgb(196, 182, 156)); maxLines = 1 })
            }
            grid.addView(tile, GridLayout.LayoutParams().apply { width = px(144); height = px(42); setMargins(px(3), px(3), px(3), px(3)) })
        }
    }

    private fun px(v: Int) = (v * dp).toInt()
}
