package com.example.rifts

import android.content.Context
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.RectF
import android.graphics.Typeface
import android.graphics.drawable.GradientDrawable
import android.view.Gravity
import android.view.View
import android.widget.Button
import android.widget.FrameLayout
import android.widget.LinearLayout
import android.widget.TextView
import androidx.core.content.ContextCompat
import androidx.core.content.res.ResourcesCompat

// The daily and weekly board (QuestBoard.h): today's three tasks and this
// week's three, each with its bar, and the chest each set opens, with the time
// left until they turn over. Tasks pay the moment they're done (the HUD's
// banner, QuestRewards.kt); the board is where to see what's asked.
// Native side: getBoardRows() (Renderer.h has the row format).
class BoardScreen(context: Context, private val rows: () -> Array<String>?, private val close: () -> Unit) {
    private val ctx = context
    private val dp = context.resources.displayMetrics.density
    private val handler = android.os.Handler(android.os.Looper.getMainLooper())
    private val dailyCol = column()
    private val weeklyCol = column()
    private val streakLine = text("", 12f, R.color.rifts_gold_light)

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
        top.addView(text("DAILY & WEEKLY", 16f, R.color.rifts_gold).apply { typeface = cinzel() })
        top.addView(streakLine, LinearLayout.LayoutParams(0, -2, 1f).apply { leftMargin = px(16) })
        top.addView(Button(context).apply {
            text = "BACK"; textSize = 11f; setBackgroundResource(R.drawable.btn_fantasy)
            setTextColor(ContextCompat.getColor(context, R.color.rifts_text)); setPadding(0, 0, 0, 0)
            setOnClickListener { close() }
        }, LinearLayout.LayoutParams(px(92), px(38)))
        addView(top, FrameLayout.LayoutParams(-1, -2).apply { leftMargin = px(30); rightMargin = px(30); topMargin = px(6) })
        val cols = LinearLayout(context).apply { orientation = LinearLayout.HORIZONTAL }
        cols.addView(dailyCol, LinearLayout.LayoutParams(0, -1, 1f))
        cols.addView(weeklyCol, LinearLayout.LayoutParams(0, -1, 1f).apply { leftMargin = px(16) })
        addView(cols, FrameLayout.LayoutParams(-1, -1).apply { leftMargin = px(36); rightMargin = px(36); topMargin = px(58); bottomMargin = px(10) })
    }

    private val tick = object : Runnable {
        override fun run() { if (view.visibility == View.VISIBLE) { refresh(); handler.postDelayed(this, 1000) } }
    }

    fun show() { view.visibility = View.VISIBLE; refresh(); handler.removeCallbacks(tick); handler.postDelayed(tick, 1000) }
    fun hide() { handler.removeCallbacks(tick) }

    private fun refresh() {
        val all = rows() ?: return
        val head = all.firstOrNull { it.startsWith("H|") }?.split("|") ?: return
        val leftDay = head.getOrNull(1)?.toLongOrNull() ?: 0L
        val leftWeek = head.getOrNull(2)?.toLongOrNull() ?: 0L
        val streak = head.getOrNull(3)?.toIntOrNull() ?: 0
        val dayChest = head.getOrNull(4) == "1"
        val weekChest = head.getOrNull(5) == "1"
        streakLine.text = if (streak > 1) "Daily chest streak: $streak days (+${10 * minOf(5, streak - 1)}% gold)" else "Open the daily chest on days in a row for a streak"
        val tasks = all.filter { it.startsWith("T|") }.map { it.split("|") }
        fill(dailyCol, "TODAY", "Turns over in " + clock(leftDay), tasks.filter { it.getOrNull(1) == "0" }, dayChest, false)
        fill(weeklyCol, "THIS WEEK", "Turns over in " + clock(leftWeek), tasks.filter { it.getOrNull(1) == "1" }, weekChest, true)
    }

    private fun fill(col: LinearLayout, title: String, left: String, tasks: List<List<String>>, chest: Boolean, weekly: Boolean) {
        col.removeAllViews()
        val head = LinearLayout(ctx).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.BOTTOM }
        head.addView(text(title, 15f, R.color.rifts_gold).apply { typeface = cinzel() })
        head.addView(text(left, 11f, R.color.rifts_text).apply { gravity = Gravity.END }, LinearLayout.LayoutParams(0, -2, 1f))
        col.addView(head)
        for (t in tasks) {
            val prog = t.getOrNull(3)?.toIntOrNull() ?: 0
            val target = t.getOrNull(4)?.toIntOrNull() ?: 1
            val done = t.getOrNull(5) == "1"
            col.addView(card(t.getOrNull(2) ?: "", prog, target, done, weekly), LinearLayout.LayoutParams(-1, px(50)).apply { topMargin = px(5) })
        }
        val doneCount = tasks.count { it.getOrNull(5) == "1" }
        val about = if (weekly) "Rare mana stone, 5 bars, gold and XP" else "A mana stone, gold and XP; more on a streak"
        col.addView(chestCard(if (weekly) "THE WEEK'S CHEST" else "THE DAY'S CHEST", if (chest) "Opened" else "$doneCount of 3 done: opens when all are", about, chest, weekly),
            LinearLayout.LayoutParams(-1, px(56)).apply { topMargin = px(8) })
    }

    private fun card(what: String, prog: Int, target: Int, done: Boolean, weekly: Boolean): View = LinearLayout(ctx).apply {
        orientation = LinearLayout.VERTICAL
        setPadding(px(12), px(4), px(12), px(4))
        background = GradientDrawable().apply {
            setColor(if (done) Color.argb(220, 38, 34, 18) else Color.argb(215, 16, 13, 10)); cornerRadius = 6 * dp
            setStroke((1.4f * dp).toInt(), if (done) Color.rgb(236, 196, 104) else if (weekly) Color.argb(200, 150, 120, 210) else Color.argb(170, 150, 120, 70))
        }
        val line = LinearLayout(ctx).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_VERTICAL }
        line.addView(text((if (done) "✔  " else "") + what, 13f, if (done) R.color.rifts_gold_light else R.color.rifts_text), LinearLayout.LayoutParams(0, -2, 1f))
        line.addView(text("${minOf(prog, target)} / $target", 12f, R.color.rifts_gold_light))
        addView(line)
        addView(Bar(ctx, prog.toFloat() / maxOf(1, target), done, weekly), LinearLayout.LayoutParams(-1, px(8)).apply { topMargin = px(5) })
    }

    private fun chestCard(name: String, state: String, about: String, open: Boolean, weekly: Boolean): View = LinearLayout(ctx).apply {
        orientation = LinearLayout.VERTICAL
        gravity = Gravity.CENTER_VERTICAL
        setPadding(px(14), px(6), px(12), px(6))
        background = GradientDrawable().apply {
            colors = if (weekly) intArrayOf(Color.argb(230, 60, 34, 104), Color.argb(230, 24, 14, 44)) else intArrayOf(Color.argb(230, 96, 58, 16), Color.argb(230, 36, 20, 6))
            orientation = GradientDrawable.Orientation.TOP_BOTTOM
            cornerRadius = 8 * dp
            setStroke((1.8f * dp).toInt(), Color.rgb(240, 202, 110))
        }
        alpha = if (open) 0.6f else 1f
        val line = LinearLayout(ctx).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_VERTICAL }
        line.addView(text(name, 14f, R.color.rifts_gold_light).apply { typeface = cinzel() }, LinearLayout.LayoutParams(0, -2, 1f))
        line.addView(text(state, 11f, R.color.rifts_text))
        addView(line)
        addView(text(about, 11f, R.color.rifts_text))
    }

    // A progress bar: gold for the day, violet for the week, bright when full.
    private class Bar(c: Context, private val f: Float, private val done: Boolean, private val weekly: Boolean) : View(c) {
        private val p = Paint(Paint.ANTI_ALIAS_FLAG)
        override fun onDraw(c: Canvas) {
            val r = height / 2f
            p.color = Color.argb(200, 0, 0, 0)
            c.drawRoundRect(RectF(0f, 0f, width.toFloat(), height.toFloat()), r, r, p)
            p.color = when { done -> Color.rgb(255, 214, 110); weekly -> Color.rgb(160, 120, 240); else -> Color.rgb(214, 150, 54) }
            val w = width * f.coerceIn(0f, 1f)
            if (w > 1f) c.drawRoundRect(RectF(0f, 0f, maxOf(w, height.toFloat()), height.toFloat()), r, r, p)
        }
    }

    private fun clock(s: Long): String {
        val d = s / 86400; val h = (s % 86400) / 3600; val m = (s % 3600) / 60
        return if (d > 0) "${d}d ${h}h" else if (h > 0) "${h}h ${m}m" else "${m}m ${s % 60}s"
    }

    private fun column() = LinearLayout(ctx).apply { orientation = LinearLayout.VERTICAL }
    private fun cinzel() = ResourcesCompat.getFont(ctx, R.font.cinzel) ?: Typeface.DEFAULT_BOLD
    private fun px(v: Int) = (v * dp).toInt()
    private fun text(s: String, size: Float, color: Int) = TextView(ctx).apply {
        text = s; textSize = size; setTextColor(ContextCompat.getColor(ctx, color))
    }
}
