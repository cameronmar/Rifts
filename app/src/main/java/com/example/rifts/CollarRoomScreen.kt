package com.example.rifts

import android.content.Context
import android.graphics.BitmapShader
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.Shader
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

// The Collar Room: a room of the settlement's Hall (Cameron, 1 Dec 2026), entered from
// the Hall's building screen (ENTER · THE COLLAR ROOM). One long timber wall of pegs,
// 5 for each Hall level. On each peg hangs the collar of an enemy who took yours
// (the COLLAR verdict, FateSystem.h), with their name on a brass plate beneath it.
// Every name on a peg is +1% XP (TownSystem.h, collarXpMult); names past the pegs
// still hang, but add nothing until the Hall grows.
//
// Native side: Renderer::getCollarRoom: "S|names|pegs|bonus %|hall level|max bonus %",
// then "N|name" for each name, oldest first. The wall, pegs, collars and plates are pictures
// (tools/ui/kit_sheets.py: wall_timber, collar_peg, collar_on_peg, ui_brass_plate).
class CollarRoomScreen(
    context: Context,
    private val rows: () -> Array<String>?,
    private val close: () -> Unit
) {
    private val ctx = context
    private val dp = context.resources.displayMetrics.density
    private val wall = Wall(context)
    private val header = text("", 12f, R.color.rifts_text)
    private val footer = text("", 12f, R.color.rifts_gold_light).apply { gravity = Gravity.CENTER }

    val view = FrameLayout(context).apply {
        setBackgroundColor(Color.BLACK)
        isClickable = true
        visibility = View.GONE
        val page = LinearLayout(context).apply { orientation = LinearLayout.VERTICAL; setPadding(px(30), px(6), px(30), px(8)) }
        val top = LinearLayout(context).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            setBackgroundResource(R.drawable.tab_active)
            setPadding(px(20), px(4), px(8), px(4))
        }
        top.addView(text("THE COLLAR ROOM", 16f, R.color.rifts_gold).apply { typeface = cinzel() })
        top.addView(header, LinearLayout.LayoutParams(0, -2, 1f).apply { leftMargin = px(16) })
        top.addView(Button(context).apply {
            text = "BACK"; isAllCaps = false; textSize = 13f; typeface = cinzel()
            setTextColor(ContextCompat.getColor(context, R.color.rifts_gold_light))
            setBackgroundResource(R.drawable.btn_fantasy)
            setOnClickListener { hide(); close() }
        }, LinearLayout.LayoutParams(px(92), px(38)))
        page.addView(top)
        page.addView(ScrollView(context).apply { isFillViewport = true; addView(wall) },
            LinearLayout.LayoutParams(-1, 0, 1f).apply { topMargin = px(8); bottomMargin = px(6) })
        page.addView(footer, LinearLayout.LayoutParams(-1, -2))
        addView(page, FrameLayout.LayoutParams(-1, -1))
    }

    fun isOpen() = view.visibility == View.VISIBLE
    fun hide() { view.visibility = View.GONE }

    fun show() {
        val r = (rows() ?: emptyArray()).map { it.split("|") }
        val s = r.firstOrNull { it[0] == "S" }
        val names = r.filter { it[0] == "N" && it.size >= 2 }.map { it[1] }
        val pegs = s?.getOrNull(2)?.toIntOrNull() ?: 0
        val pct = s?.getOrNull(3) ?: "0"
        val hall = s?.getOrNull(4) ?: "0"
        val max = s?.getOrNull(5) ?: "0"
        header.text = "${names.size} ${if (names.size == 1) "name" else "names"} on the wall  ·  +$pct% XP"
        footer.text = when {
            names.isEmpty() -> "The pegs are bare. Collar the enemies who come for you, and their names go up here: +1% XP each."
            names.size > pegs -> "Every peg is full: ${names.size - pegs} more wait for room. Raise the Hall past level $hall for more pegs."
            else -> "+1% XP for each name, up to $max% while the Hall is level $hall. Each Hall level adds 5 pegs."
        }
        wall.set(names, pegs)
        view.visibility = View.VISIBLE
        view.bringToFront()
    }

    // The wall: dark timber planks, a row of pegs, a collar and a brass plate on each one taken.
    private class Wall(context: Context) : View(context) {
        private val d = context.resources.displayMetrics.density
        private var names = listOf<String>()
        private var pegs = 0
        // The planks: one picture tiled down and across, about 260 dp a tile.
        private val planks = Paint(Paint.FILTER_BITMAP_FLAG).apply {
            shader = BitmapShader(UiKit.sprite(context, R.drawable.wall_timber), Shader.TileMode.REPEAT, Shader.TileMode.REPEAT).apply {
                val k = 260 * d / 512f
                setLocalMatrix(android.graphics.Matrix().apply { setScale(k, k) })
            }
        }
        private val faded = Paint(Paint.FILTER_BITMAP_FLAG).apply { alpha = 110 }
        private val label = Paint(Paint.ANTI_ALIAS_FLAG).apply {
            color = Color.rgb(48, 30, 10); textAlign = Paint.Align.CENTER
            typeface = ResourcesCompat.getFont(context, R.font.cinzel) ?: Typeface.DEFAULT_BOLD
        }
        private val ghost = Paint(Paint.ANTI_ALIAS_FLAG).apply {
            color = Color.argb(120, 200, 180, 140); textAlign = Paint.Align.CENTER; textSize = 11f * context.resources.displayMetrics.density
            setShadowLayer(2f, 0f, 1f, Color.BLACK)
        }

        fun set(names: List<String>, pegs: Int) {
            this.names = names; this.pegs = pegs
            requestLayout(); invalidate()
        }

        private fun cols(w: Int) = maxOf(3, (w / (118 * d)).toInt())
        private fun cellH() = 150 * d

        override fun onMeasure(widthSpec: Int, heightSpec: Int) {
            val w = MeasureSpec.getSize(widthSpec)
            val slots = maxOf(names.size, pegs, 5)
            val rowsN = (slots + cols(w) - 1) / cols(w)
            val h = maxOf((rowsN * cellH() + 20 * d).toInt(), MeasureSpec.getSize(heightSpec))
            setMeasuredDimension(w, h)
        }

        override fun onDraw(c: Canvas) {
            val w = width.toFloat(); val h = height.toFloat()
            c.drawRect(0f, 0f, w, h, planks)
            // The pegs, and what hangs on them. Names past the pegs hang on nails between (dimmed).
            val n = cols(width)
            val cw = w / n
            val slots = maxOf(names.size, pegs)
            for (k in 0 until maxOf(slots, 1)) {
                val cx = cw * (k % n + 0.5f)
                val top = 14 * d + (k / n) * cellH()
                val onPeg = k < pegs
                val name = names.getOrNull(k)
                if (name == null) {
                    // A bare peg (a nail past the pegs holds nothing, so isn't drawn).
                    if (onPeg) UiKit.drawSprite(c, context, R.drawable.collar_peg, cx, top + 12 * d, 26 * d)
                    if (onPeg && k == names.size) c.drawText("an empty peg", cx, top + 62 * d, ghost)
                    continue
                }
                // The collar on its peg (on a nail, dimmed, past the pegs).
                if (!onPeg) UiKit.drawSprite(c, context, R.drawable.ui_stud_steel, cx, top + 6 * d, 7 * d)
                UiKit.drawSprite(c, context, R.drawable.collar_on_peg, cx, top + 36 * d, 76 * d, 0f, if (onPeg) null else faded)
                // The brass plate with the name.
                val plateTop = top + 82 * d
                UiKit.drawBox(c, context, R.drawable.ui_brass_plate, cx - cw * 0.44f, plateTop, cx + cw * 0.44f, plateTop + 28 * d, if (onPeg) 255 else 110)
                label.alpha = if (onPeg) 255 else 110
                label.textSize = 12 * d
                val room = cw * 0.88f - 22 * d
                while (label.measureText(name) > room && label.textSize > 7 * d) label.textSize -= 0.5f * d
                c.drawText(name, cx, plateTop + 14 * d + label.textSize * 0.35f, label)
            }
        }
    }

    private fun text(s: String, size: Float, color: Int) = TextView(ctx).apply {
        text = s; textSize = size; setTextColor(ContextCompat.getColor(ctx, color))
    }
    private fun cinzel() = ResourcesCompat.getFont(ctx, R.font.cinzel) ?: Typeface.DEFAULT_BOLD
    private fun px(v: Int) = (v * dp).toInt()
}
