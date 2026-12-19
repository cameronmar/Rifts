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

// The character sheet, Diablo-sized: who you are and your attributes (compact
// rows, a + to spend each point) on the left, what they add up to (strike
// power, Armour Defence, block, health, mana...) in the middle, and a slim
// rail to the skills, inventory and quests on the right.
class CharacterScreen(
    context: Context,
    private val summary: () -> String,            // getClassSummaryText: who you are, then renown and armour lines
    private val points: () -> Int,
    private val attributes: () -> Array<String>?, // "name|points"
    private val invest: (String) -> Unit,
    private val refund: (String) -> Boolean,
    private val draftCount: (String) -> Int,
    private val draftTotal: () -> Int,
    private val commit: () -> Unit,
    private val revert: () -> Unit,
    private val pendingChanged: () -> Unit = {},
    private val derived: () -> Array<String>?,    // "group|label|value"
    private val openSkills: () -> Unit,
    private val openInventory: () -> Unit,
    private val openQuests: () -> Unit,
    private val close: () -> Unit,
    private val cycleTitle: () -> String = { "" },   // the next earned title (Character::cycleTitle); "" none worn
) {
    private val ctx = context
    private val dp = context.resources.displayMetrics.density
    private val who = text("", 11f, R.color.rifts_text)
    private val leftPane = LinearLayout(context).apply { orientation = LinearLayout.VERTICAL; setPadding(px(14), px(10), px(14), px(10)) }
    private var skillsTab: Button? = null
    private val middlePane = LinearLayout(context).apply { orientation = LinearLayout.VERTICAL; setPadding(px(14), px(10), px(14), px(10)) }

    val view = FrameLayout(context).apply {
        setBackgroundResource(R.drawable.screen_backdrop_ornate)
        isClickable = true
        visibility = View.GONE
        val page = LinearLayout(context).apply { orientation = LinearLayout.VERTICAL; setPadding(px(18), px(6), px(18), px(6)) }
        val top = LinearLayout(context).apply {
            orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_VERTICAL
            setBackgroundResource(R.drawable.tab_active); setPadding(px(16), px(4), px(16), px(4))
        }
        top.addView(text("CHARACTER", 14f, R.color.rifts_gold).apply { typeface = cinzel() })
        top.addView(who, LinearLayout.LayoutParams(0, -2, 1f).apply { leftMargin = px(14) })
        page.addView(top)
        val body = LinearLayout(context).apply { orientation = LinearLayout.HORIZONTAL }
        body.addView(LinearLayout(context).apply {
            setBackgroundResource(R.drawable.panel_card)
            addView(ScrollView(context).apply { addView(leftPane) }, LinearLayout.LayoutParams(-1, -1))
        }, LinearLayout.LayoutParams(0, -1, 1f))
        body.addView(LinearLayout(context).apply {
            setBackgroundResource(R.drawable.panel_card)
            addView(ScrollView(context).apply { addView(middlePane) }, LinearLayout.LayoutParams(-1, -1))
        }, LinearLayout.LayoutParams(0, -1, 1.1f).apply { leftMargin = px(8) })
        val rail = LinearLayout(context).apply { orientation = LinearLayout.VERTICAL }
        for ((label, go) in listOf("SKILLS" to openSkills, "INVENTORY" to openInventory, "QUESTS" to openQuests))
            rail.addView(button(label, R.drawable.tab_inactive) { go() }.also { if (label == "SKILLS") skillsTab = it },
                LinearLayout.LayoutParams(px(96), px(34)).apply { bottomMargin = px(4) })
        rail.addView(button("TITLE", R.drawable.tab_inactive) {
            val t = cycleTitle()
            UiKit.toast(ctx, if (t.isEmpty()) "No title worn" else "Wearing: $t", false)
            refresh()
        }, LinearLayout.LayoutParams(px(96), px(34)).apply { bottomMargin = px(4) })
        rail.addView(View(context), LinearLayout.LayoutParams(1, 0, 1f))
        rail.addView(button("CLOSE", R.drawable.btn_fantasy) { close() }, LinearLayout.LayoutParams(px(96), px(36)))
        body.addView(rail, LinearLayout.LayoutParams(-2, -1).apply { leftMargin = px(8) })
        page.addView(body, LinearLayout.LayoutParams(-1, 0, 1f).apply { topMargin = px(6) })
        addView(page, FrameLayout.LayoutParams(-1, -1))
    }

    fun show() = refresh()

    private fun refresh() {
        val lines = summary().split("\n")
        who.text = lines.firstOrNull() ?: ""
        leftPane.removeAllViews()
        for (l in lines.drop(1)) leftPane.addView(text(l, 10f, R.color.rifts_text_dim))
        val p = points()
        leftPane.addView(heading(if (p > 0) "ATTRIBUTES  ·  $p TO SPEND" else "ATTRIBUTES"))
        val pending = draftTotal()
        skillsTab?.let { PendingGlow.set(it, pending > 0) }
        pendingChanged()
        if (pending > 0) {
            leftPane.addView(text("$pending point${if (pending == 1) "" else "s"} not yet committed. COMMIT locks them in.", 10f, R.color.rifts_text_dim).apply { setPadding(0, px(6), 0, px(4)) })
            val bar = LinearLayout(ctx).apply { orientation = LinearLayout.HORIZONTAL }
            bar.addView(button("COMMIT", R.drawable.ui_button_gold_small) { commit(); refresh() }, LinearLayout.LayoutParams(0, px(34), 1f))
            bar.addView(button("UNDO ALL", R.drawable.pause_row_button) { revert(); refresh() }, LinearLayout.LayoutParams(0, px(34), 1f).apply { leftMargin = px(6) })
            leftPane.addView(bar)
        }
        for (row in attributes() ?: emptyArray()) {
            val f = row.split("|")
            val name = f.getOrElse(0) { "" }
            val r = LinearLayout(ctx).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_VERTICAL; setPadding(0, px(2), 0, px(2)) }
            r.addView(text(name, 13f, R.color.rifts_text), LinearLayout.LayoutParams(0, -2, 1f))
            val added = draftCount(name)
            if (added > 0) r.addView(text("+$added", 11f, R.color.rifts_gold).apply { setTextColor(android.graphics.Color.rgb(120, 210, 110)) })
            r.addView(text(f.getOrElse(1) { "0" }, 13f, R.color.rifts_gold_light).apply { gravity = Gravity.END }, LinearLayout.LayoutParams(px(36), -2))
            r.addView(button("", R.drawable.steel_minus) { refund(name); refresh() }.apply {
                contentDescription = "Take a point back from $name"
                isEnabled = added > 0; alpha = if (added > 0) 1f else 0.35f
            }, LinearLayout.LayoutParams(px(34), px(30)).apply { leftMargin = px(8) })
            r.addView(button("", R.drawable.steel_plus) { invest(name); refresh() }.apply {
                contentDescription = "Put a point in $name"
                isEnabled = p > 0; alpha = if (p > 0) 1f else 0.35f
            }, LinearLayout.LayoutParams(px(34), px(30)).apply { leftMargin = px(4) })
            leftPane.addView(r)
            leftPane.addView(UiKit.rule(ctx), LinearLayout.LayoutParams(-1, px(5)))
        }
        middlePane.removeAllViews()
        var group = ""
        for (row in derived() ?: emptyArray()) {
            val f = row.split("|")
            if (f.size < 3) continue
            if (f[0] != group) { group = f[0]; middlePane.addView(heading(group.uppercase())) }
            val r = LinearLayout(ctx).apply { orientation = LinearLayout.HORIZONTAL; setPadding(0, px(1), 0, px(1)) }
            r.addView(text(f[1], 12f, R.color.rifts_text), LinearLayout.LayoutParams(0, -2, 1f))
            r.addView(text(f[2], 12f, R.color.rifts_gold_light).apply { gravity = Gravity.END })
            middlePane.addView(r)
        }
    }

    private fun heading(s: String) = text(s, 10f, R.color.rifts_gold).apply {
        letterSpacing = 0.12f; setTypeface(typeface, Typeface.BOLD); setPadding(0, px(8), 0, px(3))
    }
    private fun button(s: String, bg: Int, click: () -> Unit) = Button(ctx).apply {
        text = s; textSize = 10f
        setBackgroundResource(bg)
        setTextColor(ContextCompat.getColor(ctx, R.color.rifts_text))
        setPadding(0, 0, 0, 0)
        minWidth = 0; minimumWidth = 0; minHeight = 0; minimumHeight = 0
        setOnClickListener { click() }
    }
    private fun cinzel() = ResourcesCompat.getFont(ctx, R.font.cinzel) ?: Typeface.DEFAULT_BOLD
    private fun px(v: Int) = (v * dp).toInt()
    private fun text(s: String, size: Float, color: Int) = TextView(ctx).apply {
        text = s; textSize = size; setTextColor(ContextCompat.getColor(ctx, color))
    }
}
