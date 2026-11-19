package com.example.rifts

import android.content.Context
import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.Path
import android.graphics.RectF
import android.util.AttributeSet
import android.view.GestureDetector
import android.view.MotionEvent
import android.view.ScaleGestureDetector
import android.view.View
import kotlin.math.cos
import kotlin.math.hypot
import kotlin.math.max
import kotlin.math.min
import kotlin.math.sin

/**
 * Every skill tree on one interactive web: each chain (a tree's branch, or a
 * weapon or utility skill) is a straight spoke from the central emblem, every
 * spoke the same angle from the next. Categories (the four elements, weapons,
 * utility) sit side by side, marked by a coloured arc and a label; tier rings
 * are spun across the spokes like a spider's web. Drag to pan, pinch (or double-tap) to zoom, tap a node to
 * select it. Node icons come from assets/icons/skills/<slug>.png, falling
 * back to the skill's initials.
 */
class SkillWebView @JvmOverloads constructor(context: Context, attrs: AttributeSet? = null) : View(context, attrs) {

    data class Node(
        val tree: String, val category: String, val name: String,
        var level: Int, val cap: Int, val branch: Int, val tier: Int,
        var xp: Int, var unlocked: Boolean, val tierName: String, val isSpell: Boolean,
    ) {
        var x = 0f
        var y = 0f
        var slot = -1 // HUD spell slot it's equipped in, -1 = none
        val mastered get() = level >= cap
    }

    /** A category of chains (one chain = one tree branch / singular tree). */
    data class Category(val name: String, val color: Int, val chains: List<List<Node>>)

    var onNodeSelected: ((Node?) -> Unit)? = null
    var selected: Node? = null
        private set

    private var categories: List<Category> = emptyList()
    // Each category's angular span (from, to, in radians) for its arc and label.
    private val spans = mutableListOf<Triple<Category, Float, Float>>()
    private val density = resources.displayMetrics.density
    private fun d(v: Float) = v * density

    // Web layout, in web units (dp-like; scaled by `scale` on screen).
    private val ringBase = 330f
    private val ringStep = 120f
    private val hubRadius = 200f         // the categories' arcs and labels
    private val emblemRadius = 70f
    private val nodeRadius = 30f

    private var scale = 0.45f
    private var panX = 0f
    private var panY = 0f
    private var fitted = false

    private val icons = HashMap<String, Bitmap?>()
    private val socket: Bitmap? = BitmapFactory.decodeResource(resources, R.drawable.ui_socket_ring)

