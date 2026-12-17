package com.example.rifts

import android.content.Context
import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.Path
import android.graphics.RadialGradient
import android.graphics.RectF
import android.graphics.Shader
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
        var why = ""   // why it's locked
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
        // Tier rings - the web's spiral threads: fine gold wire, faint so the spokes lead.
        val cx = toScreenX(0f)
        val cy = toScreenY(0f)
        for (t in 0..5) UiKit.metalRing(canvas, cx, cy, (ringBase + t * ringStep) * s, max(1.5f, 1.6f * s), UiKit.Metal.GOLD, 80)
        UiKit.metalRing(canvas, cx, cy, hubRadius * s, max(1.5f, 1.6f * s), UiKit.Metal.GOLD, 110)

        // Category arcs, just inside the first ring, with a short gap at each end: a gold channel with the
        // category's colour laid in it like enamel.
        val arcR = hubRadius * s
        for ((cat, from, to) in spans) {
            val gap = 0.035f
            val arc = Path().apply {
                addArc(RectF(cx - arcR, cy - arcR, cx + arcR, cy + arcR),
                    Math.toDegrees((from + gap).toDouble()).toFloat(), Math.toDegrees((to - from - 2 * gap).toDouble()).toFloat())
            }
            val w = max(3f, 6f * s)
            UiKit.metalPath(canvas, arc, w)
            UiKit.enamel(canvas, arc, cat.color, w * 0.42f, 220)
        }

        // Spokes: every chain straight out from the emblem through its nodes.
        for (cat in categories) for (chain in cat.chains) {
            val sorted = chain.sortedBy { it.tier }
            val first = sorted.firstOrNull() ?: continue
            val len = max(1f, hypot(first.x, first.y))
            spoke(canvas, toScreenX(first.x / len * emblemRadius), toScreenY(first.y / len * emblemRadius),
                toScreenX(first.x), toScreenY(first.y), cat.color, first.unlocked, s)
            for (i in 1 until sorted.size)
                spoke(canvas, toScreenX(sorted[i - 1].x), toScreenY(sorted[i - 1].y),
                    toScreenX(sorted[i].x), toScreenY(sorted[i].y), cat.color, sorted[i].unlocked, s)
        }

        // Centre emblem. The socket ring's centre is solid, so it goes under the icon.
        drawSocket(canvas, cx, cy, emblemRadius * s)
        val emblem = iconFile("center_emblem")
        if (emblem != null) drawIconDisc(canvas, emblem, cx, cy, 54f * s)
        else {
            text.color = Color.parseColor("#E3B85C")
            text.textSize = 26f * s
            canvas.drawText("RIFTS", cx, cy + 9f * s, text)
        }

        // Category labels, on a small steel tab over the middle of each arc, the element's picture in a socket.
        for ((cat, from, to) in spans) {
            val mid = (from + to) / 2f
            val lx = toScreenX(cos(mid) * (hubRadius + 46f))
            val ly = toScreenY(sin(mid) * (hubRadius + 46f))
            text.textSize = max(8f * density, 17f * s)
            val label = cat.name.uppercase()
            val w = text.measureText(label) / 2f + 8f * s
            val icon = iconFile("element_" + cat.name.lowercase())
            val iconR = if (icon != null) 11f * s else 0f
            UiKit.drawBox(canvas, context, R.drawable.ui_tab_small, lx - w - iconR * 2 - 10f * s, ly - 17f * s, lx + w + 10f * s, ly + 13f * s)
            if (icon != null) {
                drawSocket(canvas, lx - w - iconR + 2f * s, ly - 2f * s, iconR * 1.25f)
                drawIconDisc(canvas, icon, lx - w - iconR + 2f * s, ly - 2f * s, iconR * 0.85f)
            }
            text.color = withAlpha(cat.color, 255)
            canvas.drawText(label, lx, ly + 4f * s, text)
        }

        // Nodes.
        for (cat in categories) for (chain in cat.chains) for (n in chain) drawNode(canvas, n, cat.color, s, cat.name.lowercase())
    }

    // A spoke: gold wire with the category's colour inlaid once it's open; locked, plain steel wire (still
    // plainly visible, so every node reads as joined to the centre).
    private fun spoke(c: Canvas, x0: Float, y0: Float, x1: Float, y1: Float, color: Int, unlocked: Boolean, s: Float) {
        val w = max(2.5f, (if (unlocked) 4.5f else 3f) * s)
        val p = Path().apply { moveTo(x0, y0); lineTo(x1, y1) }
        UiKit.metalPath(c, p, w, if (unlocked) UiKit.Metal.GOLD else UiKit.Metal.STEEL, if (unlocked) 255 else 200)
        if (unlocked) UiKit.enamel(c, p, color, w * 0.38f, 230)
    }

    private fun drawNode(canvas: Canvas, n: Node, color: Int, s: Float, element: String) {
        val x = toScreenX(n.x)
        val y = toScreenY(n.y)
        val r = nodeRadius * s
        if (x < -r * 2 || y < -r * 2 || x > width + r * 2 || y > height + r * 2) return
        if (n === selected) {
            // The chosen node: a light in its category's colour behind it (light, not a flat disc).
            fill.shader = RadialGradient(x, y, r * 1.6f, intArrayOf(withAlpha(color, 190), withAlpha(color, 90), withAlpha(color, 0)),
                floatArrayOf(0f, 0.55f, 1f), Shader.TileMode.CLAMP)
            canvas.drawCircle(x, y, r * 1.6f, fill)
            fill.shader = null
        }
        // A mastered node sits in the lit gold socket.
        drawSocket(canvas, x, y, r, if (n.unlocked) 255 else 120, n.mastered)
        // No picture of its own: its element's (or the dim engraved star), never letters.
        val icon = iconFor(n.name) ?: iconFile("element_$element")
        bmpPaint.alpha = if (n.unlocked) 255 else 90
        if (icon != null) drawIconDisc(canvas, icon, x, y, r * 0.74f)
        else UiKit.drawSprite(canvas, context, R.drawable.hud_slot_empty, x, y, r * 1.48f, 0f, bmpPaint)
        bmpPaint.alpha = 255
        // Level under the node once it's readable.
        if (s > 0.55f * density) {
            text.color = if (n.unlocked) Color.parseColor("#EDE6D6") else Color.parseColor("#80B0AAA0")
            text.textSize = 12f * s
            canvas.drawText("${n.level}/${n.cap}", x, y + r + 14f * s, text)
        }
        if (n.slot >= 0) {
            val bx = x + r * 0.72f
            val by = y - r * 0.72f
            // Which button it's on, struck into a gold stud: a light edge under the cut, the dark cut over it
            // (a spell slot 1-4; the two ultimate buttons U1, U2 on a steel stud).
            val ult = n.slot >= 4
            UiKit.drawSprite(canvas, context, if (ult) R.drawable.ui_stud_steel else R.drawable.ui_stud_gold, bx, by, (if (ult) 29f else 25f) * s)
            val label = if (ult) "U${n.slot - 3}" else "${n.slot + 1}"
            text.textSize = (if (ult) 9.5f else 12f) * s
            val base = by + text.textSize * 0.36f
            text.color = if (ult) Color.argb(170, 230, 236, 245) else Color.argb(170, 255, 240, 190)
            canvas.drawText(label, bx, base + 0.9f * s, text)
            text.color = Color.parseColor("#1B1B24")
            canvas.drawText(label, bx, base, text)
        }
    }

    private fun drawIconDisc(canvas: Canvas, icon: Bitmap, x: Float, y: Float, r: Float) {
        canvas.save()
        canvas.clipPath(Path().apply { addCircle(x, y, r, Path.Direction.CW) })
        canvas.drawBitmap(icon, null, RectF(x - r, y - r, x + r, y + r), bmpPaint)
        canvas.restore()
    }

    private fun drawSocket(canvas: Canvas, x: Float, y: Float, r: Float, alpha: Int = 255, lit: Boolean = false) {
        val b = (if (lit) UiKit.sprite(context, R.drawable.ui_badge_lit) else socket) ?: return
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
