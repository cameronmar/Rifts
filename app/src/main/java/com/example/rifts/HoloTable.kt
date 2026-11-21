package com.example.rifts

import android.content.Context
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.Typeface
import android.graphics.drawable.GradientDrawable
import android.view.Gravity
import android.view.View
import android.view.animation.DecelerateInterpolator
import android.view.animation.OvershootInterpolator
import android.widget.FrameLayout
import android.widget.ImageView
import android.widget.LinearLayout
import android.widget.TextView
import androidx.core.content.res.ResourcesCompat
import kotlin.math.cos
import kotlin.math.sin

// The HQ's command table (fortress_hq_ui.xml): the holo projector in the
// middle of the art (hq_table.jpg, 1376x768) with its stations floating round
// the rim, nearer ones bigger, each joined to the core by a line of light with
// pulses running out along it. Tapping a station lights it and projects its
// icon large in the beam; the caller shows the station's panel. The stations
// are data (Station), so the menu can change without new art.
//
// Along the bottom, the dock: the player's own screens (character, pack,
// skills...) as a row of holo plates, opened at a tap. With it the table is
// the game's one menu (Cameron, 21 Nov 2026: the lion head opens it straight).
class HoloTable(context: Context, private val onPick: (String) -> Unit) : FrameLayout(context) {
    class Station(val id: String, val title: String, val icon: Int)
    class DockItem(val id: String, val title: String, val icon: Int, val shown: () -> Boolean = { true }, val run: () -> Unit)

    companion object {
        const val ART_W = 1376f
        const val ART_H = 768f
        // The projector's core and the ring the stations stand on, in art pixels.
        private const val CORE_X = 686f
        private const val CORE_Y = 378f
        private const val RING_X = 470f
        private const val RING_Y = 205f
        private const val RING_CY = 430f
        // With the dock along the bottom the ring sits higher and flatter.
        private const val DOCK_RING_Y = 172f
        private const val DOCK_RING_CY = 392f
        const val DOCK_H_DP = 58f
    }

    private val dp = context.resources.displayMetrics.density
    private var stations = listOf<Station>()
    private val cards = HashMap<String, LinearLayout>()
    private val spots = HashMap<String, FloatArray>()   // view x, y of each card's foot, and its depth scale
    private var selected = ""
    private var artScale = 1f
    private var artX = 0f
    private var artY = 0f
    private var areaW = 0f   // the width the stations must stay inside (0: no limit)
    private var clock = 0f

