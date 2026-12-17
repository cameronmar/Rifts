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
    private val edgeSmith: () -> Array<String>?,         // Renderer::critEdgeSmith
    private val edgeRows: (Int) -> Array<String>?,       // critEdgeRows, for a stone
    private val edgeAdd: (Int, Int) -> String,           // critEdgeAdd: "grade|what came of it"
    private val gold: () -> Int,
    private val itemIcon: (String) -> android.graphics.Bitmap?,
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
    // Keen Edge: critical chance worked into a piece you own.
    private val edgeTop = LinearLayout(context).apply { orientation = LinearLayout.VERTICAL }
    private val edgeList = LinearLayout(context).apply { orientation = LinearLayout.VERTICAL }
    private val edgeGold = text("", 12f, R.color.rifts_gold_light)
    private var edgeStone = 0
    private var edgeSaid = ""
    private var edgeGrade = -1
    private val edgePanel = LinearLayout(context).apply {
        orientation = LinearLayout.VERTICAL
        setBackgroundResource(R.drawable.panel_card)
        setPadding(px(22), px(14), px(18), px(14))
        isClickable = true
        visibility = View.GONE
    }
    private val edgeButton = button("KEEN EDGE", R.drawable.ui_button_gold_small) { sound("anvil"); showEdge() }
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
        top.addView(edgeButton, LinearLayout.LayoutParams(px(110), px(38)).apply { rightMargin = px(8) })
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

        val edgeHead = LinearLayout(context).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_VERTICAL }
        edgeHead.addView(text("KEEN EDGE", 15f, R.color.rifts_gold).apply { typeface = cinzel() }, LinearLayout.LayoutParams(0, -2, 1f))
        edgeHead.addView(edgeGold, LinearLayout.LayoutParams(-2, -2).apply { rightMargin = px(12) })
        edgeHead.addView(button("BACK", R.drawable.btn_fantasy) { hideEdge() }, LinearLayout.LayoutParams(px(92), px(38)))
        edgePanel.addView(edgeHead)
        edgePanel.addView(edgeTop)
        edgePanel.addView(ScrollView(context).apply { addView(edgeList) }, LinearLayout.LayoutParams(-1, 0, 1f).apply { topMargin = px(4) })
        addView(edgePanel, FrameLayout.LayoutParams(px(600), -1).apply {
            gravity = Gravity.CENTER_HORIZONTAL; topMargin = px(6); bottomMargin = px(6)
        })
    }

    fun show() { hideSmelter(); hideEdge() }

    // The phone's back button: out of the smelter first. True if it was used.
    fun back(): Boolean {
        if (edgePanel.visibility == View.VISIBLE) { hideEdge(); return true }
        if (smelterPanel.visibility != View.VISIBLE) return false
        hideSmelter()
        return true
    }

    private fun showSmelter() {
        refreshSmelter()
        smelterPanel.visibility = View.VISIBLE
        bays.visibility = View.GONE
    }

    private fun showEdge() {
        hideSmelter()
        edgeSaid = ""
        refreshEdge()
        edgePanel.visibility = View.VISIBLE
        bays.visibility = View.GONE
    }

    private fun hideEdge() {
        edgePanel.visibility = View.GONE
        bays.visibility = View.VISIBLE
    }

    private fun rank(i: Int) = InventoryScreen.rankColours[i.coerceIn(0, 6)]

    // The smith and the four stones, then every piece you own: what's worked into it, and what this stone could bring it to.
    private fun refreshEdge() {
        edgeTop.removeAllViews(); edgeList.removeAllViews()
        edgeGold.text = "${gold()} gold"
        val smith = (edgeSmith() ?: emptyArray()).map { it.split("|") }
        if (smith.size >= 5 && smith[0].size >= 4) {
            val me = smith[0]
            edgeTop.addView(text("Critical chance, worked into a piece. Your Smithing (${me[0]}) reaches ${me[1]}%, and the stone has its own limit. " +
                "Luck ${me[2]} adds up to ${me[3]}% past either. At most 20% on a piece, 35% on a mythical.", 11f, R.color.rifts_text_dim))
            val row = LinearLayout(ctx).apply { orientation = LinearLayout.HORIZONTAL }
            for (k in 0..3) {
                val r = smith[k + 1]
                val held = (r.getOrNull(2)?.toIntOrNull() ?: 0) > 0
                val b = LinearLayout(ctx).apply {
                    gravity = Gravity.CENTER_VERTICAL
                    setBackgroundResource(if (k == edgeStone) R.drawable.slot_selected else R.drawable.creator_box)
                    setPadding(px(6), px(5), px(6), px(5))
                    alpha = if (held) 1f else 0.5f
                    setOnClickListener { if (edgeStone != k) { edgeStone = k; edgeSaid = ""; sound("coin"); refreshEdge() } }
                }
                b.addView(ImageView(ctx).apply { setImageBitmap(ItemIcons.get(ctx, ItemIcons.stone(r[0]))) }, LinearLayout.LayoutParams(px(24), px(24)).apply { rightMargin = px(5) })
                b.addView(LinearLayout(ctx).apply {
                    orientation = LinearLayout.VERTICAL
                    addView(text("${r[0]}, ${r.getOrElse(1) { "" }}%", 11f, if (k == edgeStone) R.color.rifts_gold_light else R.color.rifts_text).apply { isSingleLine = true })
                    addView(text("${r.getOrElse(2) { "0" }} held · ${r.getOrElse(3) { "" }} gold", 9f, R.color.rifts_text_dim).apply { isSingleLine = true })
                })
                row.addView(b, LinearLayout.LayoutParams(0, -2, 1f).apply { if (k > 0) leftMargin = px(5) })
            }
            edgeTop.addView(row, LinearLayout.LayoutParams(-1, -2).apply { topMargin = px(4) })
        }
        if (edgeSaid.isNotEmpty()) edgeTop.addView(text(edgeSaid, 12f, R.color.rifts_gold).apply { if (edgeGrade >= 0) setTextColor(rank(edgeGrade)); setPadding(0, px(4), 0, 0) })
        for (r in (edgeRows(edgeStone) ?: emptyArray()).map { it.split("|") }.filter { it.size >= 11 }) {
            val index = r[0].toIntOrNull() ?: continue
            val grade = r[4].toIntOrNull() ?: -1
            val ok = r[8] == "1"
            val row = LinearLayout(ctx).apply {
                gravity = Gravity.CENTER_VERTICAL
                setBackgroundResource(R.drawable.creator_box)
                setPadding(px(8), px(5), px(8), px(5))
            }
            row.addView(ImageView(ctx).apply { itemIcon(r[1])?.let { setImageBitmap(it) } }, LinearLayout.LayoutParams(px(42), px(42)).apply { rightMargin = px(9) })
            val words = LinearLayout(ctx).apply { orientation = LinearLayout.VERTICAL }
            words.addView(text(r[1], 13f, R.color.rifts_text).apply { setTextColor(rank(r[2].toIntOrNull() ?: 0)) })
            val ranks = InventoryScreen.rankNames
            val now = ranks[(r[2].toIntOrNull() ?: 0).coerceIn(0, 6)] + (if (r[10] == "1") " · worn" else "") + " · " +
                if (grade < 0) "no work on it yet" else "+${r[3]}% ${ranks[grade.coerceIn(0, 6)]} work"
            words.addView(text(now, 11f, R.color.rifts_text).apply { if (grade >= 0) setTextColor(rank(grade)) })
            words.addView(text(if (ok) "This stone: +${r[6]}% to +${r[7]}%" else r[9], 11f, if (ok) R.color.rifts_gold_light else R.color.rifts_text_dim))
            row.addView(words, LinearLayout.LayoutParams(0, -2, 1f))
            row.addView(button("WORK", R.drawable.ui_button_gold_small) {
                val came = edgeAdd(index, edgeStone).split("|", limit = 2)
                edgeGrade = came[0].toIntOrNull() ?: -1
                edgeSaid = came.getOrElse(1) { "" }
                sound(if (edgeGrade >= 0) "quench" else "anvil")
                refreshEdge()
            }.apply { isEnabled = ok; alpha = if (ok) 1f else 0.4f }, LinearLayout.LayoutParams(px(84), px(40)).apply { leftMargin = px(8) })
            edgeList.addView(row, LinearLayout.LayoutParams(-1, -2).apply { bottomMargin = px(6) })
        }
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
            background = UiKit.box(context, UiKit.Box.PLAIN)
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
