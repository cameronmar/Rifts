package com.example.rifts

import android.content.Context
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.LinearGradient
import android.graphics.Paint
import android.graphics.Path
import android.graphics.Shader
import android.graphics.Typeface
import android.graphics.drawable.GradientDrawable
import android.view.Gravity
import android.view.View
import android.view.animation.OvershootInterpolator
import android.widget.Button
import android.widget.FrameLayout
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import androidx.core.content.ContextCompat
import androidx.core.content.res.ResourcesCompat
import kotlin.math.cos
import kotlin.math.sin

// Dungeon stages (DungeonStages.h, docs/DUNGEONS_AND_RAIDS.md): the dungeons
// down the left; the chosen one's ten stages on the right, each with the stars
// won on it, Normal or Hard, solo or with a band; START sends you in.
// After a stage the HUD shows `result` (stars, pay, and what next).
// Native side: getDungeonRows(), startDungeonStage(d, stage, tier, band),
// leaveDungeon(), takeStageResult() (Simulation.h has the formats).
class DungeonScreen(
    context: Context,
    private val rows: () -> Array<String>?,
    private val start: (Int, Int, Int, Boolean) -> Unit,
    private val trial: () -> Unit,
    private val leave: () -> Unit,
    private val inside: () -> Boolean,
    private val close: () -> Unit,
    private val sound: (String) -> Unit,
    private val startRift: (Int) -> Unit = {},
    private val fuse: (Int) -> String = { "" }
) {
    private val ctx = context
    private val dp = context.resources.displayMetrics.density
    private var picked = 0
    private var stage = 1
    private var tier = 0
    private var band = false
    // Rift runs (RiftRuns.h, docs/RIFT_RUNS.md): their own card at the top of the list.
    private var riftMode = false
    private var riftLevel = 1
    private var riftNote = ""
    private class Rift(val open: Boolean, val level: Int, val best: Int, val salvage: Int, val runs: Int, val limit: Int, val why: String,
                       val fuseU: Int, val fuseR: Int)
    private class RiftLevel(val level: Int, val enemy: Int, val names: String, val texts: List<String>, val lord: String, val hall: String)
    private var rift: Rift? = null
    private var riftLevels = listOf<RiftLevel>()

    private val list = LinearLayout(context).apply { orientation = LinearLayout.VERTICAL }
    private val about = text("", 12f, R.color.rifts_text)
    private val name = text("", 18f, R.color.rifts_gold).apply { typeface = cinzel() }
    private val tabs = LinearLayout(context).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_VERTICAL }
    private val ladder = LinearLayout(context).apply { orientation = LinearLayout.VERTICAL }
    private val info = text("", 12f, R.color.rifts_gold_light)
    private val board = text("", 11f, R.color.rifts_text)   // this stage's best scores on this phone
    private val startBtn = button("START") { go() }
    private val trialBtn = button("RANK TRIAL") { sound("coin"); trial() }
    private val leaveBtn = button("LEAVE STAGE") { sound("coin"); leave(); close() }

    val view = FrameLayout(context).apply {
        setBackgroundResource(R.drawable.screen_backdrop_ornate)
        isClickable = true
        visibility = View.GONE
        val top = LinearLayout(context).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            setBackgroundResource(R.drawable.tab_active)
            setPadding(px(20), px(4), px(8), px(4))
        }
        top.addView(text("DUNGEON STAGES", 16f, R.color.rifts_gold).apply { typeface = cinzel() }, LinearLayout.LayoutParams(0, -2, 1f))
        top.addView(leaveBtn, LinearLayout.LayoutParams(px(120), px(38)).apply { rightMargin = px(8) })
        top.addView(trialBtn, LinearLayout.LayoutParams(px(120), px(38)).apply { rightMargin = px(8) })
        top.addView(button("BACK") { close() }, LinearLayout.LayoutParams(px(92), px(38)))
        addView(top, FrameLayout.LayoutParams(-1, -2).apply { leftMargin = px(30); rightMargin = px(30); topMargin = px(6) })

        val body = LinearLayout(context).apply { orientation = LinearLayout.HORIZONTAL }
        body.addView(ScrollView(context).apply { addView(list) }, LinearLayout.LayoutParams(px(230), -1))
        val right = LinearLayout(context).apply {
            orientation = LinearLayout.VERTICAL
            setBackgroundResource(R.drawable.panel_card)
            setPadding(px(18), px(10), px(16), px(10))
        }
        right.addView(name)
        right.addView(about, LinearLayout.LayoutParams(-1, -2).apply { topMargin = px(2) })
        right.addView(tabs, LinearLayout.LayoutParams(-1, px(36)).apply { topMargin = px(6) })
        right.addView(ladder, LinearLayout.LayoutParams(-1, 0, 1f).apply { topMargin = px(4) })
        right.addView(board, LinearLayout.LayoutParams(-1, -2).apply { bottomMargin = px(2) })
        val foot = LinearLayout(context).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_VERTICAL }
        foot.addView(info, LinearLayout.LayoutParams(0, -2, 1f))
        foot.addView(startBtn, LinearLayout.LayoutParams(px(120), px(40)))
        right.addView(foot)
        body.addView(right, LinearLayout.LayoutParams(0, -1, 1f).apply { leftMargin = px(12) })
        addView(body, FrameLayout.LayoutParams(-1, -1).apply { leftMargin = px(30); rightMargin = px(30); topMargin = px(56); bottomMargin = px(8) })
    }

    private class Dungeon(val index: Int, val name: String, val where: String, val about: String, val unlock: Int, val open: Boolean,
                          val best: IntArray, val stars: Array<String>, val lo: Int, val hi: Int)
    private var dungeons = listOf<Dungeon>()
    private var trialOpen = false

    fun show() { refresh(); view.visibility = View.VISIBLE }
    fun showRift() { riftMode = true; riftLevel = Int.MAX_VALUE; riftNote = ""; show() }   // TEST MODES: straight to the rifts

    private fun refresh() {
        val all = rows() ?: return
        all.firstOrNull { it.startsWith("P|") }?.split("|")?.let { trialOpen = it.getOrNull(2) == "1" }
        val inArena = inside()
        trialBtn.visibility = if (trialOpen && !inArena) View.VISIBLE else View.GONE
        leaveBtn.visibility = if (inArena) View.VISIBLE else View.GONE
        dungeons = all.filter { it.startsWith("D|") }.map { r ->
            val f = r.split("|")
            Dungeon(f[1].toInt(), f[2], f[3], f[4], f[5].toInt(), f[6] == "1", intArrayOf(f[7].toInt(), f[8].toInt()),
                arrayOf(f[9], f[10]), f[11].toInt(), f[12].toInt())
        }
        rift = all.firstOrNull { it.startsWith("R|") }?.split("|")?.let { f ->
            Rift(f[1] == "1", f[2].toInt(), f[3].toInt(), f[4].toInt(), f[5].toInt(), f[6].toInt(), f.getOrNull(7) ?: "",
                f.getOrNull(8)?.toIntOrNull() ?: 10, f.getOrNull(9)?.toIntOrNull() ?: 25)
        }
        riftLevels = all.filter { it.startsWith("L|") }.map { r ->
            val f = r.split("|")
            RiftLevel(f[1].toInt(), f[2].toInt(), f[3], f[4].split(";").filter { it.isNotEmpty() }, f[5], f[6])
        }
        if (dungeons.isEmpty()) return
        picked = picked.coerceIn(0, dungeons.size - 1)
        list.removeAllViews()
        rift?.let { list.addView(riftCard(it), LinearLayout.LayoutParams(-1, px(84)).apply { bottomMargin = px(8) }) }
        for (d in dungeons) list.addView(dungeonCard(d), LinearLayout.LayoutParams(-1, px(84)).apply { bottomMargin = px(8) })
        if (riftMode && rift != null) { refreshRift(rift!!); return }
        val d = dungeons[picked]
        if (tier == 1 && d.best[0] < 10) tier = 0
        stage = stage.coerceIn(1, minOf(10, d.best[tier] + 1))
        name.text = d.name
        about.text = d.about
        tabs.removeAllViews()
        tabs.addView(tab("NORMAL", tier == 0, true) { tier = 0; stage = minOf(10, d.best[0] + 1); refresh() })
        tabs.addView(tab("HARD", tier == 1, d.best[0] >= 10) { if (d.best[0] >= 10) { tier = 1; stage = minOf(10, d.best[1] + 1); refresh() } })
        tabs.addView(View(ctx), LinearLayout.LayoutParams(px(18), 1))
        tabs.addView(tab("SOLO", !band, true) { band = false; refresh() })
        tabs.addView(tab("BAND OF 4", band, true) { band = true; refresh() })
        ladder.removeAllViews()
        for (row in 0..1) {
            val line = LinearLayout(ctx).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER }
            for (k in 1..5) {
                val n = row * 5 + k
                val stars = d.stars[tier].getOrNull(n - 1)?.digitToIntOrNull() ?: 0
                val open = d.open && n <= d.best[tier] + 1
                line.addView(StageMedal(ctx, n, stars, open, n == stage, n % 5 == 0, tier == 1).apply {
                    setOnClickListener { if (open) { stage = n; sound("coin"); refresh() } }
                }, LinearLayout.LayoutParams(0, -1, 1f))
            }
            ladder.addView(line, LinearLayout.LayoutParams(-1, 0, 1f))
        }
        // The hall (docs/DUNGEON_HALLS.md): a room per pull, at most four, then a boss in the arena.
        val pulls = minOf(4, 2 + (stage - 1) / 3)
        val level = d.lo + (d.hi - d.lo) * (stage - 1) / 9 + (if (tier == 1) 6 else 0)
        val par = 35 * pulls + 45
        val boss = when { stage == 10 -> "the dungeon's boss"; stage >= 5 -> "a captain"; else -> "an elite" }
        val top = Scores.top(ctx, d.index, tier, stage)
        board.text = if (top.isEmpty()) "Best scores: none yet. Score = speed against par, less the damage you take."
            else "Best scores:  " + top.take(3).mapIndexed { i, e -> "${i + 1}. ${"%,d".format(e.score)} (${e.secs / 60}:${"%02d".format(e.secs % 60)})" }.joinToString("    ")
        info.text = if (!d.open) "Opens at level ${d.unlock}"
            else "Stage $stage · $pulls rooms, then $boss · enemies level $level · par ${par / 60}:${"%02d".format(par % 60)}" +
                if (band) "\nBand: a bigger warband and half again the gold. Bandmates join when companions arrive; for now you hold all four places." else ""
        startBtn.isEnabled = d.open
        startBtn.alpha = if (d.open) 1f else 0.5f
    }

    // The rift panel: pick a level up to the highest open, see its currents and its lord, fuse salvage.
    private fun refreshRift(r: Rift) {
        riftLevel = riftLevel.coerceIn(1, maxOf(1, r.level))
        val lv = riftLevels.firstOrNull { it.level == riftLevel }
        name.text = "Rift Runs"
        about.text = "Its rooms, then its Tear-Lord, against the clock. Close it in time to open the next level (two under half the time). " +
            "A new tear, with new currents, after every run."
        tabs.removeAllViews()
        tabs.addView(tab("  −  ", false, r.open && riftLevel > 1) { if (riftLevel > 1) { riftLevel--; riftNote = ""; sound("coin"); refresh() } })
        tabs.addView(tab("LEVEL $riftLevel", true, r.open) {})
        tabs.addView(tab("  +  ", false, r.open && riftLevel < r.level) { if (riftLevel < r.level) { riftLevel++; riftNote = ""; sound("coin"); refresh() } })
        tabs.addView(tab("HIGHEST ${r.level}", false, r.open && riftLevel < r.level) { riftLevel = r.level; riftNote = ""; sound("coin"); refresh() })
        ladder.removeAllViews()
        if (!r.open) ladder.addView(text(r.why, 13f, R.color.rifts_gold_light))
        else if (lv != null) {
            ladder.addView(text("CURRENTS", 12f, R.color.rifts_gold).apply { typeface = cinzel() })
            for (t in lv.texts) ladder.addView(text("•  $t", 12f, R.color.rifts_text), LinearLayout.LayoutParams(-1, -2).apply { topMargin = px(1) })
            ladder.addView(text("At the end: the ${lv.lord}, in ${lv.hall}.", 12f, R.color.rifts_gold_light),
                LinearLayout.LayoutParams(-1, -2).apply { topMargin = px(4) })
        }
        if (r.open) {   // salvage, and fusing it into mana stones
            val row = LinearLayout(ctx).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_VERTICAL }
            row.addView(text("Salvage ${r.salvage}  ·  best ${if (r.best > 0) "${r.best}" else "none"}",
                12f, R.color.rifts_text), LinearLayout.LayoutParams(0, -2, 1f))
            row.addView(tab("FUSE ${r.fuseU}: UNCOMMON", false, r.salvage >= r.fuseU) { if (r.salvage >= r.fuseU) { sound("coin"); riftNote = fuse(1); refresh() } })
            row.addView(tab("FUSE ${r.fuseR}: RARE", false, r.salvage >= r.fuseR) { if (r.salvage >= r.fuseR) { sound("coin"); riftNote = fuse(2); refresh() } })
            ladder.addView(View(ctx), LinearLayout.LayoutParams(1, 0, 1f))
            ladder.addView(row, LinearLayout.LayoutParams(-1, px(32)))
        }
        val top = Scores.top(ctx, 99, 0, riftLevel)
        board.text = if (top.isEmpty()) "Best on this level: none yet."
            else "Best on this level:  " + top.take(3).mapIndexed { i, e -> "${i + 1}. ${"%,d".format(e.score)} (${e.secs / 60}:${"%02d".format(e.secs % 60)})" }.joinToString("    ")
        info.text = when {
            riftNote.isNotEmpty() -> riftNote
            !r.open || lv == null -> ""
            else -> "Rift $riftLevel · enemies level ${lv.enemy} · ${r.limit / 60}:${"%02d".format(r.limit % 60)} to push"
        }
        startBtn.isEnabled = r.open
        startBtn.alpha = if (r.open) 1f else 0.5f
    }

    private fun riftCard(r: Rift): View = LinearLayout(ctx).apply {
        orientation = LinearLayout.VERTICAL
        setPadding(px(12), px(8), px(10), px(8))
        isClickable = true
        setOnClickListener { riftMode = true; riftLevel = Int.MAX_VALUE; riftNote = ""; sound("coin"); refresh() }   // the highest open (refresh clamps)
        background = UiKit.box(context, if (riftMode) UiKit.Box.LIT else UiKit.Box.PLAIN)
        alpha = if (r.open) 1f else 0.55f
        addView(text("Rift Runs", 14f, R.color.rifts_gold_light).apply { typeface = cinzel() })
        addView(text("Endless · tears under the ground", 10f, R.color.rifts_text))
        addView(text(if (r.open) "Level ${r.level} open   ·   salvage ${r.salvage}" else "Shut for now", 11f, R.color.rifts_gold_light))
    }

    private fun go() {
        if (riftMode) {
            val r = rift ?: return
            if (!r.open) return
            sound("coin")
            startRift(riftLevel)
            return
        }
        val d = dungeons.getOrNull(picked) ?: return
        if (!d.open) return
        sound("coin")
        start(d.index, stage, tier, band)
    }

    private fun dungeonCard(d: Dungeon): View = LinearLayout(ctx).apply {
        orientation = LinearLayout.VERTICAL
        setPadding(px(12), px(8), px(10), px(8))
        isClickable = true
        setOnClickListener { riftMode = false; picked = dungeons.indexOf(d); stage = minOf(10, d.best[0] + 1); tier = 0; sound("coin"); refresh() }
        background = UiKit.box(context, if (!riftMode && d.index == dungeons.getOrNull(picked)?.index) UiKit.Box.LIT else UiKit.Box.PLAIN)
        alpha = if (d.open) 1f else 0.55f
        addView(text(d.name, 14f, R.color.rifts_gold_light).apply { typeface = cinzel() })
        addView(text(d.where, 10f, R.color.rifts_text))
        val total = d.stars.sumOf { s -> s.sumOf { it.digitToIntOrNull() ?: 0 } }
        addView(text(if (d.open) "★ $total / 60   ·   Normal ${d.best[0]}/10" + (if (d.best[0] >= 10) "   ·   Hard ${d.best[1]}/10" else "")
            else "Opens at level ${d.unlock}", 11f, R.color.rifts_gold_light))
    }

    private fun tab(s: String, on: Boolean, enabled: Boolean, click: () -> Unit) = TextView(ctx).apply {
        text = s; textSize = 11f; gravity = Gravity.CENTER
        setTextColor(if (on) Color.rgb(255, 236, 180) else Color.rgb(190, 170, 140))
        typeface = Typeface.DEFAULT_BOLD
        setPadding(px(12), 0, px(12), 0)
        alpha = if (enabled) 1f else 0.4f
        kitBackground(context.getDrawable(if (on) R.drawable.tab_active else R.drawable.tab_inactive)!!)
        setOnClickListener { click() }
        layoutParams = LinearLayout.LayoutParams(-2, px(30)).apply { rightMargin = px(6) }
    }

    // A stage on the ladder: a disc with its number and three stars under it;
    // captain and boss stages get a crown. Dim and locked until reached.
    private class StageMedal(c: Context, val n: Int, val stars: Int, val open: Boolean, val chosen: Boolean, val big: Boolean, val hard: Boolean) : View(c) {
        private val dp = resources.displayMetrics.density
        private val p = Paint(Paint.ANTI_ALIAS_FLAG)
        private val t = Paint(Paint.ANTI_ALIAS_FLAG).apply { textAlign = Paint.Align.CENTER; typeface = ResourcesCompat.getFont(c, R.font.cinzel) ?: Typeface.DEFAULT_BOLD }
        init { isClickable = true }
        override fun onDraw(c: Canvas) {
            val cx = width / 2f
            val r = minOf(width / 2f, height * 0.32f) - 4f * dp
            val cy = r + 6f * dp + r * 0.5f   // room above for the crown
            val rim = if (hard) Color.rgb(230, 90, 70) else Color.rgb(236, 196, 104)
            // The steel-and-gold socket ring (lit when chosen), not a painted circle and outline.
            val ring = context.getDrawable(if (chosen) R.drawable.ui_badge_lit else R.drawable.ui_socket_ring)!!
            val rr = (r * 1.18f).toInt()
            ring.setBounds((cx - rr).toInt(), (cy - rr).toInt(), (cx + rr).toInt(), (cy + rr).toInt())
            if (!open) ring.alpha = 150
            if (hard && open) ring.colorFilter = android.graphics.PorterDuffColorFilter(Color.rgb(255, 170, 150), android.graphics.PorterDuff.Mode.MULTIPLY)
            ring.draw(c)
            if (open) {
                t.textSize = r * 0.95f
                t.shader = LinearGradient(cx, cy - r * 0.5f, cx, cy + r * 0.5f, Color.rgb(255, 244, 200), Color.rgb(214, 150, 50), Shader.TileMode.CLAMP)
                t.setShadowLayer(2f * dp, 0f, 1.5f * dp, Color.BLACK)
                c.drawText("$n", cx, cy + t.textSize * 0.35f, t)
                t.shader = null; t.clearShadowLayer()
            } else padlock(c, cx, cy, r * 0.55f)
            // A crown over the captain's and the boss's stages.
            if (big) {
                p.style = Paint.Style.FILL
                val top0 = cy - r - 1f * dp
                p.shader = LinearGradient(cx, top0 - r * 0.5f, cx, top0, if (open) intArrayOf(Color.rgb(255, 236, 160), rim, Color.rgb(120, 80, 20))
                    else intArrayOf(Color.rgb(130, 124, 112), Color.rgb(70, 66, 58), Color.rgb(40, 38, 34)), null, Shader.TileMode.CLAMP)
                val w = r * 0.9f; val top = top0; val h = r * 0.42f
                val crown = Path()
                crown.moveTo(cx - w / 2, top); crown.lineTo(cx - w / 2, top - h); crown.lineTo(cx - w / 4, top - h * 0.5f)
                crown.lineTo(cx, top - h * 1.15f); crown.lineTo(cx + w / 4, top - h * 0.5f); crown.lineTo(cx + w / 2, top - h); crown.lineTo(cx + w / 2, top); crown.close()
                c.drawPath(crown, p)
                p.shader = null
            }
            // The three stars.
            val sr = minOf(7.5f * dp, width / 9f)
            for (i in 0..2) {
                val sx = cx + (i - 1) * sr * 2.3f
                val sy = cy + r + sr + 3f * dp
                star(c, sx, sy, sr, i < stars)
            }
        }
        private fun star(c: Canvas, x: Float, y: Float, r: Float, lit: Boolean) {
            val path = Path()
            for (i in 0 until 10) {
                val a = Math.toRadians(-90.0 + i * 36.0).toFloat()
                val rr = if (i % 2 == 0) r else r * 0.45f
                if (i == 0) path.moveTo(x + cos(a) * rr, y + sin(a) * rr) else path.lineTo(x + cos(a) * rr, y + sin(a) * rr)
            }
            path.close()
            p.style = Paint.Style.FILL
            // Gold lit from above, or dark iron: shaded, not flat.
            p.shader = LinearGradient(x, y - r, x, y + r, if (lit) Color.rgb(255, 240, 170) else Color.rgb(80, 72, 60),
                if (lit) Color.rgb(200, 128, 30) else Color.rgb(28, 24, 20), Shader.TileMode.CLAMP)
            c.drawPath(path, p)
            p.shader = null
        }

        // A small iron padlock with a gold shackle, shaded like metal.
        private fun padlock(c: Canvas, x: Float, y: Float, s: Float) {
            p.style = Paint.Style.STROKE
            p.strokeWidth = s * 0.26f
            p.shader = LinearGradient(x - s, y - s, x + s, y, Color.rgb(250, 220, 140), Color.rgb(140, 96, 30), Shader.TileMode.CLAMP)
            c.drawArc(x - s * 0.55f, y - s * 1.15f, x + s * 0.55f, y - s * 0.05f, 180f, 180f, false, p)
            p.style = Paint.Style.FILL
            p.shader = LinearGradient(x, y - s * 0.3f, x, y + s, Color.rgb(130, 128, 132), Color.rgb(36, 36, 42), Shader.TileMode.CLAMP)
            c.drawRoundRect(x - s * 0.8f, y - s * 0.4f, x + s * 0.8f, y + s, s * 0.18f, s * 0.18f, p)
            p.shader = null
            p.color = Color.rgb(12, 12, 14)
            c.drawCircle(x, y + s * 0.22f, s * 0.15f, p)
        }
    }

    // --- After a stage: the result card over the HUD -------------------------

    private val resultTitle = text("", 22f, R.color.rifts_gold).apply { typeface = cinzel(); gravity = Gravity.CENTER }
    private val resultLine = text("", 13f, R.color.rifts_text).apply { gravity = Gravity.CENTER }
    private val resultPay = text("", 14f, R.color.rifts_gold_light).apply { gravity = Gravity.CENTER }
    private val resultStars = LinearLayout(context).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER }
    private val resultButtons = LinearLayout(context).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER }
    private val resultBurst = BurstView(context)
    private val card = LinearLayout(context).apply {
        orientation = LinearLayout.VERTICAL
        gravity = Gravity.CENTER_HORIZONTAL
        setBackgroundResource(R.drawable.panel_card)
        setPadding(px(26), px(14), px(26), px(14))
        isClickable = true
        addView(resultTitle)
        addView(resultStars, LinearLayout.LayoutParams(-1, px(58)).apply { topMargin = px(4) })
        addView(resultLine, LinearLayout.LayoutParams(-1, -2).apply { topMargin = px(4) })
        addView(resultPay, LinearLayout.LayoutParams(-1, -2).apply { topMargin = px(4) })
        addView(resultButtons, LinearLayout.LayoutParams(-1, px(44)).apply { topMargin = px(12) })
    }
    val result = FrameLayout(context).apply {
        visibility = View.GONE
        setBackgroundColor(Color.argb(120, 0, 0, 0))
        isClickable = true
        addView(card, FrameLayout.LayoutParams(px(480), -2).apply { gravity = Gravity.CENTER })
        addView(resultBurst, FrameLayout.LayoutParams(-1, -1))
    }

    // `r` is takeStageResult()'s line; an empty one does nothing.
    fun showResult(r: String) {
        if (r.isEmpty()) return
        if (dungeons.isEmpty()) refresh()   // (the names, if the list was never opened)
        val f = r.split("|")
        resultButtons.removeAllViews()
        resultStars.removeAllViews()
        resultStars.visibility = if (f[0] == "terr") View.GONE else View.VISIBLE
        val names = dungeons.associate { it.index to it.name }
        when (f[0]) {
            "won" -> {
                val d = f[1].toInt(); val n = f[2].toInt(); val t = f[3].toInt(); val stars = f[4].toInt()
                val first = f[5] == "1"; val gold = f[6]; val xp = f[7]; val stoneRank = f[8].toInt(); val stones = f[9].toInt()
                val secs = f[10].toInt(); val nextOpen = f[11] == "1"; val bandRun = f.getOrNull(12) == "1"
                val score = f.getOrNull(13)?.toIntOrNull(); val dmg = f.getOrNull(14)?.toIntOrNull() ?: 0; val maxHp = f.getOrNull(15)?.toIntOrNull() ?: 1
                val rank = if (score != null) Scores.record(ctx, d, t, n, Scores.Entry(score, secs, dmg, maxHp, System.currentTimeMillis())) else 0
                resultTitle.text = if (n == 10) "BOSS DEFEATED" else "STAGE $n CLEARED"
                resultLine.text = (names[d] ?: "") + (if (t == 1) " (Hard)" else "") + "  ·  ${secs / 60}:${"%02d".format(secs % 60)}" +
                    (if (first) "  ·  first clear" else "") + "\nStars: cleared · never below half health · beat par"
                val stoneName = listOf("Common", "Uncommon", "Rare", "Legendary").getOrNull(stoneRank)
                resultPay.text = "+$gold gold   +$xp XP" + (if (stones > 0 && stoneName != null) "   +$stones $stoneName mana stone" else "") +
                    (if (score != null) "\nSCORE ${"%,d".format(score)}" + (if (rank == 1) "  ·  NEW BEST" else if (rank > 0) "  ·  #$rank on this phone" else "") +
                        "\nDamage taken $dmg (${dmg * 100 / maxOf(1, maxHp)}% of your health)" else "")
                for (i in 0..2) {
                    val s = BigStar(ctx, i < stars)
                    s.scaleX = 0f; s.scaleY = 0f
                    resultStars.addView(s, LinearLayout.LayoutParams(px(58), px(58)).apply { if (i > 0) leftMargin = px(10) })
                    s.animate().scaleX(1f).scaleY(1f).setStartDelay(250L + 260L * i).setDuration(320).setInterpolator(OvershootInterpolator(3f))
                        .withEndAction { if (i < stars) sound("coin") }.start()
                }
                val nextStage = if (n < 10) n + 1 else 1
                val nextTier = if (n < 10) t else 1
                if (nextOpen) resultButtons.addView(button(if (n < 10) "STAGE ${n + 1}" else "HARD 1") { hideResult(); start(d, nextStage, nextTier, bandRun) },
                    LinearLayout.LayoutParams(px(120), px(42)).apply { rightMargin = px(10) })
                resultButtons.addView(button("AGAIN") { hideResult(); start(d, n, t, bandRun) }, LinearLayout.LayoutParams(px(100), px(42)).apply { rightMargin = px(10) })
                resultButtons.addView(button("LEAVE") { hideResult(); leave() }, LinearLayout.LayoutParams(px(100), px(42)))
                result.post { resultBurst.burst(result.width / 2f, result.height / 2f - px(60), 0.8f + 0.4f * stars) }
            }
            "rwon" -> {   // a rift closed (Simulation::finishRift has the format)
                val lv = f[1].toInt(); val timed = f[2] == "1"; val secs = f[3].toInt(); val limit = f[4].toInt()
                val gold = f[5]; val xp = f[6]; val salvage = f[7].toInt(); val stoneRank = f[8].toInt(); val stones = f[9].toInt()
                val open = f[10].toInt(); val score = f[11].toInt(); val dmg = f[12].toInt(); val maxHp = maxOf(1, f[13].toInt())
                val currents = f.getOrNull(14) ?: ""; val lord = f.getOrNull(15) ?: "Tear-Lord"; val opens = f.getOrNull(16)?.toIntOrNull() ?: 0
                val rank = Scores.record(ctx, 99, 0, lv, Scores.Entry(score, secs, dmg, maxHp, System.currentTimeMillis()))
                val stars = if (!timed) 1 else if (secs * 2 <= limit) 3 else 2
                riftLevel = open
                resultTitle.text = if (timed) "RIFT $lv CLOSED" else "RIFT $lv CLOSED, TOO LATE"
                resultLine.text = "The $lord is dead  ·  ${secs / 60}:${"%02d".format(secs % 60)} of ${limit / 60}:${"%02d".format(limit % 60)}" +
                    (if (currents.isNotEmpty()) "\n$currents" else "") +
                    "\n" + (if (!timed) "Out of time: half pay, nothing opened" else if (opens >= 2) "Under half the time: two levels on (level $open open)" else "In time: level $open open")
                val stoneName = listOf("Common", "Uncommon", "Rare", "Legendary").getOrNull(stoneRank)
                resultPay.text = "+$gold gold   +$xp XP   +$salvage salvage" + (if (stones > 0 && stoneName != null) "   +$stones $stoneName mana stone" else "") +
                    "\nSCORE ${"%,d".format(score)}" + (if (rank == 1) "  ·  NEW BEST" else if (rank > 0) "  ·  #$rank on this phone" else "") +
                    "\nDamage taken $dmg (${dmg * 100 / maxHp}% of your health)"
                for (i in 0..2) {
                    val s = BigStar(ctx, i < stars)
                    s.scaleX = 0f; s.scaleY = 0f
                    resultStars.addView(s, LinearLayout.LayoutParams(px(58), px(58)).apply { if (i > 0) leftMargin = px(10) })
                    s.animate().scaleX(1f).scaleY(1f).setStartDelay(250L + 260L * i).setDuration(320).setInterpolator(OvershootInterpolator(3f))
                        .withEndAction { if (i < stars) sound("coin") }.start()
                }
                if (timed && open > lv) resultButtons.addView(button("RIFT $open") { hideResult(); startRift(open) },
                    LinearLayout.LayoutParams(px(110), px(42)).apply { rightMargin = px(10) })
                resultButtons.addView(button("NEW TEAR") { hideResult(); startRift(lv) }, LinearLayout.LayoutParams(px(110), px(42)).apply { rightMargin = px(10) })
                resultButtons.addView(button("LEAVE") { hideResult(); leave() }, LinearLayout.LayoutParams(px(100), px(42)))
                result.post { resultBurst.burst(result.width / 2f, result.height / 2f - px(60), 0.8f + 0.4f * stars) }
            }
            "rlost" -> {
                val lv = f[1].toInt()
                resultTitle.text = "FALLEN IN RIFT $lv"
                resultLine.text = "Room ${f[2]} of ${f[3]}\nYou came round outside. The tear closed behind you; a new one waits."
                resultPay.text = ""
                resultButtons.addView(button("NEW TEAR") { hideResult(); startRift(lv) }, LinearLayout.LayoutParams(px(120), px(42)).apply { rightMargin = px(10) })
                resultButtons.addView(button("BACK") { hideResult() }, LinearLayout.LayoutParams(px(100), px(42)))
            }
            "lost" -> {
                val d = f[1].toInt(); val n = f[2].toInt(); val t = f[3].toInt()
                resultTitle.text = "FALLEN ON STAGE $n"
                resultLine.text = (names[d] ?: "") + (if (t == 1) " (Hard)" else "") + "  ·  pull ${f[4]} of ${f[5]}\nYou came round outside. Nothing is lost but the stage."
                resultPay.text = ""
                resultButtons.addView(button("TRY AGAIN") { hideResult(); start(d, n, t, band) }, LinearLayout.LayoutParams(px(120), px(42)).apply { rightMargin = px(10) })
                resultButtons.addView(button("BACK") { hideResult() }, LinearLayout.LayoutParams(px(100), px(42)))
            }
            "terr" -> {   // a territory battle (TerritorySystem.h): "terr|won|TITLE|line"
                val won = f.getOrNull(1) == "1"
                resultTitle.text = f.getOrNull(2) ?: "BATTLE OVER"
                resultLine.text = f.getOrNull(3) ?: ""
                resultPay.text = ""
                resultButtons.addView(button(if (won) "LEAVE" else "BACK") { hideResult(); if (won) leave() }, LinearLayout.LayoutParams(px(100), px(42)))
                if (won) result.post { resultBurst.burst(result.width / 2f, result.height / 2f - px(60), 1.6f) }
            }
            "trial" -> {
                val earned = f.getOrNull(1) == "1"
                resultTitle.text = if (earned) "RANK EARNED" else "TRIAL OVER"
                resultLine.text = f.getOrNull(2) ?: ""
                resultPay.text = ""
                resultButtons.addView(button("LEAVE") { hideResult(); leave() }, LinearLayout.LayoutParams(px(100), px(42)))
                if (earned) result.post { resultBurst.burst(result.width / 2f, result.height / 2f - px(60), 2f) }
            }
            else -> return
        }
        result.visibility = View.VISIBLE
        card.scaleX = 0.85f; card.scaleY = 0.85f; card.alpha = 0f
        card.animate().scaleX(1f).scaleY(1f).alpha(1f).setDuration(260).setInterpolator(OvershootInterpolator(1.4f)).start()
    }

    fun hideResult() { result.visibility = View.GONE }
    fun resultShowing() = result.visibility == View.VISIBLE

    private class BigStar(c: Context, val lit: Boolean) : View(c) {
        private val p = Paint(Paint.ANTI_ALIAS_FLAG)
        override fun onDraw(c: Canvas) {
            val x = width / 2f; val y = height / 2f; val r = width / 2f - 2f
            val path = Path()
            for (i in 0 until 10) {
                val a = Math.toRadians(-90.0 + i * 36.0).toFloat()
                val rr = if (i % 2 == 0) r else r * 0.45f
                if (i == 0) path.moveTo(x + cos(a) * rr, y + sin(a) * rr) else path.lineTo(x + cos(a) * rr, y + sin(a) * rr)
            }
            path.close()
            p.style = Paint.Style.FILL
            p.shader = if (lit) LinearGradient(x, y - r, x, y + r, Color.rgb(255, 240, 170), Color.rgb(222, 150, 40), Shader.TileMode.CLAMP) else null
            p.color = Color.argb(200, 40, 34, 28)
            c.drawPath(path, p)
            p.shader = null
            p.style = Paint.Style.STROKE
            p.strokeWidth = 2f * resources.displayMetrics.density
            p.color = if (lit) Color.rgb(255, 236, 170) else Color.argb(200, 120, 100, 70)
            c.drawPath(path, p)
        }
    }

    private fun button(s: String, click: () -> Unit) = Button(ctx).apply {
        text = s; textSize = 11f; setBackgroundResource(R.drawable.btn_fantasy)
        setTextColor(ContextCompat.getColor(ctx, R.color.rifts_text)); setPadding(0, 0, 0, 0)
        setOnClickListener { click() }
    }
    private fun cinzel() = ResourcesCompat.getFont(ctx, R.font.cinzel) ?: Typeface.DEFAULT_BOLD
    private fun px(v: Int) = (v * dp).toInt()
    private fun text(s: String, size: Float, color: Int) = TextView(ctx).apply {
        text = s; textSize = size; setTextColor(ContextCompat.getColor(ctx, color))
    }
}