    private var dockItems = listOf<DockItem>()
    private val dock = LinearLayout(context).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER }
    private val beam = ImageView(context).apply { alpha = 0f; scaleType = ImageView.ScaleType.FIT_CENTER }
    private val line = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = Color.rgb(90, 200, 255); strokeWidth = 1.6f * dp }
    private val lineGlow = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = Color.argb(60, 60, 170, 255); strokeWidth = 6f * dp }
    private val pulse = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = Color.rgb(200, 240, 255) }
    private val ticker = object : Runnable {
        override fun run() {
            if (!isShown) return
            clock += 1f / 30f
            for ((i, s) in stations.withIndex()) {
                val c = cards[s.id] ?: continue
                c.translationY = sin(clock * 1.6f + i * 0.9f) * 3f * dp
                // A hologram's flicker: now and then a station dims for a frame.
                val flick = if (((clock * 30).toInt() + i * 37) % 97 == 0) 0.55f else 1f
                c.alpha = (if (s.id == selected) 1f else 0.86f) * flick
            }
            if (beam.alpha > 0f) beam.translationY = sin(clock * 2.2f) * 4f * dp
            invalidate()
            postDelayed(this, 33)
        }
    }

    init {
        setWillNotDraw(false)
        addView(beam, LayoutParams(1, 1))
        addView(dock, LayoutParams(-1, (DOCK_H_DP * dp).toInt(), Gravity.BOTTOM).apply {
            leftMargin = (10 * dp).toInt(); rightMargin = (10 * dp).toInt(); bottomMargin = (6 * dp).toInt()
        })
    }

    fun setDock(items: List<DockItem>) {
        dockItems = items
        dock.removeAllViews()
        for (d in items) {
            val cell = LinearLayout(context).apply {
                orientation = LinearLayout.VERTICAL
                gravity = Gravity.CENTER
                isClickable = true
                contentDescription = d.title
                tag = d.id
                background = plate(false)
                setPadding(0, (3 * dp).toInt(), 0, (2 * dp).toInt())
                setOnClickListener {
                    background = plate(true)
                    animate().scaleX(0.92f).scaleY(0.92f).setDuration(70).withEndAction {
                        animate().scaleX(1f).scaleY(1f).setDuration(90).start()
                        background = plate(false)
                        d.run()
                    }.start()
                }
                addView(ImageView(context).apply { setImageResource(d.icon); scaleType = ImageView.ScaleType.FIT_CENTER },
                    LinearLayout.LayoutParams(-1, 0, 1f))
                addView(TextView(context).apply {
                    text = d.title.uppercase(); textSize = 8f; gravity = Gravity.CENTER
                    setTextColor(Color.rgb(226, 236, 244)); letterSpacing = 0.06f
                    typeface = ResourcesCompat.getFont(context, R.font.cinzel) ?: Typeface.DEFAULT_BOLD
                    maxLines = 1
                }, LinearLayout.LayoutParams(-1, -2))
            }
            dock.addView(cell, LinearLayout.LayoutParams(0, -1, 1f).apply {
                leftMargin = (3 * dp).toInt(); rightMargin = (3 * dp).toInt()
            })
        }
        refreshDock()
        place()
    }

    // Shows or hides the dock's entries that come and go (the portal).
    fun refreshDock() {
        for (i in 0 until dock.childCount) {
            val v = dock.getChildAt(i)
            val d = dockItems.firstOrNull { it.id == v.tag } ?: continue
            v.visibility = if (d.shown()) View.VISIBLE else View.GONE
        }
    }

    fun setStations(list: List<Station>) {
        stations = list
        for (c in cards.values) removeView(c)
        cards.clear()
        for (s in list) {
            val card = LinearLayout(context).apply {
                orientation = LinearLayout.VERTICAL
                gravity = Gravity.CENTER_HORIZONTAL
                isClickable = true
                contentDescription = s.title
                setOnClickListener { pick(s.id) }
                addView(ImageView(context).apply { setImageResource(s.icon); scaleType = ImageView.ScaleType.FIT_CENTER },
                    LinearLayout.LayoutParams(-1, 0, 1f))
                addView(TextView(context).apply {
                    text = s.title.uppercase(); textSize = 9f; gravity = Gravity.CENTER
                    setTextColor(Color.rgb(226, 236, 244)); letterSpacing = 0.08f
                    typeface = ResourcesCompat.getFont(context, R.font.cinzel) ?: Typeface.DEFAULT_BOLD
                    setPadding((6 * dp).toInt(), (2 * dp).toInt(), (6 * dp).toInt(), (2 * dp).toInt())
                    background = plate(false)
                    maxLines = 1
                }, LinearLayout.LayoutParams(-2, -2).apply { topMargin = (-4 * dp).toInt() })
            }
            cards[s.id] = card
            addView(card, LayoutParams(1, 1))
        }
        place()
    }

    // Where the art is drawn in this view (the backdrop's matrix): scale and offset.
    fun setArt(scale: Float, x: Float, y: Float, visibleW: Float = 0f) {
        artScale = scale; artX = x; artY = y; areaW = visibleW
        place()
    }

    fun select(id: String) {
        selected = id
        for ((sid, c) in cards) {
            val on = sid == id
            (c.getChildAt(1) as TextView).background = plate(on)
            val k = spots[sid]?.get(2) ?: 1f
            c.animate().scaleX(if (on) k * 1.12f else k).scaleY(if (on) k * 1.12f else k).setDuration(180).start()
        }
        val s = stations.firstOrNull { it.id == id } ?: return
        beam.setImageResource(s.icon)
        beam.alpha = 0f; beam.scaleX = 0.3f; beam.scaleY = 0.05f
        beam.animate().alpha(0.92f).scaleX(1f).scaleY(1f).setDuration(320).setInterpolator(OvershootInterpolator(1.4f)).start()
    }

    private fun pick(id: String) {
        select(id)
        onPick(id)
    }

    private fun plate(on: Boolean) = GradientDrawable().apply {
        setColor(if (on) Color.argb(235, 18, 52, 78) else Color.argb(220, 8, 12, 18)); cornerRadius = 3 * dp
        setStroke((1.2f * dp).toInt(), if (on) Color.rgb(140, 225, 255) else Color.argb(200, 70, 150, 200))
    }

    private fun ax(x: Float) = artX + x * artScale
    private fun ay(y: Float) = artY + y * artScale

    // Stations round the ring, the first nearest (front and centre), none
    // straight behind the beam; nearer (lower) ones bigger.
    private fun place() {
        if (stations.isEmpty() || artScale <= 0f) return
        val n = stations.size
        // A narrow screen crops the room's sides: the ring draws in so the
        // side stations (their cards at full depth) stay on screen.
        val cardHalf = 176f * 1.12f / 2f
        var rx = RING_X
        if (areaW > 0f) {
            val room = minOf(ax(CORE_X), areaW - ax(CORE_X)) / artScale - cardHalf - 6f
            rx = rx.coerceAtMost(room.coerceAtLeast(RING_X * 0.6f))
        }
        for ((i, s) in stations.withIndex()) {
            val a = (Math.PI / 2 + i * 2 * Math.PI / n).toFloat()
            val depth = 0.82f + 0.3f * (sin(a) + 1f) / 2f
            val x = ax(CORE_X + rx * cos(a))
            val ringY = if (dockItems.isEmpty()) RING_Y else DOCK_RING_Y
            val ringCy = if (dockItems.isEmpty()) RING_CY else DOCK_RING_CY
            val y = ay(ringCy + ringY * sin(a))
            val w = 176f * artScale * depth
            val h = 150f * artScale * depth
            val c = cards[s.id] ?: continue
            val lp = c.layoutParams as LayoutParams
            lp.width = w.toInt(); lp.height = h.toInt()
            lp.leftMargin = (x - w / 2).toInt(); lp.topMargin = (y - h).toInt()
            c.layoutParams = lp
            c.pivotX = w / 2; c.pivotY = h
            spots[s.id] = floatArrayOf(x, y - h * 0.45f, 1f)
            c.translationZ = depth
        }
        // The projected icon stands in the beam above the core.
        val bw = 210f * artScale
        val lp = beam.layoutParams as LayoutParams
        lp.width = bw.toInt(); lp.height = bw.toInt()
        lp.leftMargin = (ax(CORE_X) - bw / 2).toInt(); lp.topMargin = (ay(CORE_Y) - bw * 1.05f).toInt()
        beam.layoutParams = lp
        beam.pivotY = bw
    }

    override fun onDraw(canvas: Canvas) {
        super.onDraw(canvas)
        if (stations.isEmpty()) return
        val cx = ax(CORE_X); val cy = ay(CORE_Y)
        for ((i, s) in stations.withIndex()) {
            val p = spots[s.id] ?: continue
            val on = s.id == selected
            line.alpha = if (on) 255 else 150
            canvas.drawLine(cx, cy, p[0], p[1], lineGlow)
            canvas.drawLine(cx, cy, p[0], p[1], line)
            // Two pulses running out from the core.
            for (k in 0 until 2) {
                val t = ((clock * (if (on) 0.9f else 0.45f) + i * 0.13f + k * 0.5f) % 1f)
                pulse.alpha = (255 * (1f - t)).toInt()
                canvas.drawCircle(cx + (p[0] - cx) * t, cy + (p[1] - cy) * t, (if (on) 3.2f else 2.2f) * dp, pulse)
            }
        }
    }

    override fun onVisibilityChanged(changedView: View, visibility: Int) {
        super.onVisibilityChanged(changedView, visibility)
        removeCallbacks(ticker)
        if (isShown) {
            post(ticker)
            refreshDock()
            // The dock slides up out of the table's edge.
            dock.translationY = 30f * dp; dock.alpha = 0f
            dock.animate().translationY(0f).alpha(1f).setDuration(260).setInterpolator(DecelerateInterpolator()).start()
            // The stations rise out of the table.
            for ((i, s) in stations.withIndex()) {
                val c = cards[s.id] ?: continue
                c.scaleY = 0.05f
                val k = spots[s.id]?.get(2) ?: 1f
                c.animate().scaleY(if (s.id == selected) k * 1.12f else k).setStartDelay(50L * i).setDuration(300)
                    .setInterpolator(DecelerateInterpolator()).start()
            }
        }
    }
}
