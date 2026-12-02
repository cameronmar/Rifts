package com.example.rifts

import android.content.Context
import android.graphics.Typeface
import android.view.Gravity
import android.view.View
import android.widget.Button
import android.widget.FrameLayout
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import androidx.core.content.ContextCompat
import androidx.core.content.res.ResourcesCompat

// The quest journal (from Sanctum Prime and the character sheet): the quests
// you have open and the ones you've finished. Pick one to read what was said
// when you took it, its objectives and what it pays; TRACK makes it the one
// the HUD line, the compass and the map follow.
//
// Rows: StoryDirector::journal() - fields split by \u001f: id, title, type,
// status (1 in progress, 2 ready to hand in, 3 done, 4 failed), giver, zone,
// tracked, rewards, objectives ("label\u001dprogress\u001drequired" split by
// \u001e), the words when you took it, the words when it ended.
class QuestJournalScreen(
    context: Context,
    private val rows: () -> Array<String>?,
    private val track: (String) -> Unit,
    private val close: () -> Unit
) {
    private data class Entry(
        val id: String, val title: String, val type: String, val status: Int, val giver: String,
        val zone: String, val tracked: Boolean, val rewards: String,
        val objectives: List<Triple<String, Int, Int>>, val offer: String, val ending: String
    ) {
        val open get() = status == 1 || status == 2
    }

    private val ctx = context
    private val dp = context.resources.displayMetrics.density
    private var showDone = false
    private var selected = ""
    private var entries: List<Entry> = emptyList()
    private val list = LinearLayout(context).apply { orientation = LinearLayout.VERTICAL }
    private val detail = LinearLayout(context).apply { orientation = LinearLayout.VERTICAL; setPadding(px(14), px(10), px(14), px(10)) }
    private val openTab = tab("OPEN") { showDone = false; selected = ""; refresh() }
    private val doneTab = tab("COMPLETED") { showDone = true; selected = ""; refresh() }

    val view = FrameLayout(context).apply {
        setBackgroundResource(R.drawable.screen_backdrop_ornate)
        isClickable = true
        visibility = View.GONE
        val page = LinearLayout(context).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(px(40), px(12), px(40), px(10))
        }
        val top = LinearLayout(context).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            setBackgroundResource(R.drawable.tab_active)
            setPadding(px(20), px(4), px(8), px(4))
        }
        top.addView(text("QUEST JOURNAL", 16f, R.color.rifts_gold).apply {
            typeface = ResourcesCompat.getFont(context, R.font.cinzel) ?: Typeface.DEFAULT_BOLD
        }, LinearLayout.LayoutParams(0, -2, 1f))
        top.addView(openTab, LinearLayout.LayoutParams(px(130), px(38)).apply { rightMargin = px(4) })
        top.addView(doneTab, LinearLayout.LayoutParams(px(150), px(38)).apply { rightMargin = px(14) })
        top.addView(Button(context).apply {
            text = "CLOSE"
            setBackgroundResource(R.drawable.btn_fantasy)
            setTextColor(ContextCompat.getColor(context, R.color.rifts_text))
            textSize = 11f
            setOnClickListener { close() }
        }, LinearLayout.LayoutParams(px(96), px(38)))
        page.addView(top)
        val body = LinearLayout(context).apply { orientation = LinearLayout.HORIZONTAL }
        val left = LinearLayout(context).apply { orientation = LinearLayout.VERTICAL; setBackgroundResource(R.drawable.panel_card) }
        left.addView(ScrollView(context).apply { addView(list) }, LinearLayout.LayoutParams(-1, -1))
        body.addView(left, LinearLayout.LayoutParams(0, -1, 1f))
        val right = LinearLayout(context).apply { orientation = LinearLayout.VERTICAL; setBackgroundResource(R.drawable.panel_card) }
        right.addView(ScrollView(context).apply { addView(detail) }, LinearLayout.LayoutParams(-1, -1))
        body.addView(right, LinearLayout.LayoutParams(0, -1, 1.35f).apply { leftMargin = px(10) })
        page.addView(body, LinearLayout.LayoutParams(-1, 0, 1f).apply { topMargin = px(8) })
        addView(page, FrameLayout.LayoutParams(-1, -1))
    }

    fun show() {
        showDone = false
        selected = ""
        refresh()
    }

    private fun parse(): List<Entry> = (rows() ?: emptyArray()).mapNotNull { r ->
        val f = r.split('\u001f')
        if (f.size < 11) return@mapNotNull null
        val objs = f[8].split('\u001e').filter { it.isNotEmpty() }.map {
            val o = it.split('\u001d')
            Triple(o[0], o.getOrNull(1)?.toIntOrNull() ?: 0, o.getOrNull(2)?.toIntOrNull() ?: 1)
        }
        Entry(f[0], f[1], f[2], f[3].toIntOrNull() ?: 0, f[4], f[5], f[6] == "1", f[7], objs, f[9], f[10])
    }

    private fun refresh() {
        entries = parse()
        val open = entries.filter { it.open }
            .sortedWith(compareBy({ !it.tracked }, { it.type != "Main" }))
        val done = entries.filter { !it.open }.reversed()   // the latest first
        openTab.text = "OPEN (${open.size})"
        doneTab.text = "COMPLETED (${done.size})"
        openTab.setBackgroundResource(if (!showDone) R.drawable.tab_active else R.drawable.tab_inactive)
        doneTab.setBackgroundResource(if (showDone) R.drawable.tab_active else R.drawable.tab_inactive)
        val shown = if (showDone) done else open
        if (shown.none { it.id == selected }) selected = shown.firstOrNull()?.id ?: ""
        list.removeAllViews()
        if (shown.isEmpty()) {
            list.addView(text(if (showDone) "Nothing finished yet." else "No open quests. Look for a ! over someone's head.",
                12f, R.color.rifts_text_dim).apply { setPadding(px(14), px(14), px(14), px(14)) })
        }
        var lastGroup = ""
        for (e in shown) {
            val group = if (!showDone && e.tracked) "TRACKED" else if (e.type == "Main") "STORY" else "SIDE QUESTS"
            if (group != lastGroup) {
                list.addView(text(group, 10f, R.color.rifts_gold_dim).apply {
                    setPadding(px(12), px(8), px(12), px(2)); letterSpacing = 0.12f
                })
                lastGroup = group
            }
            val card = LinearLayout(ctx).apply {
                orientation = LinearLayout.VERTICAL
                setBackgroundResource(if (e.id == selected) R.drawable.slot_selected else R.drawable.creator_box)
                setPadding(px(12), px(7), px(12), px(7))
                isClickable = true
                setOnClickListener { selected = e.id; refresh() }
            }
            // Ready to hand in: the gold ?; tracked: the gold-set topaz the map and compass use.
            val mark = when { e.status == 2 -> R.drawable.map_quest_done; e.tracked && !showDone -> R.drawable.map_objective; else -> 0 }
            card.addView(text(e.title, 13f, if (e.id == selected) R.color.rifts_gold_light else R.color.rifts_gold).also { if (mark != 0) UiKit.lead(it, mark, 16) })
            card.addView(text(summary(e), 11f, R.color.rifts_text_dim).apply { maxLines = 1; ellipsize = android.text.TextUtils.TruncateAt.END })
            list.addView(card, LinearLayout.LayoutParams(-1, -2).apply { leftMargin = px(6); rightMargin = px(6); topMargin = px(3) })
        }
        showDetail(shown.firstOrNull { it.id == selected })
    }

    private fun summary(e: Entry): String = when (e.status) {
        2 -> if (e.giver.isNotEmpty()) "Return to ${e.giver}" else "Done"
        3 -> "Completed" + if (e.zone.isNotEmpty()) "  ·  ${e.zone}" else ""
        4 -> "Failed"
        else -> e.objectives.firstOrNull { it.second < it.third }?.let { progressLine(it) } ?: "In progress"
    }

    private fun progressLine(o: Triple<String, Int, Int>) = if (o.third > 1) "${o.first}  ${o.second}/${o.third}" else o.first

    private fun showDetail(e: Entry?) {
        detail.removeAllViews()
        if (e == null) return
        detail.addView(text(e.title, 17f, R.color.rifts_gold_light).apply {
            typeface = ResourcesCompat.getFont(ctx, R.font.cinzel) ?: Typeface.DEFAULT_BOLD
        })
        val meta = listOfNotNull(
            if (e.type == "Main") "Story" else e.type,
            e.zone.takeIf { it.isNotEmpty() },
            e.giver.takeIf { it.isNotEmpty() }?.let { "from $it" }
        ).joinToString("  ·  ")
        detail.addView(text(meta, 11f, R.color.rifts_text_dim))
        val status = when (e.status) {
            2 -> "Ready to hand in" + if (e.giver.isNotEmpty()) ": return to ${e.giver}" else ""
            3 -> "Completed"
            4 -> "Failed"
            else -> "In progress"
        }
        detail.addView(text(status, 12f, if (e.status == 2) R.color.rifts_gold else R.color.rifts_text).apply { setPadding(0, px(4), 0, 0) })

        if (e.open) {
            val b = Button(ctx).apply {
                text = if (e.tracked) "TRACKED ON THE COMPASS" else "TRACK THIS QUEST"
                setBackgroundResource(if (e.tracked) R.drawable.tab_active else R.drawable.ui_button_gold_small)
                setTextColor(ContextCompat.getColor(ctx, R.color.rifts_text))
                textSize = 11f
                isEnabled = !e.tracked
                setOnClickListener { track(e.id); refresh() }
            }
            detail.addView(b, LinearLayout.LayoutParams(-1, px(40)).apply { topMargin = px(8) })
        }

        if (e.objectives.isNotEmpty()) {
            detail.addView(heading("OBJECTIVES"))
            var reached = false
            for (o in e.objectives) {
                val done = o.second >= o.third
                // Objectives after the first unfinished one haven't come up yet.
                val upcoming = reached && !done
                if (!done) reached = true
                if (upcoming && e.open) continue
                // Done: a gold tick; still to do: an empty socket.
                detail.addView(text(progressLine(o), 12f, if (done) R.color.rifts_text_dim else R.color.rifts_text)
                    .also { UiKit.lead(it, if (done) R.drawable.ui_check else R.drawable.ui_socket_ring, 14) })
            }
        }
        if (e.rewards.isNotEmpty()) {
            detail.addView(heading("REWARDS"))
            detail.addView(text(e.rewards, 12f, R.color.rifts_gold_light))
        }
        if (e.offer.isNotEmpty()) {
            detail.addView(heading("THE STORY"))
            detail.addView(text(e.offer, 12f, R.color.rifts_text).apply { setLineSpacing(px(2).toFloat(), 1f) })
        }
        if (e.ending.isNotEmpty()) {
            detail.addView(heading("HOW IT ENDED"))
            detail.addView(text(e.ending, 12f, R.color.rifts_text).apply { setLineSpacing(px(2).toFloat(), 1f) })
        }
    }

    private fun heading(s: String) = text(s, 11f, R.color.rifts_gold).apply {
        setPadding(0, px(12), 0, px(3)); letterSpacing = 0.12f; setTypeface(typeface, Typeface.BOLD)
    }

    private fun tab(s: String, click: () -> Unit) = Button(ctx).apply {
        text = s
        textSize = 10f
        setBackgroundResource(R.drawable.tab_inactive)
        setTextColor(ContextCompat.getColor(ctx, R.color.rifts_gold_light))
        setPadding(0, 0, 0, 0)
        setOnClickListener { click() }
    }

    private fun px(v: Int) = (v * dp).toInt()

    private fun text(s: String, size: Float, color: Int) = TextView(ctx).apply {
        text = s
        textSize = size
        setTextColor(ContextCompat.getColor(ctx, color))
    }
}