// The dungeons' leaderboard (docs/DUNGEON_HALLS.md): the ten best scores of each stage, on this phone, kept
// apart from the save. An online board waits for the server (BUILD_ORDER step 16).
object Scores {
    var off = false   // test runs (TEST MODES): nothing recorded
    class Entry(val score: Int, val secs: Int, val damage: Int, val maxHp: Int, val at: Long)
    private fun key(d: Int, tier: Int, stage: Int) = "d${d}_t${tier}_s$stage"
    fun top(ctx: Context, d: Int, tier: Int, stage: Int): List<Entry> {
        val raw = ctx.getSharedPreferences("rifts_scores", Context.MODE_PRIVATE).getString(key(d, tier, stage), "") ?: ""
        return raw.split(";").mapNotNull { e ->
            val f = e.split(",")
            if (f.size < 5) null else Entry(f[0].toIntOrNull() ?: return@mapNotNull null, f[1].toIntOrNull() ?: 0,
                f[2].toIntOrNull() ?: 0, f[3].toIntOrNull() ?: 1, f[4].toLongOrNull() ?: 0L)
        }.sortedByDescending { it.score }
    }
    // Adds a run; returns its place (1 = the best), or 0 if it didn't make the ten.
    fun record(ctx: Context, d: Int, tier: Int, stage: Int, e: Entry): Int {
        val all = (top(ctx, d, tier, stage) + e).sortedByDescending { it.score }.take(10)
        if (off) return all.indexOf(e) + 1
        ctx.getSharedPreferences("rifts_scores", Context.MODE_PRIVATE).edit()
            .putString(key(d, tier, stage), all.joinToString(";") { "${it.score},${it.secs},${it.damage},${it.maxHp},${it.at}" }).apply()
        return all.indexOf(e) + 1
    }
}
