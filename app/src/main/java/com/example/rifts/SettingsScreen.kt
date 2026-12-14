package com.example.rifts

import android.content.Context
import android.content.SharedPreferences
import android.view.Gravity
import android.view.View
import android.widget.Button
import android.widget.FrameLayout
import android.widget.ImageView
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.SeekBar
import android.widget.TextView
import androidx.core.content.ContextCompat

// Every setting on one screen (it was a pop-up for each): the camera and how the game looks on the left,
// performance and sound on the right. A change is kept and applied as it's made, so there's nothing to
// confirm. Opened from the title screen and the pause menu, over whichever it came from.
class SettingsScreen(
    context: Context,
    private val prefs: () -> SharedPreferences,
    private val cameraView: () -> Int,       // (older saves kept it another way)
    private val apply: () -> Unit,
    private val applySound: () -> Unit,
    private val sound: (String) -> Unit,
) {
    private val ctx = context
    private val dp = context.resources.displayMetrics.density
    private fun px(v: Int) = (v * dp).toInt()
    private fun colour(id: Int) = ContextCompat.getColor(ctx, id)

    private val left = column()
    private val right = column()
    val view = FrameLayout(context).apply {
        // (Solid underneath: the backdrop alone let the title screen show through.)
        background = android.graphics.drawable.LayerDrawable(arrayOf(
            android.graphics.drawable.ColorDrawable(0xFF0E1219.toInt()), ContextCompat.getDrawable(context, R.drawable.screen_backdrop_ornate)!!))
        isClickable = true           // nothing under it is touched
        visibility = View.GONE
    }

    private fun column() = LinearLayout(ctx).apply { orientation = LinearLayout.VERTICAL }

    init {
        val page = column().apply { setPadding(px(30), px(16), px(30), px(16)) }
        val head = LinearLayout(ctx).apply { gravity = Gravity.CENTER_VERTICAL }
        head.addView(TextView(ctx).apply {
            text = "Settings"
            textSize = 24f
            setTypeface(typeface, android.graphics.Typeface.BOLD)
            setTextColor(colour(R.color.rifts_gold_light))
        }, LinearLayout.LayoutParams(0, -2, 1f))
        head.addView(ImageView(ctx).apply {
            setImageResource(R.drawable.ui_close_button)
            contentDescription = "Close settings"
            setPadding(px(5), px(5), px(5), px(5))
            setOnClickListener { hide() }
        }, LinearLayout.LayoutParams(px(48), px(48)))
        page.addView(head)
        val columns = LinearLayout(ctx)
        columns.addView(left, LinearLayout.LayoutParams(0, -2, 1f).apply { rightMargin = px(14) })
        columns.addView(right, LinearLayout.LayoutParams(0, -2, 1f))
        page.addView(ScrollView(ctx).apply { addView(columns); isVerticalScrollBarEnabled = false }, LinearLayout.LayoutParams(-1, 0, 1f))
        view.addView(page, FrameLayout.LayoutParams(-1, -1))
    }

    fun isOpen() = view.visibility == View.VISIBLE

    fun show() {
        build()
        view.visibility = View.VISIBLE
        view.bringToFront()
        view.alpha = 0f
        view.animate().alpha(1f).setDuration(140).start()
    }

    fun hide() {
        view.animate().cancel()
        view.visibility = View.GONE
    }

    private fun build() {
        left.removeAllViews()
        right.removeAllViews()
        val p = prefs()
        choice(left, "Camera", listOf(
            "Top-down" to "See the whole fight from above.",
            "Third person" to "Close behind. Drag the screen to look round.",
            "First person" to "Through your own eyes. Drag the screen to look round."),
            cameraView()) { p.edit().putInt("camview", it).apply(); apply() }
        choice(left, "Detail", listOf(
            "Low" to "Fastest. Less detail far off.",
            "Medium" to "Best for most phones.",
            "High" to "More detail far off, and glowing light.",
            "Ultra" to "Everything. For the fastest devices."),
            p.getInt("quality", 1)) { p.edit().putInt("quality", it).apply(); apply() }
        toggles(right, "Display", listOf(
            Toggle("Shadows", "", "shadows", true),
            Toggle("Smooth 60 fps", "Off saves battery, at a steady 30.", "fps60", true),
            Toggle("Lower resolution", "Softer, and a little faster.", "lowres", false),
            Toggle("Camera bob", "A slight sway as you move.", "cambob", true)))
        val box = card(right, "Sound")
        slider(box, "Music", "music_vol", 60)
        slider(box, "Effects", "sfx_vol", 100)
    }

    private class Toggle(val name: String, val about: String, val key: String, val def: Boolean)

    private fun card(into: LinearLayout, title: String): LinearLayout {
        into.addView(TextView(ctx).apply {
            text = title
            textSize = 15f
            setTypeface(typeface, android.graphics.Typeface.BOLD)
            setTextColor(colour(R.color.rifts_gold_light))
            setPadding(px(4), px(4), 0, px(4))
        })
        val box = column().apply {
            setBackgroundResource(R.drawable.ui_panel_small)
            setPadding(px(14), px(12), px(14), px(12))
        }
        into.addView(box, LinearLayout.LayoutParams(-1, -2).apply { bottomMargin = px(10) })
        return box
    }

    private fun choice(into: LinearLayout, title: String, options: List<Pair<String, String>>, now: Int, pick: (Int) -> Unit) {
        val box = card(into, title)
        val about = TextView(ctx).apply { textSize = 12f; setTextColor(colour(R.color.rifts_text)); setPadding(px(4), px(6), 0, 0) }
        val row = LinearLayout(ctx)
        val buttons = ArrayList<Button>()
        fun show(k: Int) {
            buttons.forEachIndexed { i, b ->
                b.setBackgroundResource(if (i == k) R.drawable.ui_tab_gold else R.drawable.ui_tab_small)
                b.setTextColor(colour(if (i == k) R.color.rifts_gold_light else R.color.rifts_text))
                b.setPadding(px(2), 0, px(2), 0)
                b.isSelected = i == k
                b.contentDescription = "$title: ${options[i].first}. ${options[i].second}" + if (i == k) " Chosen." else ""
            }
            about.text = options.getOrNull(k)?.second ?: ""
        }
        options.forEachIndexed { i, o ->
            val b = Button(ctx).apply {
                text = o.first
                textSize = 12f
                isAllCaps = false
                maxLines = 1
                minWidth = 0
                minimumWidth = 0
                setOnClickListener { sound("coin"); show(i); pick(i) }
            }
            buttons.add(b)
            row.addView(b, LinearLayout.LayoutParams(0, px(48), 1f).apply { if (i > 0) leftMargin = px(4) })
        }
        box.addView(row)
        box.addView(about)
        show(now)
    }

    private fun toggles(into: LinearLayout, title: String, list: List<Toggle>) {
        val box = card(into, title)
        val p = prefs()
        for (t in list) {
            val gem = ImageView(ctx)
            fun show(on: Boolean) { gem.setImageResource(if (on) R.drawable.hud_ultimate else R.drawable.ui_socket_ring); gem.alpha = if (on) 1f else 0.6f }
            show(p.getBoolean(t.key, t.def))
            val row = LinearLayout(ctx).apply { gravity = Gravity.CENTER_VERTICAL; minimumHeight = px(48) }
            val words = column()
            words.addView(TextView(ctx).apply { text = t.name; textSize = 14f; setTextColor(colour(R.color.rifts_gold_light)) })
            if (t.about.isNotEmpty()) words.addView(TextView(ctx).apply { text = t.about; textSize = 11f; setTextColor(colour(R.color.rifts_text)) })
            row.addView(words, LinearLayout.LayoutParams(0, -2, 1f))
            row.addView(gem, LinearLayout.LayoutParams(px(34), px(34)))
            fun say(on: Boolean) { row.contentDescription = "${t.name}, ${if (on) "on" else "off"}. ${t.about}" }
            say(p.getBoolean(t.key, t.def))
            row.setOnClickListener {
                val on = !p.getBoolean(t.key, t.def)
                p.edit().putBoolean(t.key, on).apply()
                show(on); say(on)
                sound("coin")
                apply()
            }
            box.addView(row)
        }
    }

    private fun slider(box: LinearLayout, label: String, key: String, def: Int) {
        val p = prefs()
        val text = TextView(ctx).apply { textSize = 14f; setTextColor(colour(R.color.rifts_gold_light)) }
        val bar = SeekBar(ctx).apply {
            max = 100
            progress = p.getInt(key, def)
            contentDescription = "$label volume"
            progressDrawable = ContextCompat.getDrawable(ctx, R.drawable.slider_track)
            thumb = ContextCompat.getDrawable(ctx, R.drawable.slider_thumb)
            splitTrack = false
            setPadding(px(14), px(10), px(14), px(10))
        }
        fun show() { text.text = "$label  ${bar.progress}%" }
        show()
        bar.setOnSeekBarChangeListener(object : SeekBar.OnSeekBarChangeListener {
            override fun onProgressChanged(sb: SeekBar, v: Int, user: Boolean) {
                if (!user) return
                show()
                p.edit().putInt(key, v).apply()
                applySound()
            }
            override fun onStartTrackingTouch(sb: SeekBar) {}
            override fun onStopTrackingTouch(sb: SeekBar) { if (key == "sfx_vol") sound("clang") }
        })
        box.addView(text)
        box.addView(bar, LinearLayout.LayoutParams(-1, px(40)))
    }
}
