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

// The smithy's shop counter: the view across it to the open door
// (ui/forge/counter.jpg, rendered by tools/forge/counter.py). Three choices
// stand on the counter:
//   BUY    the market's stock, for gold.
//   SELL   the player's spare gear, bars, coal and mana stones, for gold.
//   TRADE  no gold: materials offered for other materials or for a piece off
//          the shelves. The smith turns both sides into gold, adds the
//          exchange fee and says whether the offer is fair.
// Each opens a list over the picture. It closes back to the shopfront.
//
// Native side (Renderer.h, Counter.h): getShopItems/buyShopItem (the market),
// getCounterSellRows/counterSell, getCounterGoods/counterTrade.
class CounterScreen(
    context: Context,
    private val sound: (String) -> Unit,
    private val gold: () -> Int,
    private val buyRows: () -> Array<String>?,
    private val buy: (Int) -> Int,
    private val sellRows: () -> Array<String>?,
    private val sell: (Int, Int, Int) -> Int,
    private val goods: () -> Array<String>?,
    private val trade: (String, Int, Int, Int, Boolean) -> String,
    private val close: () -> Unit
) {
    private val ctx = context
    private val dp = context.resources.displayMetrics.density
    private enum class Mode { NONE, BUY, SELL, TRADE }
    private var mode = Mode.NONE
    // TRADE: what's on the counter (good -> how many), and what's asked for it.
    private val offer = LinkedHashMap<Int, Int>()
    private var wantKind = -1        // -1 nothing yet, 0 a material, 1 a piece off the shelves
    private var wantId = 0
    private var wantCount = 1
    private var wantName = ""
    private var choosingWant = false
    private var note = ""

    private val goldLine = text("", 12f, R.color.rifts_text)
    private val panelTitle = text("", 15f, R.color.rifts_gold).apply { typeface = cinzel() }
    private val panelNote = text("", 12f, R.color.rifts_gold_light)
    private val list = LinearLayout(context).apply { orientation = LinearLayout.VERTICAL }
    private val scroll = ScrollView(context).apply { addView(list) }
    private val panel = LinearLayout(context).apply {
        orientation = LinearLayout.VERTICAL
        setBackgroundResource(R.drawable.panel_card)
        setPadding(px(22), px(14), px(18), px(14))
        isClickable = true
        visibility = View.GONE
    }
    private val choices = LinearLayout(context).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_HORIZONTAL or Gravity.BOTTOM }

    val view = FrameLayout(context).apply {
        setBackgroundColor(Color.BLACK)
        isClickable = true
        visibility = View.GONE
        try {
            val bmp = context.assets.open("ui/forge/counter.jpg").use { android.graphics.BitmapFactory.decodeStream(it) }
            addView(ImageView(context).apply { setImageBitmap(bmp); scaleType = ImageView.ScaleType.CENTER_CROP }, FrameLayout.LayoutParams(-1, -1))
        } catch (e: Exception) { }

        // The three choices, along the counter.
        choices.addView(plate("BUY", "What the smith has for sale") { open(Mode.BUY) }, LinearLayout.LayoutParams(px(210), px(92)))
        choices.addView(plate("SELL", "Your gear, bars and stones, for gold") { open(Mode.SELL) }, LinearLayout.LayoutParams(px(210), px(92)).apply { leftMargin = px(14) })
        choices.addView(plate("TRADE", "Materials for materials or weapons, no gold") { open(Mode.TRADE) }, LinearLayout.LayoutParams(px(210), px(92)).apply { leftMargin = px(14) })
        addView(choices, FrameLayout.LayoutParams(-1, -1).apply { bottomMargin = px(16) })

        val top = LinearLayout(context).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            setBackgroundResource(R.drawable.tab_active)
            setPadding(px(20), px(4), px(8), px(4))
        }
        top.addView(text("THE COUNTER", 16f, R.color.rifts_gold).apply { typeface = cinzel() })
        top.addView(goldLine, LinearLayout.LayoutParams(0, -2, 1f).apply { leftMargin = px(16) })
        top.addView(button("BACK", R.drawable.btn_fantasy) { if (!back()) close() }, LinearLayout.LayoutParams(px(92), px(38)))
        addView(top, FrameLayout.LayoutParams(-1, -2).apply { leftMargin = px(30); rightMargin = px(30); topMargin = px(6) })

        val head = LinearLayout(context).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_VERTICAL }
        head.addView(panelTitle, LinearLayout.LayoutParams(0, -2, 1f))
        head.addView(button("DONE", R.drawable.btn_fantasy) { back() }, LinearLayout.LayoutParams(px(92), px(38)))
        panel.addView(head)
        panel.addView(panelNote, LinearLayout.LayoutParams(-1, -2).apply { topMargin = px(2); bottomMargin = px(4) })
        panel.addView(scroll, LinearLayout.LayoutParams(-1, 0, 1f))
        addView(panel, FrameLayout.LayoutParams(px(560), -1).apply { gravity = Gravity.CENTER_HORIZONTAL; topMargin = px(56); bottomMargin = px(12) })
    }

    fun show() { mode = Mode.NONE; clearTrade(); note = ""; refresh() }

    private fun clearTrade() { offer.clear(); wantKind = -1; wantCount = 1; wantName = ""; choosingWant = false }

    // The phone's back button: out of a list first (and in TRADE, back to what to give). True if it was used.
    fun back(): Boolean {
        if (mode == Mode.NONE) return false
        if (mode == Mode.TRADE && choosingWant) choosingWant = false else { mode = Mode.NONE; note = "" }
        refresh()
        return true
    }

    private fun open(m: Mode) { sound("coin"); mode = m; clearTrade(); note = ""; refresh(); scroll.scrollTo(0, 0) }

    private fun refresh() {
        goldLine.text = "${gold()} gold"
        panel.visibility = if (mode == Mode.NONE) View.GONE else View.VISIBLE
        choices.visibility = if (mode == Mode.NONE) View.VISIBLE else View.GONE
        list.removeAllViews()
        when (mode) {
            Mode.BUY -> fillBuy()
            Mode.SELL -> fillSell()
            Mode.TRADE -> if (choosingWant) fillWants() else fillTrade()
            Mode.NONE -> { }
        }
        panelNote.text = note
        panelNote.setTextColor(ContextCompat.getColor(ctx, R.color.rifts_gold_light))
        panelNote.visibility = if (note.isEmpty()) View.GONE else View.VISIBLE
        panelNote.minLines = if (mode == Mode.TRADE && !choosingWant) 2 else 0
        if (mode == Mode.TRADE && !choosingWant) showVerdict()
    }

    // "name|price|locked|description"
    private fun fillBuy() {
        panelTitle.text = "BUY"
        val have = gold()
        for ((i, r) in (buyRows() ?: emptyArray()).map { it.split("|") }.withIndex()) {
            if (r.size < 3) continue
            val price = r[1].toIntOrNull() ?: 0
            val locked = r[2] == "1"
            val about = r.getOrElse(3) { "" }.replace("\n", " ")
            row(null, r[0], if (locked) "Your rank is too low for this yet" else about, "$price gold", !locked && have >= price) {
                when (buy(i)) {
                    0 -> { sound("coin"); note = "Bought ${r[0]}." }
                    1 -> note = "Not enough gold."
                    else -> note = "Your rank is too low for that yet."
                }
                refresh()
            }
        }
        if (list.childCount == 0) list.addView(text("Nothing on the shelves today.", 13f, R.color.rifts_text))
    }

    // "kind|id|name|held|price each|icon|detail"
    private fun fillSell() {
        panelTitle.text = "SELL"
        val rows = (sellRows() ?: emptyArray()).map { it.split("|") }.filter { it.size >= 6 }
        if (rows.isEmpty()) list.addView(text("You've nothing spare to sell. What you're wearing stays on you.", 13f, R.color.rifts_text))
        for (r in rows) {
            val kind = r[0].toIntOrNull() ?: continue; val id = r[1].toIntOrNull() ?: continue
            val held = r[3].toIntOrNull() ?: 1; val price = r[4].toIntOrNull() ?: 0
            val detail = r.getOrElse(6) { "" }
            val sub = if (kind == 0) listOf(detail, "$price gold").filter { it.isNotEmpty() }.joinToString("  ·  ") else "$held held  ·  $price gold each"
            // Goods also sell five at a time once there are five.
            val more: Pair<String, () -> Unit>? = if (kind == 1 && held >= 5) ("SELL 5" to { sold(r[2], sell(kind, id, 5), 5) }) else null
            row(r[5], r[2], sub, "SELL", true, more) { sold(r[2], sell(kind, id, 1), 1) }
        }
    }

    private fun sold(name: String, got: Int, count: Int) {
        if (got > 0) { sound("coin"); note = "Sold ${if (count > 1) "$count " else ""}$name for $got gold." } else note = "The smith won't take that now."
        refresh()
    }

    // --- TRADE -----------------------------------------------------------------------
    private var tradeButton: Button? = null
    private fun offerText() = offer.filter { it.value > 0 }.entries.joinToString(",") { "${it.key}:${it.value}" }

    // "fair 1/0|offered worth|asked worth|fee|verdict|done 1/0": the smith's sum, over the list.
    private fun showVerdict() {
        val q = trade(offerText(), wantKind, wantId, wantCount, false).split("|")
        val fair = q.getOrNull(0) == "1"
        val offered = q.getOrNull(1) ?: "0"; val asked = q.getOrNull(2)?.toIntOrNull() ?: 0; val fee = q.getOrNull(3)?.toIntOrNull() ?: 0
        val sum = if (asked > 0) "Your offer is worth $offered gold. The smith asks $asked + $fee fee = ${asked + fee}.  " else ""
        panelNote.text = (if (note.isNotEmpty()) "$note. " else "") + sum + (q.getOrNull(4) ?: "") + "."
        panelNote.setTextColor(if (fair) Color.rgb(150, 220, 130) else if (asked > 0 && offer.any { it.value > 0 }) Color.rgb(240, 130, 96)
            else ContextCompat.getColor(ctx, R.color.rifts_gold_light))
        panelNote.visibility = View.VISIBLE
        tradeButton?.let { it.isEnabled = fair; it.alpha = if (fair) 1f else 0.4f }
    }

    // What's asked for at the top, then the player's materials to put on the counter.
    private fun fillTrade() {
        panelTitle.text = "TRADE  ·  NO GOLD CHANGES HANDS"
        val all = (goods() ?: emptyArray()).map { it.split("|") }.filter { it.size >= 5 }
        // What was put down may be gone, or more than is held now.
        for (g in all) { val id = g[0].toIntOrNull() ?: continue; val held = g[2].toIntOrNull() ?: 0; offer[id]?.let { if (it > held) offer[id] = held } }

        list.addView(heading("YOU WANT"))
        val want = LinearLayout(ctx).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            if (wantKind >= 0) background = picked() else setBackgroundResource(R.drawable.creator_box)
            setPadding(px(10), px(5), px(8), px(5))
        }
        want.addView(text(if (wantKind < 0) "Nothing chosen yet" else if (wantKind == 0) "$wantCount $wantName" else wantName, 13f, R.color.rifts_gold_light),
            LinearLayout.LayoutParams(0, -2, 1f))
        if (wantKind == 0) {
            want.addView(button("", R.drawable.creator_box) { if (wantCount > 1) wantCount--; refresh() }.apply {
                background = UiKit.sign(ctx, false); contentDescription = "One fewer" }, LinearLayout.LayoutParams(px(46), px(38)))
            want.addView(button("", R.drawable.creator_box) { wantCount++; refresh() }.apply {
                background = UiKit.sign(ctx, true); contentDescription = "One more" }, LinearLayout.LayoutParams(px(46), px(38)).apply { leftMargin = px(4) })
        }
        want.addView(button(if (wantKind < 0) "CHOOSE" else "CHANGE", R.drawable.pause_row_button) { choosingWant = true; refresh(); scroll.scrollTo(0, 0) },
            LinearLayout.LayoutParams(px(90), px(38)).apply { leftMargin = px(6) })
        list.addView(want, LinearLayout.LayoutParams(-1, -2).apply { bottomMargin = px(6) })

        tradeButton = button("MAKE THE TRADE", R.drawable.ui_button_gold_small) {
            val out = trade(offerText(), wantKind, wantId, wantCount, true).split("|")
            if (out.getOrNull(5) == "1") { sound("coin"); note = out.getOrNull(4) ?: ""; offer.clear() } else note = ""
            refresh()
        }
        list.addView(tradeButton, LinearLayout.LayoutParams(px(220), px(42)).apply { gravity = Gravity.CENTER_HORIZONTAL; bottomMargin = px(8) })

        list.addView(heading("YOUR OFFER  ·  WHAT YOU PUT ON THE COUNTER"))
        var any = false
        for (g in all) {
            val id = g[0].toIntOrNull() ?: continue; val held = g[2].toIntOrNull() ?: 0
            if (held <= 0 || (wantKind == 0 && id == wantId)) continue
            any = true
            val put = offer[id] ?: 0
            val row = LinearLayout(ctx).apply {
                orientation = LinearLayout.HORIZONTAL
                gravity = Gravity.CENTER_VERTICAL
                if (put > 0) background = picked() else setBackgroundResource(R.drawable.creator_box)
                setPadding(px(10), px(4), px(8), px(4))
            }
            row.addView(ImageView(ctx).apply { ItemIcons.get(ctx, g[3])?.let { setImageBitmap(it) } }, LinearLayout.LayoutParams(px(40), px(40)))
            val words = LinearLayout(ctx).apply { orientation = LinearLayout.VERTICAL }
            words.addView(text(g[1], 13f, R.color.rifts_gold_light))
            words.addView(text("$held held  ·  worth ${g[4]} gold each", 11f, R.color.rifts_text_dim))
            row.addView(words, LinearLayout.LayoutParams(0, -2, 1f).apply { leftMargin = px(10) })
            row.addView(text("$put", 16f, if (put > 0) R.color.rifts_gold_light else R.color.rifts_text_dim).apply { gravity = Gravity.CENTER }, LinearLayout.LayoutParams(px(40), -2))
            fun step(label: String, by: Int, w: Int) = button(label, R.drawable.creator_box) {
                offer[id] = ((offer[id] ?: 0) + by).coerceIn(0, held); note = ""; refresh()
            }.apply {
                // One up or down: the gold sign, not a typed one ("+5" keeps its words).
                if (label.length == 1) { text = ""; background = UiKit.sign(ctx, by > 0, R.drawable.creator_box); contentDescription = if (by > 0) "One more" else "One fewer" }
                else textSize = 11f
            }.also { row.addView(it, LinearLayout.LayoutParams(px(w), px(38)).apply { leftMargin = px(4) }) }
            step("−", -1, 42); step("+", 1, 42); step("+5", 5, 46)
            list.addView(row, LinearLayout.LayoutParams(-1, -2).apply { bottomMargin = px(5) })
        }
        if (!any) list.addView(text("You've no bars, coal or mana stones to offer.", 13f, R.color.rifts_text))
    }

    // What can be asked for: the weapons and armour on the shelves, and the materials.
    private fun fillWants() {
        panelTitle.text = "TRADE  ·  WHAT DO YOU WANT?"
        note = ""
        list.addView(heading("OFF THE SHELVES"))
        for ((i, r) in (buyRows() ?: emptyArray()).map { it.split("|") }.withIndex()) {
            if (r.size < 3 || r[2] == "1") continue
            row(null, r[0], "worth ${r[1]} gold  ·  " + r.getOrElse(3) { "" }.replace("\n", " "), "THIS", true) {
                wantKind = 1; wantId = i; wantCount = 1; wantName = r[0]; choosingWant = false; refresh(); scroll.scrollTo(0, 0)
            }
        }
        list.addView(heading("MATERIALS"))
        for (g in (goods() ?: emptyArray()).map { it.split("|") }.filter { it.size >= 5 }) {
            val id = g[0].toIntOrNull() ?: continue
            row(g[3], g[1], "worth ${g[4]} gold each  ·  you hold ${g[2]}", "THIS", true) {
                wantKind = 0; wantId = id; wantCount = 1; wantName = g[1]; offer.remove(id); choosingWant = false; refresh(); scroll.scrollTo(0, 0)
            }
        }
    }

    private fun picked() = UiKit.box(ctx, UiKit.Box.LIT)

    private fun heading(s: String) = text(s, 10f, R.color.rifts_gold).apply { letterSpacing = 0.12f; setTypeface(typeface, Typeface.BOLD); setPadding(0, px(4), 0, px(4)) }

    private fun row(icon: String?, title: String, sub: String, action: String, enabled: Boolean, more: Pair<String, () -> Unit>? = null, click: () -> Unit) {
        val row = LinearLayout(ctx).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            setBackgroundResource(R.drawable.creator_box)
            setPadding(px(10), px(5), px(8), px(5))
        }
        if (icon != null) row.addView(ImageView(ctx).apply { if (icon.isNotEmpty()) ItemIcons.get(ctx, icon)?.let { setImageBitmap(it) } }, LinearLayout.LayoutParams(px(46), px(46)))
        val words = LinearLayout(ctx).apply { orientation = LinearLayout.VERTICAL }
        words.addView(text(title, 13f, R.color.rifts_gold_light))
        if (sub.isNotEmpty()) words.addView(text(sub, 11f, R.color.rifts_text_dim).apply { maxLines = 2; ellipsize = android.text.TextUtils.TruncateAt.END })
        row.addView(words, LinearLayout.LayoutParams(0, -2, 1f).apply { leftMargin = px(if (icon != null) 10 else 2) })
        if (more != null) row.addView(button(more.first, R.drawable.pause_row_button) { more.second() }, LinearLayout.LayoutParams(px(78), px(38)).apply { leftMargin = px(6) })
        row.addView(button(action, R.drawable.ui_button_gold_small) { click() }.apply { isEnabled = enabled; alpha = if (enabled) 1f else 0.4f },
            LinearLayout.LayoutParams(px(if (action.length > 6) 104 else 86), px(38)).apply { leftMargin = px(6) })
        list.addView(row, LinearLayout.LayoutParams(-1, -2).apply { bottomMargin = px(6) })
    }

    private fun plate(name: String, about: String, click: () -> Unit): View = LinearLayout(ctx).apply {
        orientation = LinearLayout.VERTICAL
        gravity = Gravity.CENTER
        isClickable = true
        setOnClickListener { click() }
        background = UiKit.box(context, UiKit.Box.PLAIN)
        setPadding(px(10), px(10), px(10), px(11))
        addView(text(name, 18f, R.color.rifts_gold_light).apply { typeface = cinzel(); gravity = Gravity.CENTER })
        addView(text(about, 11f, R.color.rifts_text).apply { gravity = Gravity.CENTER })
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
