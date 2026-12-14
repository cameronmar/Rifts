package com.example.rifts

import android.content.Context
import android.graphics.Color
import android.graphics.Typeface
import android.graphics.drawable.GradientDrawable
import android.view.Gravity
import android.view.View
import android.widget.Button
import android.widget.FrameLayout
import android.widget.LinearLayout
import android.widget.ProgressBar
import android.widget.ScrollView
import android.widget.TextView
import androidx.core.content.ContextCompat
import androidx.core.content.res.ResourcesCompat

// The Research Hall (ResearchSystem.h; docs/TERRITORY_BRIEF.md section 8):
// the researchers at work (each paid a day at a time: one whose wage has run
// out pauses, keeps its progress, and resumes when paid), and the three trees
// to start studies from. Shows rows and sends requests; the rules are native.
// Native side: getResearchRows() / researchAction() (Renderer.h has the rows).
class ResearchScreen(
    context: Context,
    private val rows: () -> Array<String>?,
    private val act: (String, String, Int) -> String,
    private val debug: Boolean,
    private val close: () -> Unit,
) {
    private val ctx = context
    private val dp = context.resources.displayMetrics.density
    private val handler = android.os.Handler(android.os.Looper.getMainLooper())
    private val header = TextView(context).apply { textSize = 11f; setTextColor(Color.rgb(236, 222, 190)) }
    private val slotsRow = LinearLayout(context).apply { orientation = LinearLayout.HORIZONTAL }
    private val trees = LinearLayout(context).apply { orientation = LinearLayout.HORIZONTAL }
    private var key = ""

    val view = FrameLayout(context).apply {
        setBackgroundResource(R.drawable.screen_backdrop_ornate)
        isClickable = true
        visibility = View.GONE
        val top = LinearLayout(context).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            setBackgroundResource(R.drawable.tab_active)
            setPadding(px(18), px(3), px(8), px(3))
        }
        top.addView(text("RESEARCH HALL", 15f, R.color.rifts_gold).apply { typeface = cinzel() })
        top.addView(header, LinearLayout.LayoutParams(0, -2, 1f).apply { leftMargin = px(14) })
        if (debug) top.addView(button("SLOT 3 (DEBUG)") { send("slot3", "", 0) }, LinearLayout.LayoutParams(px(120), px(36)).apply { rightMargin = px(6) })
        top.addView(button("BACK") { close() }, LinearLayout.LayoutParams(px(86), px(36)))
        addView(top, FrameLayout.LayoutParams(-1, -2).apply { leftMargin = px(24); rightMargin = px(24); topMargin = px(4) })
        val body = LinearLayout(context).apply { orientation = LinearLayout.VERTICAL }
        body.addView(slotsRow, LinearLayout.LayoutParams(-1, px(84)))
        body.addView(ScrollView(context).apply { addView(trees) }, LinearLayout.LayoutParams(-1, 0, 1f).apply { topMargin = px(6) })
        addView(body, FrameLayout.LayoutParams(-1, -1).apply { leftMargin = px(24); rightMargin = px(24); topMargin = px(52); bottomMargin = px(8) })
    }

    private val tick = object : Runnable {
        override fun run() { if (view.visibility == View.VISIBLE) { refresh(); handler.postDelayed(this, 1000) } }
    }

    fun show() { view.visibility = View.VISIBLE; key = ""; refresh(); handler.removeCallbacks(tick); handler.postDelayed(tick, 1000) }
    fun hide() { handler.removeCallbacks(tick) }

    private fun refresh() {
        val all = rows() ?: return
        val s = all.firstOrNull { it.startsWith("S|") }?.split("|") ?: return
        val open = s[1].toInt(); val hall = s[3].toInt(); val slot2At = s[4]; val wage = s[6]
        header.text = (if (hall < 1) "Build the Research Hall in your town to begin." else "Hall level $hall  ·  researchers $open of ${s[2]} (a second at hall level $slot2At)") +
            "  ·  wage $wage gold a day each  ·  ${s[7]} gold"
        val slots = all.filter { it.startsWith("R|") }.map { it.split("|") }
        val studies = all.filter { it.startsWith("N|") }.map { it.split("|") }
        // Rebuilt when something changed; the progress and pay times tick in place.
        val k = open.toString() + slots.joinToString { it[2] + it[5] } + studies.joinToString { it[7] } + s[7]
        if (k != key) { key = k; build(open, slots, studies, wage) } else tickSlots(slots)
    }

    private val bars = mutableListOf<Pair<ProgressBar, TextView>>()

    private fun build(open: Int, slots: List<List<String>>, studies: List<List<String>>, wage: String) {
        slotsRow.removeAllViews(); bars.clear()
        for (i in 0 until 3) {
            val sl = slots.getOrNull(i) ?: continue
            val card = card()
            if (i >= open) {
                card.addView(text("Researcher ${i + 1}", 12f, R.color.rifts_text))
                card.addView(text(if (i == 1) "Opens at hall level 3" else "A permanent unlock (later)", 10f, R.color.rifts_text))
            } else if (sl[2].isEmpty()) {
                card.addView(text("Researcher ${i + 1}: idle", 12f, R.color.rifts_gold_light))
                card.addView(text("Start a study below", 10f, R.color.rifts_text))
            } else {
                card.addView(text(sl[3], 12f, R.color.rifts_gold_light))
                // The kit's recessed steel trough with its glossy gold fill (slider_track), not the system bar.
                val bar = ProgressBar(ctx, null, android.R.attr.progressBarStyleHorizontal).apply {
                    max = 1000
                    progressDrawable = ctx.getDrawable(R.drawable.slider_track)
                }
                card.addView(bar, LinearLayout.LayoutParams(-1, px(10)))
                val line = text("", 10f, R.color.rifts_text)
                card.addView(line)
                card.addView(button("PAY A DAY ($wage g)") { send("pay", "", i) }, LinearLayout.LayoutParams(-1, px(28)))
                bars.add(bar to line)
            }
            slotsRow.addView(card, LinearLayout.LayoutParams(0, -1, 1f).apply { rightMargin = px(6) })
        }
        tickSlots(slots)
        trees.removeAllViews()
        val names = listOf("THE FORGE (THE COLLAR-SMITH)", "CASTING (ENNIS)", "THE NETWORK (TAMSIN)")
        for (t in 0 until 3) {
            val col = LinearLayout(ctx).apply { orientation = LinearLayout.VERTICAL }
            col.addView(text(names[t], 11f, R.color.rifts_gold).apply { typeface = cinzel() })
            for (n in studies.filter { it[2] == t.toString() }) {
                val c = card()
                c.addView(text(n[3], 12f, if (n[7] == "done") R.color.rifts_gold else R.color.rifts_gold_light))
                c.addView(text(n[4], 10f, R.color.rifts_text))
                when (n[7]) {
                    "done" -> c.addView(text("Known", 10f, R.color.rifts_gold))
                    "busy" -> c.addView(text("Under way", 10f, R.color.rifts_text))
                    "locked" -> c.addView(text("Needs ${n[8]}", 10f, R.color.rifts_text))
                    else -> c.addView(button("START: ${n[5]} g, ${n[6]} h") { send("start", n[1], 0) }, LinearLayout.LayoutParams(-1, px(30)))
                }
                col.addView(c, LinearLayout.LayoutParams(-1, -2).apply { topMargin = px(5) })
            }
            trees.addView(col, LinearLayout.LayoutParams(0, -2, 1f).apply { rightMargin = px(6) })
        }
    }

    private fun tickSlots(slots: List<List<String>>) {
        var b = 0
        for (sl in slots) {
            if (sl[2].isEmpty() || b >= bars.size) continue
            val (bar, line) = bars[b++]
            bar.progress = ((sl[4].toFloatOrNull() ?: 0f) * 1000).toInt()
            val left = sl[6].toLongOrNull() ?: 0L
            line.text = "${((sl[4].toFloatOrNull() ?: 0f) * 100).toInt()}%  ·  " +
                (if (sl[5] == "1") "PAUSED: the wage has run out" else "paid for ${left / 3600} h ${(left % 3600) / 60} min")
        }
    }

    private fun send(action: String, id: String, slot: Int) {
        val r = act(action, id, slot)
        UiKit.toast(ctx, r.substringAfter("|"))
        key = ""
        refresh()
    }

    private fun card() = LinearLayout(ctx).apply {
        orientation = LinearLayout.VERTICAL
        setPadding(px(8), px(5), px(8), px(5))
        background = UiKit.box(context, UiKit.Box.PLAIN)
    }

    private fun button(label: String, click: () -> Unit) = Button(ctx).apply {
        text = label; textSize = 9.5f; setBackgroundResource(R.drawable.btn_fantasy); isAllCaps = false
        setTextColor(ContextCompat.getColor(ctx, R.color.rifts_text)); setPadding(px(2), 0, px(2), 0)
        setOnClickListener { click() }
    }

    private fun text(s: String, size: Float, colour: Int) = TextView(ctx).apply { text = s; textSize = size; setTextColor(ContextCompat.getColor(ctx, colour)) }
    private fun cinzel() = ResourcesCompat.getFont(ctx, R.font.cinzel) ?: Typeface.DEFAULT_BOLD
    private fun px(v: Int) = (v * dp).toInt()
}
