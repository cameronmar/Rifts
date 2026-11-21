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
import android.widget.ImageView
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
    // Each entry's medallion (res/drawable-nodpi/lion_icon_*.png; tools/ui_hq_assets.py).
    private val icons = mapOf(
        "character" to R.drawable.lion_icon_character, "inventory" to R.drawable.lion_icon_inventory,
        "skills" to R.drawable.lion_icon_skills, "forge" to R.drawable.lion_icon_forge,
        "quests" to R.drawable.lion_icon_quests, "hq" to R.drawable.lion_icon_hq,
        "portal" to R.drawable.lion_icon_portal, "pause" to R.drawable.lion_icon_menu,
    )
    private val panel = LinearLayout(context).apply {
        orientation = LinearLayout.VERTICAL
        setPadding(px(18), px(14), px(18), px(16))
        setBackgroundResource(R.drawable.ui_panel_small)   // the game's gilded frame
        isClickable = true
        addView(TextView(context).apply {
            text = "MENU"; textSize = 14f; setTextColor(Color.rgb(236, 196, 104)); setShadowLayer(4f, 0f, 1f, Color.BLACK)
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
        addView(panel, FrameLayout.LayoutParams(px(556), -2).apply { leftMargin = px(12); topMargin = px(84) })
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
        for ((i, e) in entries.filter { it.shown() }.withIndex()) {
            val lit = badge && e.id == "skills"
            val tile = LinearLayout(ctx).apply {
                orientation = LinearLayout.HORIZONTAL
                gravity = Gravity.CENTER_VERTICAL
                setPadding(px(5), px(4), px(8), px(4))
                // Dark iron, lit from above, with a gold edge (brighter when it wants you).
                background = GradientDrawable(GradientDrawable.Orientation.TOP_BOTTOM,
                    if (lit) intArrayOf(Color.argb(240, 120, 86, 26), Color.argb(240, 62, 40, 10))
                    else intArrayOf(Color.argb(235, 44, 42, 40), Color.argb(235, 16, 15, 14))).apply {
                    cornerRadius = 7 * dp
                    setStroke((1.3f * dp).toInt(), if (lit) Color.rgb(255, 214, 110) else Color.argb(200, 186, 148, 74))
                }
                isClickable = true
                setOnTouchListener { v, ev ->
                    when (ev.actionMasked) {
                        android.view.MotionEvent.ACTION_DOWN -> v.animate().scaleX(0.95f).scaleY(0.95f).setDuration(70).start()
                        android.view.MotionEvent.ACTION_UP, android.view.MotionEvent.ACTION_CANCEL -> v.animate().scaleX(1f).scaleY(1f).setDuration(90).start()
                    }
                    false
                }
                setOnClickListener { view.visibility = View.GONE; paused(false); e.run() }
                icons[e.id]?.let { res ->
                    addView(ImageView(ctx).apply { setImageResource(res); scaleType = ImageView.ScaleType.FIT_CENTER },
                        LinearLayout.LayoutParams(px(40), px(40)).apply { rightMargin = px(7) })
                }
                addView(LinearLayout(ctx).apply {
                    orientation = LinearLayout.VERTICAL
                    addView(TextView(ctx).apply {
                        text = e.title; setTextColor(Color.rgb(250, 230, 180)); maxLines = 1
                        // Long titles (HEADQUARTERS) shrink to fit rather than clip.
                        setAutoSizeTextTypeUniformWithConfiguration(9, 12, 1, android.util.TypedValue.COMPLEX_UNIT_SP)
                        typeface = ResourcesCompat.getFont(ctx, R.font.cinzel) ?: Typeface.DEFAULT_BOLD
                        setShadowLayer(3f, 0f, 1f, Color.BLACK)
                    }, LinearLayout.LayoutParams(-1, px(20)))   // autosize needs a fixed box
                    addView(TextView(ctx).apply { text = if (lit) "Points to commit" else e.about; textSize = 9f; setTextColor(Color.rgb(196, 182, 156)); isSingleLine = true; ellipsize = android.text.TextUtils.TruncateAt.END })
                }, LinearLayout.LayoutParams(0, -2, 1f))
            }
            grid.addView(tile, GridLayout.LayoutParams().apply { width = px(166); height = px(52); setMargins(px(3), px(3), px(3), px(3)) })
            // They drop in one after another.
            tile.alpha = 0f; tile.translationY = -10f * dp
            tile.animate().alpha(1f).translationY(0f).setStartDelay(25L * i).setDuration(180).setInterpolator(DecelerateInterpolator()).start()
        }
    }

    private fun px(v: Int) = (v * dp).toInt()
}