    private val webPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply { style = Paint.Style.STROKE }
    private val fill = Paint(Paint.ANTI_ALIAS_FLAG)
    private val text = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        textAlign = Paint.Align.CENTER
        typeface = resources.getFont(R.font.cinzel)
    }
    private val bmpPaint = Paint(Paint.ANTI_ALIAS_FLAG or Paint.FILTER_BITMAP_FLAG)

    fun setData(cats: List<Category>) {
        val keepSelected = selected?.name
        categories = cats
        layoutWeb()
        selected = cats.flatMap { it.chains.flatten() }.firstOrNull { it.name == keepSelected }
        invalidate()
    }

    private fun layoutWeb() {
        spans.clear()
        // One equal slice of the circle per chain, categories side by side.
        val total = max(1, categories.sumOf { it.chains.size })
        val step = (2 * Math.PI / total).toFloat()
        var at = -Math.PI.toFloat() / 2f - step * (categories.firstOrNull()?.chains?.size ?: 1) / 2f + step / 2f
        for (cat in categories) {
            val from = at - step / 2f
            for (chain in cat.chains) {
                for (n in chain) {
                    val r = ringBase + n.tier * ringStep
                    n.x = cos(at) * r
                    n.y = sin(at) * r
                }
                at += step
            }
            spans.add(Triple(cat, from, at - step / 2f))
        }
    }

    private fun toScreenX(x: Float) = width / 2f + panX + x * d(scale)
    private fun toScreenY(y: Float) = height / 2f + panY + y * d(scale)

    override fun onSizeChanged(w: Int, h: Int, oldw: Int, oldh: Int) {
        if (!fitted && w > 0 && h > 0) {
            // Start with the whole web in view, centred in the space under the screen's header bar.
            val header = 70f * density
            val outer = ringBase + 5 * ringStep + nodeRadius * 2
            scale = min(w.toFloat(), h - header) / (2f * outer * density)
            panY = header / 2f
            fitted = true
        }
    }

    override fun onDraw(canvas: Canvas) {
        val s = d(scale)
        // Tier rings - the web's spiral threads.
        webPaint.strokeWidth = max(1f, 1.2f * s)
        webPaint.color = Color.argb(70, 227, 184, 92)
        val cx = toScreenX(0f)
        val cy = toScreenY(0f)
        for (t in 0..5) canvas.drawCircle(cx, cy, (ringBase + t * ringStep) * s, webPaint)
        canvas.drawCircle(cx, cy, hubRadius * s, webPaint)

        // Category arcs, just inside the first ring, with a short gap at each end.
        val arcR = hubRadius * s
        for ((cat, from, to) in spans) {
            webPaint.color = withAlpha(cat.color, 170)
            webPaint.strokeWidth = max(2f, 5f * s)
            val gap = 0.035f
            canvas.drawArc(RectF(cx - arcR, cy - arcR, cx + arcR, cy + arcR),
                Math.toDegrees((from + gap).toDouble()).toFloat(), Math.toDegrees((to - from - 2 * gap).toDouble()).toFloat(), false, webPaint)
        }

        // Spokes: every chain straight out from the emblem through its nodes.
        for (cat in categories) for (chain in cat.chains) {
            val sorted = chain.sortedBy { it.tier }
            val first = sorted.firstOrNull() ?: continue
            val len = max(1f, hypot(first.x, first.y))
            lit(webPaint, cat.color, first.unlocked, s)
            canvas.drawLine(toScreenX(first.x / len * emblemRadius), toScreenY(first.y / len * emblemRadius),
                toScreenX(first.x), toScreenY(first.y), webPaint)
            for (i in 1 until sorted.size) {
                lit(webPaint, cat.color, sorted[i].unlocked, s)
                canvas.drawLine(toScreenX(sorted[i - 1].x), toScreenY(sorted[i - 1].y),
                    toScreenX(sorted[i].x), toScreenY(sorted[i].y), webPaint)
            }
        }

        // Centre emblem.
        fill.color = Color.parseColor("#1B1B24")
        canvas.drawCircle(cx, cy, emblemRadius * s, fill)
        // The socket ring's centre is solid, so it goes under the icon.
        drawSocket(canvas, cx, cy, emblemRadius * s)
        val emblem = iconFile("center_emblem")
        if (emblem != null) drawIconDisc(canvas, emblem, cx, cy, 54f * s)
        else {
            text.color = Color.parseColor("#E3B85C")
            text.textSize = 26f * s
            canvas.drawText("RIFTS", cx, cy + 9f * s, text)
        }

        // Category labels, on a dark plate over the middle of each arc.
        for ((cat, from, to) in spans) {
            val mid = (from + to) / 2f
            val lx = toScreenX(cos(mid) * (hubRadius + 46f))
            val ly = toScreenY(sin(mid) * (hubRadius + 46f))
            text.textSize = max(8f * density, 17f * s)
            val label = cat.name.uppercase()
            val w = text.measureText(label) / 2f + 8f * s
            val icon = iconFile("element_" + cat.name.lowercase())
            val iconR = if (icon != null) 11f * s else 0f
            fill.color = Color.argb(200, 16, 15, 20)
            canvas.drawRoundRect(RectF(lx - w - iconR * 2, ly - 14f * s, lx + w, ly + 10f * s), 8f * s, 8f * s, fill)
            if (icon != null) {
                fill.color = withAlpha(cat.color, 230)
                canvas.drawCircle(lx - w - iconR + 4f * s, ly - 2f * s, iconR, fill)
                drawIconDisc(canvas, icon, lx - w - iconR + 4f * s, ly - 2f * s, iconR * 0.92f)
            }
            text.color = withAlpha(cat.color, 255)
            canvas.drawText(label, lx, ly + 4f * s, text)
        }

        // Nodes.
        for (cat in categories) for (chain in cat.chains) for (n in chain) drawNode(canvas, n, cat.color, s)
    }

    private fun lit(p: Paint, color: Int, unlocked: Boolean, s: Float) {
        // Locked spokes stay plainly visible (grey), so every node reads as joined to the centre.
        p.color = if (unlocked) withAlpha(color, 230) else Color.argb(150, 130, 128, 140)
        p.strokeWidth = max(1.5f, (if (unlocked) 3.5f else 2.2f) * s)
    }

    private fun drawNode(canvas: Canvas, n: Node, color: Int, s: Float) {
        val x = toScreenX(n.x)
        val y = toScreenY(n.y)
        val r = nodeRadius * s
        if (x < -r * 2 || y < -r * 2 || x > width + r * 2 || y > height + r * 2) return
        if (n === selected) {
            fill.color = withAlpha(color, 110)
            canvas.drawCircle(x, y, r * 1.45f, fill)
        }
        drawSocket(canvas, x, y, r, if (n.unlocked) 255 else 120)
        val icon = iconFor(n.name)
        bmpPaint.alpha = if (n.unlocked) 255 else 90
        if (icon != null) {
            drawIconDisc(canvas, icon, x, y, r * 0.74f)
            bmpPaint.alpha = 255
        } else {
            fill.color = withAlpha(color, if (n.unlocked) 200 else 60)
            canvas.drawCircle(x, y, r * 0.62f, fill)
            text.color = if (n.unlocked) Color.WHITE else Color.argb(140, 255, 255, 255)
            text.textSize = 18f * s
            canvas.drawText(initials(n.name), x, y + 6f * s, text)
        }
        if (n.mastered) {
            webPaint.color = Color.parseColor("#F4DDA0")
            webPaint.strokeWidth = max(1.5f, 3f * s)
            canvas.drawCircle(x, y, r * 1.08f, webPaint)
        }
        // Level under the node once it's readable.
        if (s > 0.55f * density) {
            text.color = if (n.unlocked) Color.parseColor("#EDE6D6") else Color.parseColor("#80B0AAA0")
            text.textSize = 12f * s
            canvas.drawText("${n.level}/${n.cap}", x, y + r + 14f * s, text)
        }
        if (n.slot >= 0) {
            val bx = x + r * 0.72f
            val by = y - r * 0.72f
            fill.color = Color.parseColor("#E3B85C")
            canvas.drawCircle(bx, by, 11f * s, fill)
            text.color = Color.parseColor("#1B1B24")
            text.textSize = 12f * s
            canvas.drawText("${n.slot + 1}", bx, by + 4.5f * s, text)
        }
    }

    private fun drawIconDisc(canvas: Canvas, icon: Bitmap, x: Float, y: Float, r: Float) {
        canvas.save()
        canvas.clipPath(Path().apply { addCircle(x, y, r, Path.Direction.CW) })
        canvas.drawBitmap(icon, null, RectF(x - r, y - r, x + r, y + r), bmpPaint)
        canvas.restore()
    }

    private fun drawSocket(canvas: Canvas, x: Float, y: Float, r: Float, alpha: Int = 255) {
        val b = socket ?: return
        bmpPaint.alpha = alpha
        canvas.drawBitmap(b, null, RectF(x - r, y - r, x + r, y + r), bmpPaint)
        bmpPaint.alpha = 255
    }

    private fun initials(name: String) =
        name.split(" ", "-").filter { it.isNotEmpty() && it[0].isUpperCase() }.take(2).joinToString("") { it.take(1) }

    // The Legendary ranks have no pictures of their own yet: the Grand Master's stands in.
    private fun iconFor(name: String): Bitmap? = iconFile(slug(name))
        ?: if (name.startsWith("Legendary ")) iconFile(slug("Grand Master " + name.removePrefix("Legendary "))) else null

    private fun iconFile(file: String): Bitmap? = icons.getOrPut(file) {
        try {
            context.assets.open("icons/skills/$file.png").use { BitmapFactory.decodeStream(it) }
        } catch (e: Exception) {
            null
        }
    }

    private fun withAlpha(c: Int, a: Int) = Color.argb(a, Color.red(c), Color.green(c), Color.blue(c))

    // --- Gestures ---

    private val scaler = ScaleGestureDetector(context, object : ScaleGestureDetector.SimpleOnScaleGestureListener() {
        override fun onScale(det: ScaleGestureDetector): Boolean {
            zoomAround(det.focusX, det.focusY, det.scaleFactor)
            return true
        }
    })

    private val gestures = GestureDetector(context, object : GestureDetector.SimpleOnGestureListener() {
        override fun onDown(e: MotionEvent) = true
        override fun onScroll(e1: MotionEvent?, e2: MotionEvent, dx: Float, dy: Float): Boolean {
            panX -= dx
            panY -= dy
            clampPan()
            invalidate()
            return true
        }
        override fun onSingleTapUp(e: MotionEvent): Boolean {
            select(nodeAt(e.x, e.y))
            return true
        }
        override fun onDoubleTap(e: MotionEvent): Boolean {
            zoomAround(e.x, e.y, if (scale < 1.2f) 1.8f else 0.5f)
            return true
        }
    })

    private fun zoomAround(fx: Float, fy: Float, factor: Float) {
        val newScale = (scale * factor).coerceIn(0.25f, 2.5f)
        val f = newScale / scale
        // Keep the web point under the fingers fixed.
        panX = (fx - width / 2f) - (fx - width / 2f - panX) * f
        panY = (fy - height / 2f) - (fy - height / 2f - panY) * f
        scale = newScale
        clampPan()
        invalidate()
    }

    private fun clampPan() {
        val limit = (ringBase + 4 * ringStep) * d(scale)
        panX = panX.coerceIn(-limit, limit)
        panY = panY.coerceIn(-limit, limit)
    }

    private fun nodeAt(sx: Float, sy: Float): Node? {
        val s = d(scale)
        var best: Node? = null
        var bestD = nodeRadius * s * 1.3f
        for (cat in categories) for (chain in cat.chains) for (n in chain) {
            val dist = hypot(toScreenX(n.x) - sx, toScreenY(n.y) - sy)
            if (dist < bestD) { bestD = dist; best = n }
        }
        return best
    }

    fun select(n: Node?) {
        selected = n
        onNodeSelected?.invoke(n)
        invalidate()
    }

    /** Pans so a node sits in the upper part of the view (above the detail card). */
    fun focus(n: Node) {
        panX = -n.x * d(scale)
        panY = -n.y * d(scale) - height * 0.18f
        clampPan()
        invalidate()
    }

    override fun onTouchEvent(event: MotionEvent): Boolean {
        scaler.onTouchEvent(event)
        if (!scaler.isInProgress) gestures.onTouchEvent(event)
        return true
    }

    companion object {
        fun slug(name: String) = name.lowercase().replace(Regex("[^a-z0-9]+"), "_").trim('_')
    }
}
