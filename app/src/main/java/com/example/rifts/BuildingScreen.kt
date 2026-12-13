package com.example.rifts

import android.content.Context
import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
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

// A building of the player's settlement (docs/SETTLEMENT.md), opened by
// walking up to its plot. It works like the forge's screens:
//   the building's picture behind everything (ui/buildings/<key>.jpg,
//     rendered by tools/settlements/building_pictures.py);
//   a row of boxes for what the next level costs (gold, bars, components,
//     the crew it's sized for and the time), lit when the player has enough;
//   down the left, the town's people and builders and what they do here;
//   in the middle, what the building does now and at the next level, and
//     while a level is going up a bar that fills as the builders work;
//   below, BUILD / UPGRADE / CANCEL and what a finished building is for
//     (the smithy, the market, the healer, selling food);
//   at the Hall, the people are put to work: - 1 / + 1 for each job.
// A level finished while the screen is open goes off in a burst of light.
//
// Native side: Renderer::getBuildingCard (the build itself) and
// getSettlementRows (what the building is for; its first row, the build, is
// skipped here). Buttons send settlementAction().
// Test modes' free building (Town::gFreeBuilds): the costs are shown but not taken.
object TestBuild { @Volatile var free = false }

class BuildingScreen(
    context: Context,
    private val sound: (String) -> Unit,
    private val card: (Int) -> Array<String>?,
    private val rows: (Int) -> Array<String>?,
    private val action: (Int, Int) -> Boolean,
    private val use: (Int) -> Unit,          // SettlementAction::TOWN_USE: the smithy, the market, the healer
    private val close: () -> Unit
) {
    private val ctx = context
    private val dp = context.resources.displayMetrics.density
    private var plot = -1
    private var shownKey = ""
    private var lastLevel = -1               // to notice a level finishing while the screen is open
    private var note = ""
    private val pictures = HashMap<String, Bitmap?>()

    private val backdrop = ImageView(context).apply {
        scaleType = ImageView.ScaleType.CENTER_CROP
        setColorFilter(Color.argb(125, 0, 0, 0), android.graphics.PorterDuff.Mode.SRC_ATOP)
    }
    private val title = text("", 16f, R.color.rifts_gold).apply { typeface = cinzel() }
    private val header = text("", 12f, R.color.rifts_text)
    private val boxes = LinearLayout(context).apply { orientation = LinearLayout.HORIZONTAL }
    private val town = SmithPanel(context, "people", "technique")
    private val stageTitle = text("", 18f, R.color.rifts_gold_light).apply { typeface = cinzel() }
    private val nowLine = text("", 12f, R.color.rifts_text)
    private val nextLine = text("", 12f, R.color.rifts_gold_light)
    private val bar = BuildBar(context)
    private val timeLine = text("", 12f, R.color.rifts_text)
    private val extra = LinearLayout(context).apply { orientation = LinearLayout.VERTICAL }
    private val noteLine = text("", 12f, R.color.rifts_gold)
    private val actions = LinearLayout(context).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_HORIZONTAL }
    private val fx = BurstView(context)

    val view = FrameLayout(context).apply {
        setBackgroundColor(Color.BLACK)
        isClickable = true
        visibility = View.GONE
        addView(backdrop, FrameLayout.LayoutParams(-1, -1))
        val page = LinearLayout(context).apply { orientation = LinearLayout.VERTICAL; setPadding(px(30), px(6), px(30), px(8)) }
        val top = LinearLayout(context).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            setBackgroundResource(R.drawable.tab_active)
            setPadding(px(20), px(4), px(8), px(4))
        }
        top.addView(title)
        top.addView(header, LinearLayout.LayoutParams(0, -2, 1f).apply { leftMargin = px(16) })
        top.addView(button("BACK", R.drawable.btn_fantasy) { close() }, LinearLayout.LayoutParams(px(92), px(38)))
        page.addView(top)
        page.addView(boxes, LinearLayout.LayoutParams(-1, px(66)).apply { topMargin = px(8) })

        val stage = LinearLayout(context).apply {
            orientation = LinearLayout.VERTICAL
            background = UiKit.box(context, UiKit.Box.PLAIN)
            setPadding(px(16), px(8), px(16), px(8))
        }
        val body = LinearLayout(context).apply { orientation = LinearLayout.VERTICAL }
        body.addView(stageTitle)
        body.addView(nowLine, LinearLayout.LayoutParams(-1, -2).apply { topMargin = px(2) })
        body.addView(nextLine, LinearLayout.LayoutParams(-1, -2).apply { topMargin = px(2) })
        body.addView(bar, LinearLayout.LayoutParams(-1, px(16)).apply { topMargin = px(6) })
        body.addView(timeLine, LinearLayout.LayoutParams(-1, -2).apply { topMargin = px(2) })
        body.addView(extra, LinearLayout.LayoutParams(-1, -2).apply { topMargin = px(4) })
        body.addView(noteLine)
        stage.addView(ScrollView(context).apply { addView(body) }, LinearLayout.LayoutParams(-1, -1))
        val across = LinearLayout(context).apply { orientation = LinearLayout.HORIZONTAL }
        across.addView(town.view, LinearLayout.LayoutParams(px(200), -1))
        across.addView(stage, LinearLayout.LayoutParams(0, -1, 1f).apply { leftMargin = px(8) })
        page.addView(across, LinearLayout.LayoutParams(-1, 0, 1f).apply { topMargin = px(8); bottomMargin = px(8) })
        page.addView(actions)
        addView(page, FrameLayout.LayoutParams(-1, -1))
        addView(fx, FrameLayout.LayoutParams(-1, -1))
    }

    fun show(plot: Int) {
        this.plot = plot
        lastLevel = -1
        note = ""
        refresh()
    }

    // Called once a second while the screen is up, so timers run and a finished level is noticed.
    fun refresh() {
        val c = (card(plot) ?: emptyArray()).map { it.split("|") }
        val b = c.firstOrNull { it[0] == "B" } ?: return
        val founded = b.getOrNull(7) == "1"
        val level = b[3].toIntOrNull() ?: 0; val max = b[4].toIntOrNull() ?: 0
        val counted = b[5] == "1"

        if (b[1] != shownKey) {
            shownKey = b[1]
            backdrop.setImageBitmap(pictures.getOrPut(shownKey) {
                try { ctx.assets.open("ui/buildings/$shownKey.jpg").use { android.graphics.BitmapFactory.decodeStream(it) } } catch (e: Exception) { null }
            })
        }
        title.text = b[2]
        header.text = when {
            !founded -> "Nothing built yet"
            counted -> "$level built, room for ${b[6]}"
            level == 0 -> "An empty plot"
            else -> "Level $level of $max"
        }

        // A level went up while we were looking: light and sparks.
        if (lastLevel in 0 until level) {
            fx.burst(view.width * 0.5f, view.height * 0.6f, 1.2f)
            sound("level_up"); sound("anvil")
            note = if (counted) "Another one stands." else "Level $level is built!"
            stageTitle.scaleX = 1.4f; stageTitle.scaleY = 1.4f; stageTitle.pivotX = 0f
            stageTitle.animate().scaleX(1f).scaleY(1f).setDuration(600).start()
        }
        lastLevel = level

        c.firstOrNull { it[0] == "P" }?.let { p ->
            // The limit is the houses' room or what the farms feed, whichever is less: say which way it's heading.
            val people = p[1].toIntOrNull() ?: 0; val limit = p[2].toIntOrNull() ?: 0
            val drift = when {
                people > limit -> " Room or food for only $limit: ${people - limit} will leave. More farmers or houses keep them."
                people < limit -> " Room and food for $limit: more will come."
                else -> " The Hall puts them to work."
            }
            town.set("PEOPLE ${p[1]} of ${p[2]}", "Farmers ${p[4]}, miners ${p[5]}, idle ${p[6]}. Food ${p[7]} of ${p[8]}.$drift",
                "BUILDERS ${p[3]}", "They raise every level. More than the crew it's sized for is faster, up to twice; none and it stops.")
        }

        // What it costs: a box each, lit when there's enough. The crew is what the
        // time is sized for, not a price: fewer builders are slower, and only none stops it.
        // Once the level is going up it has been paid for.
        val costs = c.filter { it[0] == "C" && it.size >= 5 }
        val underWay = c.firstOrNull { it[0] == "T" }?.getOrNull(1) == "1"
        boxes.removeAllViews()
        for ((i, k) in costs.withIndex()) {
            val need = k[3].toIntOrNull(); val have = k[4].toIntOrNull()
            val crew = k[1] == "people"
            val enough = underWay || (TestBuild.free && !crew) || need == null || have == null || (if (crew) have > 0 else have >= need)
            val sub = when {
                have == null -> k[4]
                crew -> if (have >= (need ?: 0)) "$have at work" else if (have > 0) "$have at work: slower" else "none at work"
                underWay -> "paid"
                TestBuild.free -> "free: test run"
                else -> "you have $have"
            }
            boxes.addView(costBox(k[1], k[2].uppercase(), k[3], sub, enough),
                LinearLayout.LayoutParams(0, -1, 1f).apply { if (i > 0) leftMargin = px(6) })
        }
        boxes.visibility = if (costs.isEmpty()) View.INVISIBLE else View.VISIBLE

        val e = c.firstOrNull { it[0] == "E" }
        val t = c.firstOrNull { it[0] == "T" }
        val building = t?.getOrNull(1) == "1"
        stageTitle.text = when {
            !founded -> "Found your settlement"
            building -> if (counted) "Building another" else "Building level ${level + 1}"
            level >= max -> if (counted) "All built" else "Fully built"
            counted -> "Build one more"
            level == 0 -> "Build it"
            else -> "Level $level  →  ${level + 1}"
        }
        nowLine.text = e?.getOrNull(1) ?: ""
        val next = e?.getOrNull(2) ?: ""
        nextLine.text = if (next.isEmpty()) "" else if (founded) "Next: $next" else next
        nextLine.visibility = if (next.isEmpty()) View.GONE else View.VISIBLE
        bar.visibility = if (building) View.VISIBLE else View.GONE
        timeLine.visibility = if (building) View.VISIBLE else View.GONE
        if (building) {
            bar.set(t?.getOrNull(3)?.toFloatOrNull() ?: 0f, (t?.getOrNull(2)?.toLongOrNull() ?: 0L) >= 0)
            timeLine.text = "${t?.getOrNull(5) ?: ""}  ·  ${t?.getOrNull(4) ?: "0"} builders at work"
        }

        // The build button, then what the building is for.
        actions.removeAllViews()
        val a = c.firstOrNull { it[0] == "A" }
        var why = ""
        if (a != null && a.size >= 6) {
            val act = a[1].toIntOrNull() ?: -1; val arg = a[2].toIntOrNull() ?: 0; val ok = a[4] == "1"
            why = a[5]
            actions.addView(button(a[3], R.drawable.ui_button_gold_small) {
                val done = action(act, arg)
                if (done) sound(if (act == 2) "tap" else "steel_down")
                if (done && act == 0) close()            // founded: back out to watch the Hall go up
                else { note = ""; refresh() }
            }.apply { isEnabled = ok; alpha = if (ok) 1f else 0.4f }, LinearLayout.LayoutParams(px(240), px(46)))
        }
        extra.removeAllViews()
        if (founded) for (r in (rows(plot) ?: emptyArray()).drop(1).map { it.split("|") }.filter { it.size >= 6 }) {
            val act = r[0].toIntOrNull() ?: continue; val arg = r[1].toIntOrNull() ?: continue
            val ok = r[5] == "1"
            when {
                r.size >= 9 -> extra.addView(stepper(r, act, arg))          // the Hall's labour: - 1 / + 1
                r[4].isEmpty() -> extra.addView(info(r[2], r[3]))
                else -> actions.addView(button("${r[4]}  ·  ${r[2].uppercase()}", R.drawable.pause_row_button) {
                    // Say what happened: these buttons change nothing on this screen.
                    if (act == 6) {
                        use(arg)
                        if (arg == 7) { sound("level_up"); note = "The healer sees to you: health, mana and stamina are full."; refresh() }
                    } else {
                        val done = action(act, arg)
                        if (done) sound("coin")
                        note = if (act == 3) (if (done) "Food sold at the market." else "There's no food to sell.") else ""
                        refresh()
                    }
                }.apply { isEnabled = ok; alpha = if (ok) 1f else 0.4f }, LinearLayout.LayoutParams(px(210), px(46)).apply { leftMargin = px(10) })
            }
        }
        noteLine.text = listOf(note, why).filter { it.isNotEmpty() }.joinToString("  ·  ")
        noteLine.visibility = if (noteLine.text.isEmpty()) View.GONE else View.VISIBLE
    }

    // --- Pieces ------------------------------------------------------------------
    private fun costBox(icon: String, label: String, value: String, sub: String, enough: Boolean): View {
        val root = LinearLayout(ctx).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            // Enough: the box lit gold.
            setBackgroundResource(if (enough) R.drawable.slot_selected else R.drawable.creator_box)
            setPadding(px(7), px(4), px(6), px(4))
        }
        root.addView(ImageView(ctx).apply { ItemIcons.get(ctx, icon)?.let { setImageBitmap(it) } }, LinearLayout.LayoutParams(px(38), px(38)))
        val words = LinearLayout(ctx).apply { orientation = LinearLayout.VERTICAL }
        words.addView(text(label, 8f, R.color.rifts_gold).apply { letterSpacing = 0.1f; setTypeface(typeface, Typeface.BOLD); maxLines = 1 })
        words.addView(text(value, 13f, if (enough) R.color.rifts_gold_light else R.color.rifts_text).apply { maxLines = 1 })
        words.addView(text(sub, 9f, R.color.rifts_text_dim).apply { maxLines = 1; ellipsize = android.text.TextUtils.TruncateAt.END; if (!enough) setTextColor(Color.rgb(230, 110, 90)) })
        root.addView(words, LinearLayout.LayoutParams(0, -2, 1f).apply { leftMargin = px(5) })
        return root
    }

    private fun info(head: String, body: String): View = LinearLayout(ctx).apply {
        orientation = LinearLayout.VERTICAL
        setPadding(0, px(3), 0, px(3))
        addView(text(head.uppercase(), 10f, R.color.rifts_gold).apply { letterSpacing = 0.12f; setTypeface(typeface, Typeface.BOLD) })
        addView(text(body, 11f, R.color.rifts_text))
    }

    // "action|arg|title|body|+ 1|enabled|- 1|enabled|arg for - 1"
    private fun stepper(r: List<String>, act: Int, plus: Int): View = LinearLayout(ctx).apply {
        orientation = LinearLayout.HORIZONTAL
        gravity = Gravity.CENTER_VERTICAL
        setBackgroundResource(R.drawable.creator_box)
        setPadding(px(10), px(4), px(8), px(4))
        val words = LinearLayout(ctx).apply { orientation = LinearLayout.VERTICAL }
        words.addView(text(r[2], 13f, R.color.rifts_gold_light))
        words.addView(text(r[3].replace("\n", "  ·  "), 10f, R.color.rifts_text_dim))
        addView(words, LinearLayout.LayoutParams(0, -2, 1f))
        val minus = r[8].toIntOrNull()
        if (minus != null) addView(button("", R.drawable.creator_box) { if (action(act, minus)) sound("tap"); refresh() }
            .apply { background = UiKit.sign(ctx, false, R.drawable.creator_box); contentDescription = "Fewer"; isEnabled = r[7] == "1"; alpha = if (isEnabled) 1f else 0.35f }, LinearLayout.LayoutParams(px(54), px(38)))
        addView(button("", R.drawable.creator_box) { if (action(act, plus)) sound("tap"); refresh() }
            .apply { background = UiKit.sign(ctx, true, R.drawable.creator_box); contentDescription = "More"; isEnabled = r[5] == "1"; alpha = if (isEnabled) 1f else 0.35f }, LinearLayout.LayoutParams(px(54), px(38)).apply { leftMargin = px(6) })
        layoutParams = LinearLayout.LayoutParams(-1, -2).apply { bottomMargin = px(4) }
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

    // The level going up: a bar that fills as the builders work, an ember at
    // its head; grey and still when there are no builders on it.
    private class BuildBar(c: Context) : View(c) {
        private val dp = resources.displayMetrics.density
        private val p = Paint(Paint.ANTI_ALIAS_FLAG)
        private var done = 0f
        private var working = true
        fun set(done: Float, working: Boolean) { this.done = done.coerceIn(0f, 1f); this.working = working; invalidate() }
        override fun onDraw(c: Canvas) {
            val w = width.toFloat(); val h = height.toFloat(); val r = h / 2
            p.clearShadowLayer()
            val x = (w * done).coerceAtLeast(h)
            UiKit.bar(c, context, w, h, x / w, if (working) Color.rgb(227, 160, 70) else Color.rgb(110, 105, 100))
            if (working) {
                val pulse = 0.5f + 0.5f * kotlin.math.sin(System.nanoTime() / 2.2e8).toFloat()
                val ex = x - r; val er = r * (0.75f + 0.25f * pulse)
                p.shader = android.graphics.RadialGradient(ex, r, er * 2.2f,
                    intArrayOf(Color.argb((90 + 60 * pulse).toInt(), 255, 140, 40), Color.argb(0, 255, 90, 20)), null, android.graphics.Shader.TileMode.CLAMP)
                c.drawCircle(ex, r, er * 2.2f, p)
                p.shader = android.graphics.RadialGradient(ex - er * 0.2f, r - er * 0.25f, er,
                    intArrayOf(Color.rgb(255, 252, 230), Color.rgb(255, 200, 90), Color.rgb(200, 80, 20)), floatArrayOf(0f, 0.45f, 1f),
                    android.graphics.Shader.TileMode.CLAMP)
                c.drawCircle(ex, r, er, p)
                p.shader = null
                val t = (System.nanoTime() / 1e9 % 0.9).toFloat() / 0.9f   // a spark lifting off, every 0.9 s
                p.color = Color.argb((220 * (1f - t)).toInt(), 255, 210, 120)
                c.drawCircle(ex + er * 0.6f * t, r - h * 0.9f * t, maxOf(1f, dp * 1.2f * (1f - t)), p)
                postInvalidateOnAnimation()
            }
        }
    }
}
