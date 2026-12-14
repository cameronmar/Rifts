package com.example.rifts

import android.content.Context
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.RadialGradient
import android.graphics.Shader
import android.graphics.Typeface
import android.graphics.drawable.GradientDrawable
import android.view.Gravity
import android.view.MotionEvent
import android.view.View
import android.widget.Button
import android.widget.FrameLayout
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import androidx.core.content.ContextCompat
import androidx.core.content.res.ResourcesCompat

// The territory map (TerritorySystem.h; docs/TERRITORY_BRIEF.md sections 3-4):
// the 22 territories of season one with their state and owner, the roads
// between them, and the two world strength counters (yours and the Broker's,
// bodies and effective strength). Tap a territory for what's known of it and
// what can be done there. Shows rows and sends requests; the rules are native.
// Native side: getTerritoryRows() / territoryAction() (Renderer.h has the rows).
class TerritoryMapScreen(
    context: Context,
    private val rows: () -> Array<String>?,
    private val act: (Int, String, Int, Int) -> String,
    private val debug: Boolean,
    private val toBattle: () -> Unit,
    private val close: () -> Unit,
) {
    private class T(val f: List<String>) {
        val index = f[1].toInt(); val id = f[2]; val name = f[3]; val region = f[4]; val state = f[5]
        val contested = f[6] == "1"; val x = f[7].toFloat(); val y = f[8].toFloat(); val timer = f[9].toLong()
        val reports = f[10].toInt(); val questsDone = f[11].toInt(); val quests = f[12].toInt()
        val pS = f[13].toInt(); val pM = f[14].toInt(); val bS = f[15].toInt(); val bM = f[16].toInt()
        val localEff = f[17].toInt(); val brokerEff = f[18].toInt(); val threshold = f[19].toInt()
        val garrison = f[20].toInt(); val reported = f[21].toInt(); val sub = f[22]
        val handWritten = f[23] == "1"; val final = f[24] == "1"; val fortify = f[25].toInt(); val reachable = f[26] == "1"
        val held get() = state == "HELD" || state == "UNDER_COUNTER"
    }

    private val ctx = context
    private val dp = context.resources.displayMetrics.density
    private val handler = android.os.Handler(android.os.Looper.getMainLooper())
    private var terr = listOf<T>()
    private var roads = listOf<Pair<Int, Int>>()
    private var regionNames = mapOf<String, String>()
    private var regionLeads = mapOf<String, String>()
    private var costs = listOf<Int>()
    private var world = listOf<String>()
    private var news = listOf<String>()
    private var selected = -1

    private val counters = TextView(context).apply { textSize = 11f; setTextColor(Color.rgb(236, 222, 190)); maxLines = 2 }
    private val tug = TugBar(context)
    private val map = MapView(context)
    private val detail = LinearLayout(context).apply { orientation = LinearLayout.VERTICAL; setPadding(px(12), px(8), px(12), px(10)) }
    private val detailScroll = ScrollView(context).apply {
        background = UiKit.box(context, UiKit.Box.PLAIN)
        addView(detail)
    }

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
        top.addView(text("TERRITORIES", 15f, R.color.rifts_gold).apply { typeface = cinzel() })
        val mid = LinearLayout(context).apply { orientation = LinearLayout.VERTICAL }
        mid.addView(counters)
        mid.addView(tug, LinearLayout.LayoutParams(-1, px(7)).apply { topMargin = px(2) })
        top.addView(mid, LinearLayout.LayoutParams(0, -2, 1f).apply { leftMargin = px(14); rightMargin = px(10) })
        top.addView(button("BACK") { close() }, LinearLayout.LayoutParams(px(86), px(36)))
        addView(top, FrameLayout.LayoutParams(-1, -2).apply { leftMargin = px(24); rightMargin = px(24); topMargin = px(4) })
        val body = LinearLayout(context).apply { orientation = LinearLayout.HORIZONTAL }
        body.addView(map, LinearLayout.LayoutParams(0, -1, 1.55f))
        body.addView(detailScroll,LinearLayout.LayoutParams(0, -1, 1f).apply { leftMargin = px(8) })
        addView(body, FrameLayout.LayoutParams(-1, -1).apply { leftMargin = px(24); rightMargin = px(24); topMargin = px(54); bottomMargin = px(8) })
    }

    private val tick = object : Runnable {
        override fun run() { if (view.visibility == View.VISIBLE) { refresh(); handler.postDelayed(this, 1000) } }
    }

    fun show() { view.visibility = View.VISIBLE; refresh(); handler.removeCallbacks(tick); handler.postDelayed(tick, 1000) }
    fun hide() { handler.removeCallbacks(tick) }

    private fun refresh() {
        val all = rows() ?: return
        world = all.firstOrNull { it.startsWith("W|") }?.split("|") ?: return
        costs = all.firstOrNull { it.startsWith("K|") }?.split("|")?.drop(1)?.map { it.toIntOrNull() ?: 0 } ?: listOf()
        regionNames = all.filter { it.startsWith("R|") }.map { it.split("|") }.associate { it[1] to it[2] }
        regionLeads = all.filter { it.startsWith("R|") }.map { it.split("|") }.associate { it[1] to it[3] }
        terr = all.filter { it.startsWith("T|") }.mapNotNull { r -> r.split("|").takeIf { it.size >= 27 }?.let { T(it) } }
        roads = all.filter { it.startsWith("E|") }.map { it.split("|") }.map { it[1].toInt() to it[2].toInt() }
        news = all.filter { it.startsWith("N|") }.map { it.substring(2) }
        villain = all.firstOrNull { it.startsWith("V|") }?.split("|") ?: listOf()
        leads = all.filter { it.startsWith("L|") }.mapNotNull { r -> r.split("|").takeIf { it.size >= 12 } }
        fates = all.firstOrNull { it.startsWith("F|") }?.split("|") ?: listOf()
        val pS = world[1]; val pM = world[2]; val pE = world[3].toInt(); val bS = world[4]; val bM = world[5]; val bE = world[6].toInt()
        val held = world[7]; val share = (world[8].toFloatOrNull() ?: 0f) * 100
        counters.text = "You: $pS soldiers, ${mages(pM)} = $pE strength  ·  The Broker: $bS soldiers, ${mages(bM)} = $bE\n" +
            "Held $held of ${terr.size} (${"%.0f".format(share)}%)  ·  free: ${world[9]} soldiers, ${mages(world[10])}  ·  ${world[11]} gold" +
            (villain.getOrNull(4)?.takeIf { it.isNotEmpty() }?.let { "  ·  ${it.replace(";", ", ")}" } ?: "")
        tug.share = if (pE + bE > 0) pE.toFloat() / (pE + bE) else 0f
        tug.invalidate()
        if (selected < 0) selected = terr.firstOrNull { it.region == "steppe" }?.index ?: 0
        map.invalidate()
        // Rebuilt only when something on it changed (a rebuild mid-tap loses the tap);
        // the countdown ticks in place. A timer reaching 0 changes the buttons (DEFEND).
        val t = terr.firstOrNull { it.index == selected }
        if (key() != detailKey) fillDetail() else if (t != null) timerView?.text = timerLine(t)
    }

    private var detailKey = ""
    private var timerView: TextView? = null
    private var villain = listOf<String>()
    private var leads = listOf<List<String>>()
    private var fates = listOf<String>()

    // What the panel shows, without the seconds that tick (so a rebuild only happens on a real change).
    private fun key(): String {
        val t = terr.firstOrNull { it.index == selected } ?: return ""
        return t.f.filterIndexed { i, _ -> i != 9 }.joinToString("|") + t.timer.coerceIn(-1L, 1L) + world.joinToString("|") + news.joinToString("|") +
            villain.filterIndexed { i, _ -> i != 1 }.joinToString("|") + leads.joinToString("|") { l -> l.filterIndexed { i, _ -> i != 8 }.joinToString(",") } +
            fates.take(7).joinToString("|") + (fates.getOrNull(7)?.split(";")?.filter { it.isNotEmpty() }?.size ?: 0)
    }

    private fun fillDetail() {
        detail.removeAllViews()
        timerView = null
        val t = terr.firstOrNull { it.index == selected } ?: return
        detailKey = key()
        fillLeads()
        detail.addView(text(t.name, 15f, R.color.rifts_gold).apply { typeface = cinzel() })
        detail.addView(text((regionNames[t.region] ?: t.region) + "  ·  lieutenant: " + (regionLeads[t.region] ?: "?"), 10f, R.color.rifts_text))
        detail.addView(text(stateLine(t), 12f, R.color.rifts_gold_light).apply { setPadding(0, px(4), 0, px(2)) })
        if (t.timer >= 0) detail.addView(text(timerLine(t), 11f, R.color.rifts_text).also { timerView = it })
        val seen = t.garrison >= 0
        if (seen) {
            detail.addView(text("Sub-lieutenant: ${t.sub}" + (if (t.handWritten) " ★" else ""), 11f, R.color.rifts_text).also { marks(it) })
            detail.addView(text("Usual garrison ${t.garrison}  ·  his strength here ${t.brokerEff}", 11f, R.color.rifts_text))
        } else if (t.reports > 0) {
            detail.addView(text("Trader reports: ${t.reports}  ·  latest: about ${t.reported} men", 11f, R.color.rifts_text))
        }
        if (t.held || t.pS + t.pM > 0)
            detail.addView(text("Your garrison: ${t.pS} soldiers, ${t.pM} mages" + (if (t.fortify > 0) ", walls ${t.fortify}" else "") +
                " = ${t.localEff}  (hold at ${t.threshold})", 11f, if (t.localEff < t.threshold) R.color.rifts_gold else R.color.rifts_text))
        if (t.contested) detail.addView(text("Contested: both sides are here. Fall under ${t.threshold} and it's lost.", 10f, R.color.rifts_gold))

        val c = { i: Int -> costs.getOrNull(i) ?: 0 }
        val row = { -> LinearLayout(ctx).apply { orientation = LinearLayout.HORIZONTAL }.also { detail.addView(it, LinearLayout.LayoutParams(-1, px(38)).apply { topMargin = px(6) }) } }
        fun add(r: LinearLayout, label: String, action: String, a: Int = 0, b: Int = 0, after: () -> Unit = {}) =
            r.addView(button(label) { send(t.index, action, a, b, after) }, LinearLayout.LayoutParams(0, -1, 1f).apply { rightMargin = px(4) })
        when (t.state) {
            "UNSCOUTED" -> if (t.reachable) add(row(), "OPEN TRADE ROUTE (${c(0)}g)", "route")
                           else detail.addView(text("Too far: trade or hold somewhere next to it first.", 10f, R.color.rifts_text))
            "INTEL" -> add(row(), if (t.reports >= c(5)) "BUILD TRADE POST (${c(1)}g)" else "TRADE POST: ${t.reports}/${c(5)} REPORTS", "post")
            "SCOUTED" -> add(row(), "START UNSEATING", "unseat")
            "UNSEATING" -> detail.addView(text("Unseating quests: ${t.questsDone}/${t.quests} done (in your journal).", 11f, R.color.rifts_text))
            "BATTLE_READY" -> {
                // Winning garrisons it from your free troops: say so if that can't reach its threshold.
                val free = (world.getOrNull(9)?.toIntOrNull() ?: 0) + 3 * (world.getOrNull(10)?.toIntOrNull() ?: 0)
                if (free < t.threshold) detail.addView(text("Your free troops ($free) can't hold it (needs ${t.threshold}): hire more first, or it falls to the first counterattack.", 10f, R.color.rifts_gold))
                add(row(), "TAKE IT", "take") { toBattle() }
            }
            "UNDER_COUNTER" -> if (t.timer == 0L) add(row(), "DEFEND IT", "defend") { toBattle() }
            "ENEMY" -> add(row(), "GO BACK IN", "reenter")
        }
        if (t.held) {
            val r1 = row()
            add(r1, "+5 SOLDIERS", "station", 5, 0); add(r1, "-5", "station", -5, 0)
            add(r1, "+1 MAGE", "station", 0, 1); add(r1, "-1", "station", 0, -1)
            add(row(), "FORTIFY (${c(2)}g)", "fortify")
        }
        val hire = row()
        add(hire, "HIRE 5 SOLDIERS (${5 * c(3)}g)", "hire", 5, 0)
        add(hire, "HIRE A MAGE (${c(4)}g)", "hire", 0, 1)
        if (debug) {
            detail.addView(text("DEBUG", 10f, R.color.rifts_gold).apply { setPadding(0, px(8), 0, 0) })
            val d = row()
            add(d, "SKIP TIMER", "skip"); add(d, "COUNTER", "counter")
            add(d, "WIN", "win"); add(d, "LOSE", "lose")
            // The Broker's six moves, fired now (0 false lead .. 5 charge), and the flags they wait on.
            val m1 = row()
            add(m1, "FALSE LEAD", "fire", 0); add(m1, "TRUE LEAD", "fire", 1); add(m1, "BANDITS", "fire", 2)
            val m2 = row()
            add(m2, "SACRIFICE", "fire", 3); add(m2, "FORK", "fire", 4); add(m2, "CHARGE", "fire", 5)
            val m3 = row()
            add(m3, "QUICK HOLD", "quickhold")
            add(m3, "MOVE NOW", "movenow")
            add(m3, if (villain.getOrNull(2) == "1") "TOBIN: ON" else "TOBIN: OFF", "tobin")
            add(m3, if (villain.getOrNull(3) == "1") "HEART: ON" else "HEART: OFF", "heart")
            add(row(), "FATE (A VERDICT FOR THIS ONE)", "fate")
        }
        villain.getOrNull(1)?.toLongOrNull()?.let { s ->
            detail.addView(text("The Broker moves again in ${s / 3600} h ${(s % 3600) / 60} min", 10f, R.color.rifts_text).apply { setPadding(0, px(8), 0, 0) })
        }
        // Verdicts (FateSystem.h): F|feared|just|likeHim|collars|trust|wall|trials
        if (fates.size >= 8) {
            detail.addView(text("VERDICTS", 10f, R.color.rifts_gold).apply { setPadding(0, px(10), 0, 0) })
            detail.addView(text("Feared ${fates[1]}  ·  Just ${fates[2]}  ·  Liked ${fates[3]}  ·  Collars ${fates[4]}  ·  Free Cities trust ${fates[5]}", 10f, R.color.rifts_text))
            if (fates[6].isNotEmpty()) detail.addView(text("Collar wall: " + fates[6].replace(";", ", "), 10f, R.color.rifts_text))
            for (tr in fates[7].split(";").filter { it.contains("@") }) {
                val (who, secs) = tr.split("@").let { it[0] to (it[1].toLongOrNull() ?: 0L) }
                detail.addView(text("On trial: $who (${secs / 3600} h ${(secs % 3600) / 60} min left)", 10f, R.color.rifts_text))
            }
        }
        if (news.isNotEmpty()) {
            detail.addView(text("NEWS", 10f, R.color.rifts_gold).apply { setPadding(0, px(10), 0, 0) })
            for (n in news.reversed()) detail.addView(text("· $n", 10f, R.color.rifts_text))
        }
    }

    // The Broker's open leads, each a card with its scouting report. True and false
    // leads look the same; a skull when your free strength is under the usual garrison.
    // L|id|move|target|other|via|usual|reported|seconds left|inside|skull|striking
    private fun fillLeads() {
        if (leads.isEmpty()) return
        detail.addView(text("LEADS", 10f, R.color.rifts_gold))
        for (l in leads) {
            val id = l[1].toInt(); val move = l[2]; val target = l[3].toInt(); val other = l[4].toInt(); val via = l[5].toInt()
            val name = { i: Int -> terr.getOrNull(i)?.name ?: "?" }
            val card = LinearLayout(ctx).apply {
                orientation = LinearLayout.VERTICAL
                setPadding(px(8), px(5), px(8), px(6))
                background = UiKit.box(context, UiKit.Box.PLAIN)
                setOnClickListener { selected = target; map.invalidate(); fillDetail() }
            }
            val head = when (move) {
                "bandits" -> "Bandits on the road to ${name(target)}"
                "sacrifice" -> "Solid intel: ${name(target)}'s sub-lieutenant can be removed"
                "fork" -> "A contingent left ${name(target)} for ${name(via)}, next to your ${name(other).removePrefix("The ")}"
                else -> "A lead: ${name(target)} is lightly held"
            }
            card.addView(text((if (l[9] == "1") "From our man inside. " else "") + head, 11f, R.color.rifts_gold_light))
            if (move == "bandits") {
                card.addView(text("No reports from there until the road is cleared (a quest in your journal).", 10f, R.color.rifts_text))
            } else {
                val left = l[8].toLongOrNull() ?: 0L
                card.addView(text("Usual garrison ${l[6]}  ·  reported ${l[7]}" + (if (l[10] == "1") "  ☠" else "") +
                    "  ·  window ${left / 3600} h ${(left % 3600) / 60} min", 10f, R.color.rifts_text).also { marks(it) })
                // Winning garrisons it from your free troops: say so if they can't reach its threshold.
                val free = (world.getOrNull(9)?.toIntOrNull() ?: 0) + 3 * (world.getOrNull(10)?.toIntOrNull() ?: 0)
                val need = terr.getOrNull(target)?.threshold ?: 0
                if (move != "fork" && free < need) card.addView(text("Your free troops ($free) couldn't hold it (needs $need).", 10f, R.color.rifts_gold))
                val r = LinearLayout(ctx).apply { orientation = LinearLayout.HORIZONTAL }
                card.addView(r, LinearLayout.LayoutParams(-1, px(34)).apply { topMargin = px(4) })
                fun b(label: String, choice: Int, battle: Boolean) =
                    r.addView(button(label) { send(target, "lead", id, choice) { if (battle) toBattle() } }, LinearLayout.LayoutParams(0, -1, 1f).apply { rightMargin = px(4) })
                if (l[11] == "1") card.addView(text("The strike is on.", 10f, R.color.rifts_gold))
                else if (move == "fork") { b("ATTACK ${name(target).removePrefix("The ").uppercase()}", 0, true); b("REINFORCE", 1, false); b("SPLIT", 2, true) }
                else b("STRIKE", 0, true)
            }
            detail.addView(card, LinearLayout.LayoutParams(-1, -2).apply { bottomMargin = px(6) })
        }
    }

    private fun send(i: Int, action: String, a: Int, b: Int, after: () -> Unit) {
        val r = act(i, action, a, b)
        val ok = r.startsWith("1|")
        UiKit.toast(ctx, r.substringAfter("|"))
        refresh()
        if (ok) after()
    }

    private fun mages(n: String) = if (n == "1") "1 mage" else "$n mages"

    private fun stateLine(t: T) = when (t.state) {
        "UNSCOUTED" -> "Unscouted: the Broker's. Nothing known."
        "INTEL" -> "Intel: traders send reports."
        "SCOUTED" -> "Scouted: your trade post sees the fort."
        "UNSEATING" -> "Unseating ${t.sub}."
        "BATTLE_READY" -> "Ready: the sub-lieutenant is exposed."
        "HELD" -> "Yours."
        "UNDER_COUNTER" -> "Under counterattack!"
        "ENEMY" -> "Lost: the Broker holds it outright."
        else -> t.state
    }

    private fun timerLine(t: T): String {
        val s = t.timer
        val left = if (s >= 3600) "${s / 3600} h ${(s % 3600) / 60} min" else "${s / 60} min ${s % 60} s"
        return when (t.state) {
            "INTEL" -> "Next report in $left"
            "HELD" -> "Shoring up: safe from counterattack for $left"
            "UNDER_COUNTER" -> if (s == 0L) "They're here. Defend it, or it's decided by strength." else "The attack lands in $left"
            else -> left
        }
    }

    // The ★ (a hand-written report) and ☠ (too strong for you) in a line: the gold star and the skull.
    private fun marks(t: TextView) = UiKit.glyphs(t, mapOf("★" to R.drawable.ui_star, "☠" to R.drawable.ui_skull))

    // The map: roads, then each territory as a gem coloured by state.
    private inner class MapView(c: Context) : View(c) {
        private val fill = Paint(Paint.ANTI_ALIAS_FLAG)
        private val label = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = Color.rgb(236, 222, 190); textSize = 9f * dp; textAlign = Paint.Align.CENTER
            setShadowLayer(3f, 0f, 1f, Color.BLACK) }
        private val regionLabel = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = Color.argb(110, 222, 180, 92); textSize = 11f * dp; textAlign = Paint.Align.CENTER
            typeface = ResourcesCompat.getFont(c, R.font.cinzel) ?: Typeface.DEFAULT_BOLD }

        private val m get() = 26f * dp
        private fun px(t: T) = m + t.x * (width - 2 * m)
        private fun py(t: T) = m + t.y * (height - 2 * m)

        override fun onDraw(cv: Canvas) {
            // The map sits in the kit's steel-and-gold box.
            UiKit.drawBox(cv, context, R.drawable.ui_box, 0f, 0f, width.toFloat(), height.toFloat())
            // Region names, faint, each at its own clear spot (map 0..1, the edges are clear of nodes).
            val anchors = mapOf("coast" to (0.10f to 1.04f), "heartland" to (0.22f to -0.02f), "borderlands" to (0.60f to -0.02f),
                                "steppe" to (0.87f to -0.02f), "deep" to (0.86f to 1.04f))
            for ((rid, name) in regionNames) {
                val (ax, ay) = anchors[rid] ?: continue
                cv.drawText(name.uppercase(), m + ax * (width - 2 * m), m + ay * (height - 2 * m), regionLabel)
            }
            for ((a, b) in roads) {
                val ta = terr.getOrNull(a) ?: continue; val tb = terr.getOrNull(b) ?: continue
                UiKit.metalLine(cv, px(ta), py(ta), px(tb), py(tb), 2.6f * dp, UiKit.Metal.BRONZE, 200)   // a road: bronze wire
            }
            val r = 9f * dp
            for (t in terr) {
                val rr = if (t.final) r * 1.4f else r
                val lead = leads.any { it[3].toIntOrNull() == t.index }
                // Contested: a red light under it. Chosen: set in the lit gold socket.
                if (t.contested) {
                    fill.shader = RadialGradient(px(t), py(t), rr * 2.2f, intArrayOf(Color.argb(200, 240, 90, 60), Color.argb(0, 240, 90, 60)), null, Shader.TileMode.CLAMP)
                    cv.drawCircle(px(t), py(t), rr * 2.2f, fill); fill.shader = null
                }
                if (t.index == selected) UiKit.drawSprite(cv, context, R.drawable.ui_badge_lit, px(t), py(t), rr * 3f)
                val (gem, tint) = gem(t.state)
                UiKit.drawSprite(cv, context, gem, px(t), py(t), rr * 2.3f, 0f, tint)
                // A lead on it, or a fight for it: a broken steel ring round it.
                if ((lead || t.contested) && t.index != selected)
                    UiKit.metalRing(cv, px(t), py(t), rr + 3.5f * dp, 2f * dp, if (lead) UiKit.Metal.STEEL else UiKit.Metal.BRONZE, 255, floatArrayOf(4 * dp, 3 * dp))
                cv.drawText(short(t.name), px(t), py(t) + r + 11 * dp, label)
            }
        }

        override fun onTouchEvent(e: MotionEvent): Boolean {
            if (e.action == MotionEvent.ACTION_UP) {
                val hit = terr.minByOrNull { (px(it) - e.x) * (px(it) - e.x) + (py(it) - e.y) * (py(it) - e.y) }
                if (hit != null) { selected = hit.index; invalidate(); fillDetail(); detailScroll.scrollTo(0, 0) }
            }
            return true
        }

        private fun short(n: String) = n.removePrefix("The ").let { if (it.length > 18) it.substring(0, 17) + "…" else it }
    }

    // Each state's gem: grey unscouted, sapphire for intel, gold once scouted, amber when ready to fight, emerald
    // held, ruby under attack, a darkened ruby for the enemy's own (the tint, where there is one, multiplies).
    private val orange = UiKit.tint(Color.rgb(255, 196, 120))
    private val darkened = UiKit.tint(Color.rgb(140, 110, 110))
    private fun gem(state: String): Pair<Int, Paint?> = when (state) {
        "UNSCOUTED" -> R.drawable.ui_gem_grey to null
        "INTEL" -> R.drawable.ui_gem_blue to null
        "SCOUTED" -> R.drawable.ui_stud_gold to null
        "UNSEATING" -> R.drawable.ui_gem_red to orange
        "BATTLE_READY" -> R.drawable.map_beacon to null
        "HELD" -> R.drawable.ui_gem_green to null
        "UNDER_COUNTER" -> R.drawable.ui_gem_red to null
        "ENEMY" -> R.drawable.ui_gem_red to darkened
        else -> R.drawable.ui_gem_grey to null
    }

    // Your effective strength's share of both sides' (gold) against the Broker's (red).
    private inner class TugBar(c: Context) : View(c) {
        var share = 0f
        private val p = Paint(Paint.ANTI_ALIAS_FLAG)
        override fun onDraw(cv: Canvas) {
            val w = width.toFloat(); val h = height.toFloat()
            UiKit.bar(cv, context, w, h, 1f, Color.rgb(150, 40, 34))                              // the Broker's
            UiKit.bar(cv, context, w, h, maxOf(h, w * share) / w, Color.rgb(230, 190, 90), track = false)   // yours
        }
    }

    private fun button(label: String, click: () -> Unit) = Button(ctx).apply {
        text = label; textSize = 9.5f; setBackgroundResource(R.drawable.btn_fantasy)
        setTextColor(ContextCompat.getColor(ctx, R.color.rifts_text)); setPadding(px(2), 0, px(2), 0)
        isAllCaps = false
        setOnClickListener { click() }
    }

    private fun text(s: String, size: Float, colour: Int) = TextView(ctx).apply {
        text = s; textSize = size; setTextColor(ContextCompat.getColor(ctx, colour))
    }

    private fun cinzel() = ResourcesCompat.getFont(ctx, R.font.cinzel) ?: Typeface.DEFAULT_BOLD
    private fun px(v: Int) = (v * dp).toInt()
}
