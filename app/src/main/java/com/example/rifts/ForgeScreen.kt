package com.example.rifts

import android.content.Context
import android.graphics.Typeface
import android.view.Gravity
import android.view.View
import android.widget.Button
import android.widget.FrameLayout
import android.widget.HorizontalScrollView
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import androidx.core.content.ContextCompat
import androidx.core.content.res.ResourcesCompat
import kotlin.math.roundToInt

// The forge: choose the technique (what your Smithing has taught you), what
// to make, the properties to work in, the metal and the mana stones. The
// right-hand panel shows the range each stat can land in. Then strike the
// steel (ForgeAnvilView: your blows decide where in each range the stats
// land, and Luck may carry them past the top) or skip the anvil (steady,
// middling work, and no chance for Luck). The result shows where every stat
// landed in its range.
//
// Native side: Renderer::forgeOptions / forgePreview / forgeMake (rows split by '|').
class ForgeScreen(
    context: Context,
    private val sound: (String) -> Unit,
    private val options: () -> Array<String>?,
    private val preview: (Int, Int, Int, Int, Int, Int, Int) -> Array<String>?,
    private val make: (Int, Int, Int, Int, Int, Int, Int, FloatArray) -> Array<String>?,
    private val openUpgrade: () -> Unit,
    private val close: () -> Unit,
    private val testKit: (() -> Unit)? = null   // debug builds only
) {
    private val ctx = context
    private val dp = context.resources.displayMetrics.density
    private var technique = 0
    private var blueprint = 0
    private var metal = 0
    private var stone = 0
    private var stones = 1
    private var mask = 0
    private var weight = 1   // armour: 0 light, 1 medium, 2 heavy
    private var rows: List<List<String>> = emptyList()
    private var maxProps = 1
    private var maxStones = 1
    private var showingResult = false

    private val header = text("", 12f, R.color.rifts_text)
    private val leftPane = LinearLayout(context).apply { orientation = LinearLayout.VERTICAL; setPadding(px(12), px(6), px(12), px(12)) }
    private val rightPane = LinearLayout(context).apply { orientation = LinearLayout.VERTICAL; setPadding(px(14), px(10), px(14), px(10)) }
    // The buttons stay at the foot of the right panel, outside its scroll.
    private val actions = LinearLayout(context).apply { orientation = LinearLayout.HORIZONTAL; setPadding(px(10), 0, px(10), px(10)) }
    private val anvil = ForgeAnvilView(context).apply { visibility = View.GONE; isClickable = true; sound = { this@ForgeScreen.sound(it) } }

    val view = FrameLayout(context).apply {
        setBackgroundResource(R.drawable.screen_backdrop_ornate)
        isClickable = true
        visibility = View.GONE
        // The smithy itself behind the panels, dimmed and out of focus.
        try {
            val bmp = context.assets.open("ui/forge/smithy.jpg").use { android.graphics.BitmapFactory.decodeStream(it) }
            addView(android.widget.ImageView(context).apply {
                setImageBitmap(bmp)
                scaleType = android.widget.ImageView.ScaleType.CENTER_CROP
                setColorFilter(android.graphics.Color.argb(120, 0, 0, 0), android.graphics.PorterDuff.Mode.SRC_ATOP)
                setRenderEffect(android.graphics.RenderEffect.createBlurEffect(14f * dp, 14f * dp, android.graphics.Shader.TileMode.CLAMP))
            }, FrameLayout.LayoutParams(-1, -1))
        } catch (e: Exception) { }
        val page = LinearLayout(context).apply { orientation = LinearLayout.VERTICAL; setPadding(px(30), px(6), px(30), px(4)) }
        val top = LinearLayout(context).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            setBackgroundResource(R.drawable.tab_active)
            setPadding(px(20), px(4), px(8), px(4))
        }
        top.addView(text("THE FORGE", 16f, R.color.rifts_gold).apply { typeface = cinzel() })
        top.addView(header, LinearLayout.LayoutParams(0, -2, 1f).apply { leftMargin = px(16) })
        testKit?.let { kit ->
            top.addView(button("TEST KIT", R.drawable.btn_fantasy) {
                kit(); sound("coin")
                postDelayed({ refresh() }, 300)   // the engine hands it out on its next frame
            }, LinearLayout.LayoutParams(px(110), px(38)).apply { rightMargin = px(6) })
        }
        top.addView(button("UPGRADE", R.drawable.btn_fantasy) { openUpgrade() }, LinearLayout.LayoutParams(px(104), px(38)).apply { rightMargin = px(6) })
        top.addView(button("CLOSE", R.drawable.btn_fantasy) { close() }, LinearLayout.LayoutParams(px(92), px(38)))
        page.addView(top)
        val body = LinearLayout(context).apply { orientation = LinearLayout.HORIZONTAL }
        body.addView(LinearLayout(context).apply {
            setBackgroundResource(R.drawable.panel_card)
            addView(ScrollView(context).apply { addView(leftPane) }, LinearLayout.LayoutParams(-1, -1))
        }, LinearLayout.LayoutParams(0, -1, 1.3f))
        body.addView(LinearLayout(context).apply {
            setBackgroundResource(R.drawable.panel_card)
            orientation = LinearLayout.VERTICAL
            addView(ScrollView(context).apply { addView(rightPane) }, LinearLayout.LayoutParams(-1, 0, 1f))
            addView(actions, LinearLayout.LayoutParams(-1, -2))
        }, LinearLayout.LayoutParams(0, -1, 1f).apply { leftMargin = px(10) })
        page.addView(body, LinearLayout.LayoutParams(-1, 0, 1f).apply { topMargin = px(8) })
        addView(page, FrameLayout.LayoutParams(-1, -1))
        addView(anvil, FrameLayout.LayoutParams(-1, -1))
    }

    fun show() {
        showingResult = false
        anvil.visibility = View.GONE
        refresh()
    }

    private fun refresh() {
        rows = (options() ?: emptyArray()).map { it.split("|") }
        val s = rows.firstOrNull { it[0] == "S" }
        if (s != null && s.size >= 6) {
            header.text = "${s[2]} smith  ·  Smithing ${s[1]}  ·  Luck ${s[3]}  ·  ${s[4]} gold"
            maxStones = s[5].toIntOrNull() ?: 1
        }
        // A technique you haven't learned can't stay picked.
        if (rows.none { it[0] == "T" && it[1] == "$technique" && it[4] == "1" }) technique = 0
        stones = stones.coerceIn(0, maxStones)
        buildLeft()
        if (!showingResult) buildPreview()
    }

    // --- The choices ---------------------------------------------------------
    private fun buildLeft() {
        leftPane.removeAllViews()
        section("1  TECHNIQUE")
        strip(rows.filter { it[0] == "T" }.map { t ->
            val i = t[1].toInt(); val ok = t[4] == "1"
            card(t[2], if (ok) "${t[6]} strikes" else "Needs " + t[5].replace(" Blacksmith level ", " Lv "), i == technique, ok, 160) { technique = i; refresh() }
        })
        section("2  WHAT TO MAKE")
        // One row per group (Blades, Hafted, Ranged and fist, Shields, Armour), in the engine's order.
        val items = rows.filter { it[0] == "I" }
        for (group in items.map { it.getOrElse(5) { "" } }.distinct()) {
            if (group.isNotEmpty()) leftPane.addView(text(group.uppercase(), 9f, R.color.rifts_text_dim).apply { setPadding(0, px(4), 0, px(2)) })
            strip(items.filter { it.getOrElse(5) { "" } == group }.map { b ->
                val i = b[1].toInt()
                card(b[2], if (b.getOrNull(4) == "1") "armour" else "${b[3]} bars", i == blueprint, true, 100) { blueprint = i; refresh() }
            })
        }
        if (rows.any { it[0] == "I" && it[1] == "$blueprint" && it.getOrNull(4) == "1" }) {
            // Armour: how heavy. Heavier takes more metal and gives more Defence.
            val about = listOf("Light: less Defence, more mana", "Medium: a bit of everything", "Heavy: most Defence, needs Constitution")
            strip(listOf("Light", "Medium", "Heavy").mapIndexed { i, w ->
                card(w, about[i].substringAfter(": "), i == weight, true, 150) { weight = i; refresh() }
            })
        }
        val pv = (preview(technique, blueprint, metal, stone, stones, mask, weight) ?: emptyArray()).map { it.split("|") }
        maxProps = pv.firstOrNull { it[0] == "C" }?.getOrNull(3)?.toIntOrNull() ?: 1
        // Drop picks past what this smith and technique allow.
        while (Integer.bitCount(mask) > maxProps) mask = mask and (Integer.highestOneBit(mask)).inv()
        section("3  PROPERTIES  (choose up to $maxProps)")
        strip(rows.filter { it[0] == "P" }.map { p ->
            val i = p[1].toInt(); val on = mask and (1 shl i) != 0
            card(p[2], if (on) "chosen" else "", on, true, 110) {
                mask = if (on) mask and (1 shl i).inv()
                       else if (Integer.bitCount(mask) < maxProps) mask or (1 shl i) else mask
                refresh()
            }
        })
        section("4  METAL")
        strip(rows.filter { it[0] == "M" }.map { m ->
            val i = m[1].toInt(); val ok = m[4] == "1"
            card(m[2], if (ok) "${m[3]} bars" else "Rank too low", i == metal, ok, 110) { metal = i; refresh() }
        })
        section("5  MANA STONES  (up to $maxStones)")
        strip(rows.filter { it[0] == "G" }.map { g ->
            val i = g[1].toInt()
            card(g[2], "${g[3]} held", i == stone, true, 100) { stone = i; refresh() }
        })
        val count = LinearLayout(ctx).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_VERTICAL }
        count.addView(button("−", R.drawable.pause_row_button) { stones = (stones - 1).coerceAtLeast(0); refresh() }, LinearLayout.LayoutParams(px(46), px(38)))
        count.addView(text("$stones placed", 13f, R.color.rifts_gold_light).apply { gravity = Gravity.CENTER }, LinearLayout.LayoutParams(px(110), -2))
        count.addView(button("+", R.drawable.pause_row_button) { stones = (stones + 1).coerceAtMost(maxStones); refresh() }, LinearLayout.LayoutParams(px(46), px(38)))
        leftPane.addView(count, LinearLayout.LayoutParams(-2, -2).apply { topMargin = px(4) })
    }

    // --- The preview -----------------------------------------------------------
    private fun buildPreview() {
        rightPane.removeAllViews()
        actions.removeAllViews()
        val pv = (preview(technique, blueprint, metal, stone, stones, mask, weight) ?: emptyArray()).map { it.split("|") }
        val t = rows.firstOrNull { it[0] == "T" && it[1] == "$technique" }
        val b = rows.firstOrNull { it[0] == "I" && it[1] == "$blueprint" }
        val m = rows.firstOrNull { it[0] == "M" && it[1] == "$metal" }
        rightPane.addView(text((if (b?.getOrNull(4) == "1") listOf("Light", "Medium", "Heavy")[weight] + " " else "") + "${m?.get(2) ?: ""} ${b?.get(2) ?: ""}", 17f, R.color.rifts_gold_light).apply { typeface = cinzel() })
        if (t != null) {
            rightPane.addView(text(t[2], 12f, R.color.rifts_gold))
            rightPane.addView(text(t[3], 11f, R.color.rifts_text_dim).apply { setPadding(0, px(2), 0, px(6)) })
        }
        rightPane.addView(heading("WHAT IT CAN COME OUT AS"))
        for (r in pv.filter { it[0] == "R" }) rightPane.addView(rangeRow(r[1], r[2].toFloat(), r[3].toFloat(), null, false))
        val c = pv.firstOrNull { it[0] == "C" } ?: return
        rightPane.addView(heading("COST"))
        val stoneName = rows.firstOrNull { it[0] == "G" && it[1] == "$stone" }?.get(2) ?: ""
        rightPane.addView(text("${c[2]} ${m?.get(2) ?: ""} bars  ·  " +
            (if (stones > 0) "$stones $stoneName stone${if (stones > 1) "s" else ""}  ·  " else "") + "${c[1]} gold", 12f, R.color.rifts_text))
        rightPane.addView(text("Strike well and each stat lands near the top of its range. Luck gives up to a ${c[5]}% chance per stat of breaking past it, " +
            "on perfect blows only. Skipping the anvil gives steady, middling work, and Luck no chance.", 11f, R.color.rifts_text_dim).apply { setPadding(0, px(8), 0, 0) })
        val ok = c.getOrNull(6) == "1"
        if (!ok) rightPane.addView(text(c.getOrElse(7) { "" }, 12f, R.color.rifts_gold).apply { setPadding(0, px(8), 0, 0) })
        val strikes = t?.getOrNull(6)?.toIntOrNull() ?: 3
        val play = button("STRIKE THE STEEL", R.drawable.ui_button_gold_small) {
            anvil.start(t?.get(2) ?: "", strikes, t?.getOrNull(7)?.toFloatOrNull() ?: 1f, t?.getOrNull(8)?.toFloatOrNull() ?: 1.7f) { blows ->
                anvil.visibility = View.GONE
                finish(blows)
            }
        }.apply { isEnabled = ok; alpha = if (ok) 1f else 0.45f }
        actions.addView(play, LinearLayout.LayoutParams(0, px(44), 1.3f))
        val skip = button("SKIP THE ANVIL", R.drawable.pause_row_button) { finish(FloatArray(0)) }.apply { isEnabled = ok; alpha = if (ok) 1f else 0.45f }
        actions.addView(skip, LinearLayout.LayoutParams(0, px(44), 1f).apply { leftMargin = px(6) })
    }

    private fun finish(blows: FloatArray) {
        val out = (make(technique, blueprint, metal, stone, stones, mask, weight, blows) ?: emptyArray()).map { it.split("|") }
        showingResult = true
        rightPane.removeAllViews()
        actions.removeAllViews()
        val err = out.firstOrNull { it[0] == "E" }
        if (err != null) {
            rightPane.addView(text(err.getOrElse(1) { "The forge wouldn't take it." }, 13f, R.color.rifts_gold))
            actions.addView(button("BACK", R.drawable.pause_row_button) { showingResult = false; refresh() }, LinearLayout.LayoutParams(-1, px(44)))
            return
        }
        val n = out.firstOrNull { it[0] == "N" }
        rightPane.addView(text(n?.getOrNull(1) ?: "", 17f, R.color.rifts_gold_light).apply { typeface = cinzel() })
        val x = out.firstOrNull { it[0] == "X" }
        val acc = x?.getOrNull(2)?.toFloatOrNull() ?: -1f
        rightPane.addView(text(
            if (acc < 0f) "You skipped the anvil: steady work, landing in the middle of each range. No chance for Luck."
            else "Your blows: ${blows.joinToString("  ·  ") { "${(it * 100).roundToInt()}%" }}  (average ${(acc * 100).roundToInt()}% of perfect)",
            11f, R.color.rifts_text_dim).apply { setPadding(0, px(2), 0, px(4)) })
        rightPane.addView(heading("WHERE IT LANDED"))
        var lucky = 0
        for (r in out.filter { it[0] == "R" }) {
            val over = r.getOrNull(5) == "1"
            if (over) lucky++
            rightPane.addView(rangeRow(r[1], r[2].toFloat(), r[3].toFloat(), r[4].toFloat(), over))
        }
        if (lucky > 0) rightPane.addView(text("Luck! $lucky stat${if (lucky > 1) "s" else ""} broke past the limit.", 12f, R.color.rifts_gold).apply { setPadding(0, px(6), 0, 0) })
        rightPane.addView(text("+${x?.getOrNull(1) ?: "0"} Smithing XP  ·  in your inventory", 11f, R.color.rifts_text_dim).apply { setPadding(0, px(6), 0, 0) })
        actions.addView(button("FORGE ANOTHER", R.drawable.ui_button_gold_small) { showingResult = false; refresh() },
            LinearLayout.LayoutParams(-1, px(44)).apply { topMargin = px(10) })
        // Header (gold, metal counts) moved.
        rows = (options() ?: emptyArray()).map { it.split("|") }
        rows.firstOrNull { it[0] == "S" }?.let { s -> header.text = "${s[2]} smith  ·  Smithing ${s[1]}  ·  Luck ${s[3]}  ·  ${s[4]} gold" }
        buildLeft()
    }

    // A stat's range as a bar, with where it landed (value) marked.
    private fun rangeRow(name: String, lo: Float, hi: Float, value: Float?, over: Boolean): View {
        val row = LinearLayout(ctx).apply { orientation = LinearLayout.VERTICAL; setPadding(0, px(3), 0, px(3)) }
        val pct = name == "Block"
        fun show(v: Float) = if (pct) "${(v * 100).roundToInt()}%" else if (v >= 10) "${v.roundToInt()}" else String.format("%.1f", v)
        val label = if (value == null) "$name   ${show(lo)} – ${show(hi)}" else "$name   ${show(value)}   (range ${show(lo)} – ${show(hi)})"
        row.addView(text(label, 12f, if (over) R.color.rifts_gold else R.color.rifts_text))
        row.addView(RangeBar(ctx, if (value == null) -1f else ((value - lo) / (hi - lo).coerceAtLeast(0.0001f)), over),
            LinearLayout.LayoutParams(-1, px(10)).apply { topMargin = px(2) })
        return row
    }

    private class RangeBar(c: Context, val at: Float, val over: Boolean) : View(c) {
        private val p = android.graphics.Paint(android.graphics.Paint.ANTI_ALIAS_FLAG)
        override fun onDraw(canvas: android.graphics.Canvas) {
            val w = width.toFloat(); val h = height.toFloat(); val r = h / 2
            val inner = w * 0.86f   // the range; past it, Luck's overflow
            p.color = android.graphics.Color.argb(120, 90, 70, 40)
            canvas.drawRoundRect(0f, 0f, inner, h, r, r, p)
            p.color = android.graphics.Color.argb(60, 227, 184, 92)
            canvas.drawRoundRect(inner + 3, 0f, w, h, r, r, p)
            if (at >= 0f) {
                val x = if (over) inner + (w - inner) * 0.6f else inner * at.coerceIn(0f, 1f)
                p.color = if (over) android.graphics.Color.rgb(255, 236, 150) else android.graphics.Color.rgb(227, 184, 92)
                canvas.drawRoundRect(0f, 0f, x.coerceAtLeast(h), h, r, r, p)
            }
        }
    }

    // --- Pieces ------------------------------------------------------------------
    private fun section(s: String) = leftPane.addView(text(s, 11f, R.color.rifts_gold).apply {
        letterSpacing = 0.12f; setTypeface(typeface, Typeface.BOLD); setPadding(0, px(10), 0, px(4))
    })

    private fun strip(cards: List<View>) {
        val row = LinearLayout(ctx).apply { orientation = LinearLayout.HORIZONTAL }
        for (c in cards) row.addView(c)
        leftPane.addView(HorizontalScrollView(ctx).apply { isHorizontalScrollBarEnabled = false; addView(row) })
    }

    private fun card(title: String, sub: String, selected: Boolean, enabled: Boolean, widthDp: Int, click: () -> Unit): View =
        LinearLayout(ctx).apply {
            orientation = LinearLayout.VERTICAL
            gravity = Gravity.CENTER
            setBackgroundResource(if (selected) R.drawable.slot_selected else R.drawable.creator_box)
            setPadding(px(8), px(6), px(8), px(6))
            alpha = if (enabled) 1f else 0.5f
            isClickable = true
            setOnClickListener { if (enabled) click() }
            addView(text(title, 12f, if (selected) R.color.rifts_gold_light else R.color.rifts_text).apply { gravity = Gravity.CENTER })
            if (sub.isNotEmpty()) addView(text(sub, 10f, R.color.rifts_text_dim).apply { gravity = Gravity.CENTER })
            layoutParams = LinearLayout.LayoutParams(px(widthDp), px(46)).apply { rightMargin = px(6) }
        }

    private fun heading(s: String) = text(s, 11f, R.color.rifts_gold).apply {
        letterSpacing = 0.12f; setTypeface(typeface, Typeface.BOLD); setPadding(0, px(8), 0, px(3))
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
