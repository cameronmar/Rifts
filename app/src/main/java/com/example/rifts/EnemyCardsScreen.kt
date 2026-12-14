package com.example.rifts

import android.content.Context
import android.view.Gravity
import android.view.View
import android.widget.Button
import android.widget.FrameLayout
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import androidx.core.content.ContextCompat

// The Enemy Cards screen: each listed enemy at a chosen class and level, with
// what the player's blows do to it and what its blows do to the player.
class EnemyCardsScreen(
    context: Context,
    private val rows: (level: Int, enemyClass: Int) -> Array<String>?,
    private val close: () -> Unit
) {
    private val ctx = context
    private val dp = context.resources.displayMetrics.density
    private val classes = listOf("Foot Soldier", "Elite", "Captain", "Commander", "General")
    private var level = 1
    private var enemyClass = 0
    private val levelText = text("", 15f, R.color.rifts_gold)
    private val list = LinearLayout(context).apply { orientation = LinearLayout.VERTICAL }
    private val classButtons = ArrayList<Button>()

    val view = FrameLayout(context).apply {
        setBackgroundResource(R.drawable.screen_backdrop_ornate)
        isClickable = true
        visibility = View.GONE
        val page = LinearLayout(context).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(px(70), px(12), px(70), px(10))
        }
        val top = LinearLayout(context).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_VERTICAL }
        top.addView(text("ENEMY CARDS", 18f, R.color.rifts_gold), LinearLayout.LayoutParams(0, -2, 1f))
        top.addView(button("", 44) { step(-1) }.apply { background = UiKit.sign(ctx, false, R.drawable.pause_row_button); contentDescription = "Level down" })
        top.addView(levelText, LinearLayout.LayoutParams(px(84), -2).apply { leftMargin = px(4); rightMargin = px(4) })
        levelText.gravity = Gravity.CENTER
        top.addView(button("", 44) { step(1) }.apply { background = UiKit.sign(ctx, true, R.drawable.pause_row_button); contentDescription = "Level up" })
        top.addView(button("CLOSE", 90) { close() }, LinearLayout.LayoutParams(px(90), px(40)).apply { leftMargin = px(16) })
        page.addView(top)
        val tabs = LinearLayout(context).apply { orientation = LinearLayout.HORIZONTAL }
        for ((i, name) in classes.withIndex()) {
            val b = button(name.uppercase(), 0) { enemyClass = i; refresh() }
            b.textSize = 10f
            classButtons.add(b)
            tabs.addView(b, LinearLayout.LayoutParams(0, px(36), 1f).apply { leftMargin = px(2); rightMargin = px(2) })
        }
        page.addView(tabs, LinearLayout.LayoutParams(-1, -2).apply { topMargin = px(6); bottomMargin = px(6) })
        page.addView(ScrollView(context).apply { addView(list) }, LinearLayout.LayoutParams(-1, 0, 1f))
        addView(page, FrameLayout.LayoutParams(-1, -1))
    }

    fun show(atLevel: Int, atClass: Int) {
        level = atLevel.coerceAtLeast(1)
        enemyClass = atClass
        refresh()
    }

    private fun step(by: Int) {
        level = (level + by).coerceAtLeast(1)
        refresh()
    }

    private fun refresh() {
        levelText.text = "Level $level"
        for ((i, b) in classButtons.withIndex())
            b.setBackgroundResource(if (i == enemyClass) R.drawable.tab_active else R.drawable.tab_inactive)
        list.removeAllViews()
        for (row in rows(level, enemyClass) ?: emptyArray()) {
            val f = row.split("|")
            if (f.size < 13) continue
            val card = LinearLayout(ctx).apply {
                orientation = LinearLayout.VERTICAL
                setBackgroundResource(R.drawable.creator_box)
                setPadding(px(14), px(8), px(14), px(8))
            }
            card.addView(text(f[0], 14f, R.color.rifts_gold))
            if (f[1].isNotEmpty()) card.addView(text(f[1], 11f, R.color.rifts_text_dim))
            card.addView(text("Health ${f[2]}   Attack ${f[3]} (${f[6]})   Defence ${f[4]}   XP ${f[5]}", 12f, R.color.rifts_text))
            card.addView(text("You hit for ${f[7]}, heavy ${f[8]}  -  about ${f[9]} hits to kill", 12f, R.color.rifts_gold_light))
            card.addView(text("It hits you for ${f[10]}  -  about ${f[11]} hits to fall", 12f, R.color.rifts_gold_light))
            if (f[12].isNotEmpty()) card.addView(text("Spell damage: ${f[12]}", 11f, R.color.rifts_text_dim))
            list.addView(card, LinearLayout.LayoutParams(-1, -2).apply { bottomMargin = px(6) })
        }
    }

    private fun px(v: Int) = (v * dp).toInt()

    private fun text(s: String, size: Float, color: Int) = TextView(ctx).apply {
        text = s
        textSize = size
        setTextColor(ContextCompat.getColor(ctx, color))
    }

    private fun button(s: String, widthDp: Int, click: () -> Unit) = Button(ctx).apply {
        text = s
        setBackgroundResource(R.drawable.pause_row_button)
        setTextColor(ContextCompat.getColor(ctx, R.color.rifts_gold_light))
        setPadding(0, 0, 0, 0)
        setOnClickListener { click() }
        if (widthDp > 0) layoutParams = LinearLayout.LayoutParams(px(widthDp), px(40))
    }
}
