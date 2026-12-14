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

// TEST MODES (debug builds, docs/TEST_MODES.md): the title screen's menu of features to test. The groups
// down the left; the chosen group's features on the right, each with its own START. A feature starts a
// throwaway character already where that feature is played, the story set by the engine before a frame
// of the prologue runs (Renderer::TestStart), so nothing has to be played through first. Nothing is saved.
//
// skip: every quest before it done ("" = the very start). quest: then started. place: Renderer::TestStart
// (0 where the story puts you, 1 at x,z, 2 the raid gate, 3 the hub, 4 by the first slaver camp, 5 by an
// ore vein). town: 0 none, 1 just founded, 2 built up. then: run once the character stands there.
class TestMode(val name: String, val about: String, val skip: String = ACT1_DONE, val quest: String = "",
               val place: Int = 3, val x: Float = 0f, val z: Float = 0f, val town: Int = 0, val hint: String = "",
               val then: (() -> Unit)? = null) {
    // Act 1 done, Tarrow met too: the skip completes every story quest before the one named, and
    // mary_thread is the first quest listed after a1_tarrow (a hidden side quest, left as it is).
    companion object { const val ACT1_DONE = "mary_thread" }
}
class TestGroup(val name: String, val about: String, val modes: List<TestMode>)

class TestModesScreen(
    context: Context,
    private val groups: List<TestGroup>,
    private val start: (TestMode) -> Unit,
    private val close: () -> Unit,
    private val sound: (String) -> Unit
) {
    private val ctx = context
    private val dp = context.resources.displayMetrics.density
    private var picked = 0
    private var busy = false

    private val list = LinearLayout(context).apply { orientation = LinearLayout.VERTICAL }
    private val title = text("", 18f, R.color.rifts_gold).apply { typeface = cinzel() }
    private val about = text("", 12f, R.color.rifts_text)
    private val modes = LinearLayout(context).apply { orientation = LinearLayout.VERTICAL }
    private val status = text("", 12f, R.color.rifts_gold_light)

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
        top.addView(text("TEST MODES", 16f, R.color.rifts_gold).apply { typeface = cinzel() }, LinearLayout.LayoutParams(-2, -2))
        top.addView(text("   A throwaway character, set up and ready. Nothing is saved.", 11f, R.color.rifts_text), LinearLayout.LayoutParams(0, -2, 1f))
        top.addView(button("BACK") { if (!busy) close() }, LinearLayout.LayoutParams(px(92), px(38)))
        addView(top, FrameLayout.LayoutParams(-1, -2).apply { leftMargin = px(30); rightMargin = px(30); topMargin = px(6) })

        val body = LinearLayout(context).apply { orientation = LinearLayout.HORIZONTAL }
        body.addView(ScrollView(context).apply { addView(list) }, LinearLayout.LayoutParams(px(210), -1))
        val right = LinearLayout(context).apply {
            orientation = LinearLayout.VERTICAL
            setBackgroundResource(R.drawable.panel_card)
            setPadding(px(18), px(10), px(16), px(10))
        }
        right.addView(title)
        right.addView(about, LinearLayout.LayoutParams(-1, -2).apply { topMargin = px(2); bottomMargin = px(6) })
        right.addView(ScrollView(context).apply { addView(modes) }, LinearLayout.LayoutParams(-1, 0, 1f))
        right.addView(status, LinearLayout.LayoutParams(-1, -2).apply { topMargin = px(4) })
        body.addView(right, LinearLayout.LayoutParams(0, -1, 1f).apply { leftMargin = px(12) })
        addView(body, FrameLayout.LayoutParams(-1, -1).apply { leftMargin = px(30); rightMargin = px(30); topMargin = px(56); bottomMargin = px(8) })
    }

    fun show() { busy = false; status.text = ""; refresh(); view.visibility = View.VISIBLE }
    fun hide() { busy = false; view.visibility = View.GONE }
    fun back() { if (!busy) close() }
    // While a test sets itself up: the menu stays up (no glimpse of the camp), its buttons dead.
    fun setBusy(line: String) { busy = true; status.text = line; refresh() }
    fun idle(line: String) { busy = false; status.text = line; refresh() }

    private fun refresh() {
        picked = picked.coerceIn(0, groups.size - 1)
        list.removeAllViews()
        groups.forEachIndexed { i, g -> list.addView(groupCard(i, g), LinearLayout.LayoutParams(-1, px(52)).apply { bottomMargin = px(6) }) }   // all five fit a 360dp-high screen
        val g = groups[picked]
        title.text = g.name
        about.text = g.about
        modes.removeAllViews()
        for (m in g.modes) modes.addView(modeCard(m), LinearLayout.LayoutParams(-1, -2).apply { bottomMargin = px(6) })
    }

    private fun groupCard(i: Int, g: TestGroup): View = LinearLayout(ctx).apply {
        orientation = LinearLayout.VERTICAL
        gravity = Gravity.CENTER_VERTICAL
        setPadding(px(12), px(6), px(10), px(6))
        isClickable = true
        setOnClickListener { if (!busy) { picked = i; sound("coin"); refresh() } }
        background = UiKit.box(context, if (i == picked) UiKit.Box.LIT else UiKit.Box.PLAIN)
        addView(text(g.name, 14f, R.color.rifts_gold_light).apply { typeface = cinzel() })
        addView(text("${g.modes.size} to test", 10f, R.color.rifts_text))
    }

    private fun modeCard(m: TestMode): View = LinearLayout(ctx).apply {
        orientation = LinearLayout.HORIZONTAL
        gravity = Gravity.CENTER_VERTICAL
        setPadding(px(12), px(8), px(10), px(8))
        background = UiKit.box(context, UiKit.Box.PLAIN)
        alpha = if (busy) 0.6f else 1f
        val words = LinearLayout(context).apply { orientation = LinearLayout.VERTICAL }
        words.addView(text(m.name, 14f, R.color.rifts_gold_light).apply { typeface = cinzel() })
        words.addView(text(m.about, 11f, R.color.rifts_text))
        addView(words, LinearLayout.LayoutParams(0, -2, 1f))
        addView(button("START") { if (!busy) { sound("coin"); start(m) } }, LinearLayout.LayoutParams(px(96), px(38)).apply { leftMargin = px(10) })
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
