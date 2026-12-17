package com.example.rifts

import android.content.Context
import android.os.Handler
import android.os.Looper
import android.text.TextUtils
import android.view.Gravity
import android.view.View
import android.widget.Button
import android.widget.FrameLayout
import android.widget.ImageView
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import androidx.core.content.ContextCompat

// The loot window (docs/LOOT.md): what lies round the pile you opened, a row for each thing. Tap a row
// to take it, or take everything. It's small and to one side, so the world stays in view, and it closes
// by itself once it's empty, you walk off or a fight starts (the engine stops answering with rows).
class LootWindow(
    context: Context,
    private val rows: () -> Array<String>,              // "kind|key|count|name" (Simulation::lootRows)
    private val gearRanks: () -> IntArray,              // each piece of gear's rank, by its key
    private val take: (kind: Int, key: Int) -> Unit,    // kind -1: all of it
    private val closed: () -> Unit,
    private val itemIcon: (String) -> android.graphics.Bitmap?,
    private val sound: (String) -> Unit,
) {
    private val ctx = context
    private val dp = context.resources.displayMetrics.density
    private fun px(v: Int) = (v * dp).toInt()
    private val handler = Handler(Looper.getMainLooper())
    private val list = LinearLayout(context).apply { orientation = LinearLayout.VERTICAL }
    private var shown = ""

    val view = LinearLayout(context).apply {
        orientation = LinearLayout.VERTICAL
        setBackgroundResource(R.drawable.ui_panel_frame)
        setPadding(px(20), px(16), px(20), px(16))
        visibility = View.GONE
        isClickable = true      // a tap between the rows isn't the camera's
    }

    init {
        val head = LinearLayout(context).apply { gravity = Gravity.CENTER_VERTICAL }
        head.addView(TextView(context).apply {
            text = "Loot"
            textSize = 17f
            setTypeface(typeface, android.graphics.Typeface.BOLD)
            setTextColor(ContextCompat.getColor(ctx, R.color.rifts_gold_light))
        }, LinearLayout.LayoutParams(0, -2, 1f))
        head.addView(ImageView(context).apply {
            setImageResource(R.drawable.ui_close_button)
            contentDescription = "Close"
            setPadding(px(6), px(6), px(6), px(6))
            setOnClickListener { hide() }
        }, LinearLayout.LayoutParams(px(44), px(44)))
        view.addView(head, LinearLayout.LayoutParams(-1, -2))
        view.addView(ScrollView(context).apply { addView(list); isVerticalScrollBarEnabled = false },
            LinearLayout.LayoutParams(-1, 0, 1f))
        view.addView(Button(context).apply {
            text = "TAKE ALL"
            textSize = 13f
            setTextColor(ContextCompat.getColor(ctx, R.color.rifts_gold_light))
            setBackgroundResource(R.drawable.btn_fantasy)
            setOnClickListener { take(-1, 0); sound("coin"); refresh() }
        }, LinearLayout.LayoutParams(-1, px(46)).apply { topMargin = px(6) })
    }

    private val poll = object : Runnable {
        override fun run() {
            if (view.visibility != View.VISIBLE) return
            refresh()
            handler.postDelayed(this, 200)
        }
    }

    fun isOpen() = view.visibility == View.VISIBLE

    fun show() {
        shown = ""
        view.visibility = View.VISIBLE
        refresh()
        if (!isOpen()) return
        view.alpha = 0f
        view.translationX = 24f * dp
        view.animate().alpha(1f).translationX(0f).setDuration(160).start()
        handler.removeCallbacks(poll)
        handler.postDelayed(poll, 200)
    }

    fun hide() {
        if (!isOpen()) return
        handler.removeCallbacks(poll)
        view.animate().cancel()
        view.visibility = View.GONE
        closed()
    }

    private fun refresh() {
        val now = rows()
        if (now.isEmpty()) { hide(); return }
        val key = now.joinToString("\n")
        if (key == shown) return
        shown = key
        list.removeAllViews()
        val ranks = gearRanks()
        for (r in now) {
            val f = r.split("|", limit = 4)
            if (f.size < 4) continue
            val kind = f[0].toIntOrNull() ?: continue
            val id = f[1].toIntOrNull() ?: continue
            list.addView(row(kind, id, f[2].toIntOrNull() ?: 1, f[3], if (kind == 3) ranks.getOrNull(id) ?: -1 else -1), LinearLayout.LayoutParams(-1, px(50)).apply { bottomMargin = px(5) })
        }
    }

    private fun row(kind: Int, key: Int, count: Int, name: String, rank: Int): View {
        val row = LinearLayout(ctx).apply {
            gravity = Gravity.CENTER_VERTICAL
            setBackgroundResource(R.drawable.ui_box)
            setPadding(px(8), px(3), px(12), px(3))
            contentDescription = "Take $name" + if (count > 1) ", $count" else ""
            setOnClickListener { take(kind, key); sound("coin"); refresh() }
        }
        val slot = FrameLayout(ctx).apply { setBackgroundResource(R.drawable.ui_slot_small) }
        slot.addView(ImageView(ctx).apply {
            when (kind) {
                0 -> setImageResource(R.drawable.loot_gold)
                1 -> {
                    setImageResource(R.drawable.icon_stone)
                    // A rarer stone burns its own colour.
                    intArrayOf(0, 0xFF7FE08A.toInt(), 0xFFB48CFF.toInt(), 0xFFFFC24D.toInt()).getOrNull(key)?.takeIf { it != 0 }
                        ?.let { setColorFilter(it, android.graphics.PorterDuff.Mode.MULTIPLY) }
                }
                2 -> setImageResource(R.drawable.icon_component)
                else -> itemIcon(name)?.let { setImageBitmap(it) } ?: setImageResource(R.drawable.act_search)
            }
        }, FrameLayout.LayoutParams(-1, -1).apply { setMargins(px(4), px(4), px(4), px(4)) })
        row.addView(slot, LinearLayout.LayoutParams(px(42), px(42)))
        row.addView(TextView(ctx).apply {
            text = name
            textSize = 13f
            maxLines = 1
            ellipsize = TextUtils.TruncateAt.END
            setTextColor(if (rank >= 0) InventoryScreen.rankColours[rank.coerceIn(0, 6)] else ContextCompat.getColor(ctx, R.color.rifts_text))
        }, LinearLayout.LayoutParams(0, -2, 1f).apply { leftMargin = px(10) })
        if (count > 1) row.addView(TextView(ctx).apply {
            text = "$count"
            textSize = 14f
            setTypeface(typeface, android.graphics.Typeface.BOLD)
            setTextColor(ContextCompat.getColor(ctx, R.color.rifts_gold_light))
        })
        return row
    }
}
