package com.example.rifts

import android.content.Context
import android.graphics.Color
import android.graphics.Typeface
import android.graphics.drawable.GradientDrawable
import android.view.Gravity
import android.view.View
import android.widget.Button
import android.widget.FrameLayout
import android.widget.ImageView
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import androidx.core.content.ContextCompat
import androidx.core.content.res.ResourcesCompat

// The smithy's shopfront: the view from the door (ui/forge/shopfront.jpg,
// rendered by tools/forge/shopfront.py). The smelter is in the left bay, the
// shop counter in the middle and the forge in the right bay; the player taps
// the part they want.
//   Smelter: ore and coal into bars, here on a panel over the picture.
//   Counter: the shop counter (CounterScreen): buy, sell and trade.
//   Forge:   the forge screen (ForgeScreen), which closes back to here.
// Every way into a forge comes here first: the settlement's Blacksmith, the
// HUD's FRG button, the Collar-Smith and the test mode.
//
// Native side: Renderer::getSmelterRows ("H|stock", "R|bar|title|body|button|enabled",
// "N|why there's no smelter"); a row's button sends settlementAction(TOWN_SMELT, bar).
class SmithyScreen(
    context: Context,
    private val sound: (String) -> Unit,
    private val smelterRows: () -> Array<String>?,
    private val smelt: (Int) -> Boolean,
    private val openCounter: () -> Unit,
    private val openForge: () -> Unit,
    private val close: () -> Unit
) {
    private val ctx = context
    private val dp = context.resources.displayMetrics.density
    private val smelterStock = text("", 12f, R.color.rifts_text)
    private val smelterList = LinearLayout(context).apply { orientation = LinearLayout.VERTICAL }
    private val smelterPanel = LinearLayout(context).apply {
        orientation = LinearLayout.VERTICAL
        setBackgroundResource(R.drawable.panel_card)
        setPadding(px(22), px(14), px(18), px(14))
        isClickable = true
        visibility = View.GONE
    }
    private val bays = LinearLayout(context).apply { orientation = LinearLayout.HORIZONTAL }

    val view = FrameLayout(context).apply {
        setBackgroundColor(Color.BLACK)
        isClickable = true
        visibility = View.GONE
        try {
            val bmp = context.assets.open("ui/forge/shopfront.jpg").use { android.graphics.BitmapFactory.decodeStream(it) }
            addView(ImageView(context).apply { setImageBitmap(bmp); scaleType = ImageView.ScaleType.CENTER_CROP }, FrameLayout.LayoutParams(-1, -1))
        } catch (e: Exception) { }

        // The three bays, each a tap zone with its name plate at the foot.
        bays.addView(bay("THE SMELTER", "Ore and coal into bars") { sound("coin"); showSmelter() }, LinearLayout.LayoutParams(0, -1, 1f))
        bays.addView(bay("THE COUNTER", "Buy, sell and trade") { sound("coin"); openCounter() }, LinearLayout.LayoutParams(0, -1, 1f))
        bays.addView(bay("THE FORGE", "Make and rank up weapons") { sound("anvil"); openForge() }, LinearLayout.LayoutParams(0, -1, 1f))
        addView(bays, FrameLayout.LayoutParams(-1, -1))

        val top = LinearLayout(context).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            setBackgroundResource(R.drawable.tab_active)
            setPadding(px(20), px(4), px(8), px(4))
        }
        top.addView(text("THE SMITHY", 16f, R.color.rifts_gold).apply { typeface = cinzel() })
        top.addView(text("Choose where to go", 12f, R.color.rifts_text), LinearLayout.LayoutParams(0, -2, 1f).apply { leftMargin = px(16) })
        top.addView(button("LEAVE", R.drawable.btn_fantasy) { close() }, LinearLayout.LayoutParams(px(92), px(38)))
        addView(top, FrameLayout.LayoutParams(-1, -2).apply { leftMargin = px(30); rightMargin = px(30); topMargin = px(6) })

        // The smelter's panel, over the left and middle of the picture.
        val head = LinearLayout(context).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_VERTICAL }
        head.addView(text("THE SMELTER", 15f, R.color.rifts_gold).apply { typeface = cinzel() }, LinearLayout.LayoutParams(0, -2, 1f))
        head.addView(button("BACK", R.drawable.btn_fantasy) { hideSmelter() }, LinearLayout.LayoutParams(px(92), px(38)))
        smelterPanel.addView(head)
        smelterPanel.addView(smelterStock, LinearLayout.LayoutParams(-1, -2).apply { topMargin = px(2); bottomMargin = px(6) })
        smelterPanel.addView(ScrollView(context).apply { addView(smelterList) }, LinearLayout.LayoutParams(-1, 0, 1f))
        addView(smelterPanel, FrameLayout.LayoutParams(px(470), -1).apply {
            gravity = Gravity.START; leftMargin = px(30); topMargin = px(58); bottomMargin = px(14)
        })
    }

    fun show() { hideSmelter() }

    // The phone's back button: out of the smelter first. True if it was used.
    fun back(): Boolean {
        if (smelterPanel.visibility != View.VISIBLE) return false
        hideSmelter()
        return true
    }

    private fun showSmelter() {
        refreshSmelter()
        smelterPanel.visibility = View.VISIBLE
        bays.visibility = View.GONE
    }

    private fun hideSmelter() {
        smelterPanel.visibility = View.GONE
        bays.visibility = View.VISIBLE
    }

    private fun refreshSmelter() {
        val rows = (smelterRows() ?: emptyArray()).map { it.split("|") }
        smelterList.removeAllViews()
        smelterStock.text = rows.firstOrNull { it[0] == "H" }?.getOrNull(1) ?: ""
        rows.firstOrNull { it[0] == "N" }?.let { smelterList.addView(text(it.getOrElse(1) { "" }, 13f, R.color.rifts_gold_light)) }
        for (r in rows.filter { it[0] == "R" && it.size >= 6 }) {
            val bar = r[1].toIntOrNull() ?: continue
            val ok = r[5] == "1"
            val row = LinearLayout(ctx).apply {
                orientation = LinearLayout.HORIZONTAL
                gravity = Gravity.CENTER_VERTICAL
                setBackgroundResource(R.drawable.creator_box)
                setPadding(px(10), px(6), px(8), px(6))
            }
            val words = LinearLayout(ctx).apply { orientation = LinearLayout.VERTICAL }
            words.addView(text(r[2], 13f, R.color.rifts_gold_light))
            words.addView(text(r[3], 11f, R.color.rifts_text_dim))
            row.addView(words, LinearLayout.LayoutParams(0, -2, 1f))
            row.addView(button(r[4], R.drawable.ui_button_gold_small) {
                if (smelt(bar)) sound("quench")
                refreshSmelter()
            }.apply { isEnabled = ok; alpha = if (ok) 1f else 0.4f }, LinearLayout.LayoutParams(px(104), px(40)).apply { leftMargin = px(8) })
            smelterList.addView(row, LinearLayout.LayoutParams(-1, -2).apply { bottomMargin = px(6) })
        }
    }

    // A third of the picture: the whole of it takes the tap, and a name plate sits at its foot.
    private fun bay(name: String, about: String, click: () -> Unit): View = FrameLayout(ctx).apply {
        isClickable = true
        setOnClickListener { click() }
        val plate = LinearLayout(ctx).apply {
            orientation = LinearLayout.VERTICAL
            gravity = Gravity.CENTER
            background = GradientDrawable().apply {
                setColor(Color.argb(190, 14, 12, 10)); cornerRadius = 6 * dp
                setStroke((1.2f * dp).toInt(), Color.argb(220, 227, 184, 92))
            }
            setPadding(px(10), px(7), px(10), px(8))
        }
        plate.addView(text(name, 15f, R.color.rifts_gold_light).apply { typeface = cinzel(); gravity = Gravity.CENTER })
        plate.addView(text(about, 11f, R.color.rifts_text).apply { gravity = Gravity.CENTER })
        addView(plate, FrameLayout.LayoutParams(-1, -2).apply {
            gravity = Gravity.BOTTOM; leftMargin = px(18); rightMargin = px(18); bottomMargin = px(16)
        })
    }

    private fun button(s: String, bg: Int, click: () -> Unit) = Button(ctx).apply {
        text = s
        textSize = 11f
        setBackgroundResource(bg)
        setTextColor(ContextCompat.getColor(ctx, R.color.rifts_text))
        setPadding(0, 0, 0, 0)
        setOnClickListener { click() }
    }

    private fun cinzel() = ResourcesCompat.getFont(ctx, R.font.cinzel) ?: Typeface.DEFAULT_BOLD
    private fun px(v: Int) = (v * dp).toInt()
    private fun text(s: String, size: Float, color: Int) = TextView(ctx).apply {
        text = s
        textSize = size
        setTextColor(ContextCompat.getColor(ctx, color))
    }
}
