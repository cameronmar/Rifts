package com.example.rifts

import android.animation.ValueAnimator
import android.content.Context
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.Path
import android.graphics.RadialGradient
import android.graphics.Shader
import android.util.AttributeSet
import android.view.GestureDetector
import android.view.MotionEvent
import android.view.ScaleGestureDetector
import android.view.View
import android.view.animation.OvershootInterpolator
import kotlin.math.atan2
import kotlin.math.ceil
import kotlin.math.cos
import kotlin.math.hypot
import kotlin.math.max
import kotlin.math.min
import kotlin.math.sign
import kotlin.math.sin

/**
 * The title tree (TitleTree.h): the skill screen's default view. Title circles, each with
 * the three placeholders that keep its title; a placeholder grows a new title circle
 * further out. Choosing is the activity's (onPlaceholder); this view draws, lays new
 * circles out without overlap (place), and plays the moment a title appears or ranks up.
 * Units are tree units (dp at scale 1); drag to pan, pinch to zoom, double-tap to fit.
 */
class TitleTreeView @JvmOverloads constructor(context: Context, attrs: AttributeSet? = null) : View(context, attrs) {

    data class Slot(val index: Int, val trackId: String, val label: String, val have: Int, val need: Int,
                    val next: String, val cat: Int, val branched: Boolean)
    data class Circle(val index: Int, val fam: String, val parent: Int, val pslot: Int, val x: Float, val y: Float,
                      val ang: Float, val name: String, val rankName: String, val cat: Int, val rank: Int,
                      val hasChild: Boolean, val slots: MutableList<Slot> = mutableListOf()) {
        val title get() = "$rankName $name"
    }

    /** (circle, slot): a placeholder was tapped. Circle -1: one of the first three (slot = category). */
    var onPlaceholder: ((Int, Int) -> Unit)? = null
    var onCircle: ((Int) -> Unit)? = null

    var circles: List<Circle> = emptyList()
        private set
    var active = -1
    var picked: Pair<Int, Int>? = null
        set(v) { field = v; invalidate() }

    companion object {
        const val CR = 36f         // a title circle
        const val SR = 62f         // its placeholders' distance
        const val PR = 19f         // a placeholder
        const val PAD = SR + 40f   // the room a circle and its placeholders need
        val CAT_ANGLE = floatArrayOf(-90f, 30f, 150f)   // magic up, weapons down right, utility down left
        val CAT_COLOR = intArrayOf(Color.rgb(127, 119, 221), Color.rgb(216, 90, 48), Color.rgb(29, 158, 117))
        val CAT_NAME = arrayOf("Magic", "Weapons", "Utility")
    }

    private val density = resources.displayMetrics.density
    private var scale = 1f
    private var panX = 0f
    private var panY = 0f
    private var userMoved = false

    private val line = Paint(Paint.ANTI_ALIAS_FLAG).apply { style = Paint.Style.STROKE; strokeCap = Paint.Cap.ROUND }
    private val fill = Paint(Paint.ANTI_ALIAS_FLAG)
    private val text = Paint(Paint.ANTI_ALIAS_FLAG).apply { textAlign = Paint.Align.CENTER; color = Color.rgb(237, 230, 214); typeface = resources.getFont(R.font.cinzel) }
    private val title = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        textAlign = Paint.Align.CENTER; color = Color.rgb(244, 221, 160); typeface = resources.getFont(R.font.cinzel)
    }
    private val dim = Paint(Paint.ANTI_ALIAS_FLAG or Paint.FILTER_BITMAP_FLAG)

    // The moment a circle appears or ranks up (0..1), and which circle.
    private var bloom = 1f
    private var bloomAt = -1
    private var pulse = 0f
    private val pulser = ValueAnimator.ofFloat(0f, 1f).apply {
        duration = 1400; repeatCount = ValueAnimator.INFINITE; repeatMode = ValueAnimator.REVERSE
        addUpdateListener { pulse = it.animatedValue as Float; invalidate() }
    }

    fun setData(list: List<Circle>) {
        circles = list
        if (active >= circles.size) active = circles.size - 1
        if (!userMoved) fit()
        invalidate()
    }

    /** The burst and scale-in for a new title circle, or one that ranked up. */
    fun manifest(index: Int) {
        bloomAt = index
        ValueAnimator.ofFloat(0f, 1f).apply {
            duration = 1100
            interpolator = OvershootInterpolator(1.6f)
            addUpdateListener { bloom = it.animatedValue as Float; invalidate() }
            start()
        }
    }

    override fun onAttachedToWindow() { super.onAttachedToWindow(); pulser.start() }
    override fun onDetachedFromWindow() { pulser.cancel(); super.onDetachedFromWindow() }

    // --- Where things are -----------------------------------------------------------

    fun slotAngles(c: Circle): FloatArray =
        if (c.parent < 0) floatArrayOf(c.ang, c.ang + 120f, c.ang + 240f) else floatArrayOf(c.ang - 60f, c.ang, c.ang + 60f)

    fun slotPos(c: Circle, i: Int): Pair<Float, Float> {
        val a = Math.toRadians(slotAngles(c)[i].toDouble())
        return Pair(c.x + cos(a).toFloat() * SR, c.y + sin(a).toFloat() * SR)
    }

    private fun segDist(px: Float, py: Float, ax: Float, ay: Float, bx: Float, by: Float): Float {
        val dx = bx - ax; val dy = by - ay; val l = dx * dx + dy * dy
        var t = if (l > 0f) ((px - ax) * dx + (py - ay) * dy) / l else 0f
        t = t.coerceIn(0f, 1f)
        return hypot(px - ax - t * dx, py - ay - t * dy)
    }

    private fun crosses(ax: Float, ay: Float, bx: Float, by: Float, cx: Float, cy: Float, dx: Float, dy: Float): Boolean {
        fun o(px: Float, py: Float, qx: Float, qy: Float, rx: Float, ry: Float) = sign((qx - px) * (ry - py) - (qy - py) * (rx - px))
        return o(ax, ay, bx, by, cx, cy) != o(ax, ay, bx, by, dx, dy) && o(cx, cy, dx, dy, ax, ay) != o(cx, cy, dx, dy, bx, by)
    }

    private fun fits(x: Float, y: Float, fx: Float, fy: Float, skip: Int): Boolean {
        for (c in circles) {
            if (hypot(c.x - x, c.y - y) < 2 * PAD) return false
            if (c.index != skip && segDist(c.x, c.y, fx, fy, x, y) < PAD) return false
        }
        for (c in circles) {
            if (c.parent < 0 || c.parent >= circles.size) continue
            val (sx, sy) = slotPos(circles[c.parent], c.pslot)
            if (segDist(x, y, sx, sy, c.x, c.y) < PAD) return false
            if (crosses(fx, fy, x, y, sx, sy, c.x, c.y)) return false
        }
        return true
    }

    /**
     * Where a circle grown from (parent, slot) goes: straight out from the placeholder,
     * swung up to 90 degrees either way and then further out until nothing overlaps.
     * Returns (x, y, facing), or null when there's no room. Parent -1: the first circle.
     */
    fun place(parent: Int, slot: Int): Triple<Float, Float, Float>? {
        if (parent < 0) return Triple(0f, 0f, CAT_ANGLE[slot.coerceIn(0, 2)])
        val p = circles.getOrNull(parent) ?: return null
        val (sx, sy) = slotPos(p, slot)
        val base = slotAngles(p)[slot]
        for (d in floatArrayOf(2 * PAD + 10, 2 * PAD + 70, 2 * PAD + 140, 2 * PAD + 220)) {
            for (k in 0 until 13) {
                val a = base + (if (k % 2 == 1) 1 else -1) * ceil(k / 2f) * 15f
                val r = Math.toRadians(a.toDouble())
                val x = sx + cos(r).toFloat() * (d - SR)
                val y = sy + sin(r).toFloat() * (d - SR)
                if (fits(x, y, sx, sy, parent)) {
                    val face = Math.toDegrees(atan2((y - p.y).toDouble(), (x - p.x).toDouble())).toFloat()
                    return Triple(x, y, face)
                }
            }
        }
        return null
    }

    // --- View ------------------------------------------------------------------------

    private fun fit() {
        if (width == 0 || height == 0) return
        var x0 = -170f; var x1 = 170f; var y0 = -150f; var y1 = 150f
        for (c in circles) {
            x0 = min(x0, c.x - SR - 90); x1 = max(x1, c.x + SR + 90)
            y0 = min(y0, c.y - SR - 40); y1 = max(y1, c.y + SR + 40)
        }
        val top = 96f * density   // under the header and the title line
        scale = min(width / ((x1 - x0) * density), (height - top) / ((y1 - y0) * density)).coerceIn(0.35f, 1.6f)
        panX = -(x0 + x1) / 2f * scale * density
        panY = top / 2f - (y0 + y1) / 2f * scale * density
    }

    override fun onSizeChanged(w: Int, h: Int, oldw: Int, oldh: Int) { if (!userMoved) fit() }

    private fun sx(x: Float) = width / 2f + panX + x * scale * density
    private fun sy(y: Float) = height / 2f + panY + y * scale * density
    private fun sr(r: Float) = r * scale * density

    private fun withAlpha(c: Int, a: Int) = Color.argb(a, Color.red(c), Color.green(c), Color.blue(c))

    // A soft light of a colour behind a socket (light, not a flat disc).
    private fun glow(canvas: Canvas, x: Float, y: Float, r: Float, col: Int, a: Int) {
        if (r < 1f) return
        fill.shader = RadialGradient(x, y, r, intArrayOf(withAlpha(col, a), withAlpha(col, a / 3), withAlpha(col, 0)), floatArrayOf(0f, 0.6f, 1f), Shader.TileMode.CLAMP)
        canvas.drawCircle(x, y, r, fill)
        fill.shader = null
    }

    override fun onDraw(canvas: Canvas) {
        if (circles.isEmpty()) { drawStart(canvas); return }
        // Branches: from the placeholder each grew from.
        for (c in circles) {
            if (c.parent < 0 || c.parent >= circles.size) continue
            val (px, py) = slotPos(circles[c.parent], c.pslot)
            // Gold wire with the category's colour inlaid.
            val p = Path().apply { moveTo(sx(px), sy(py)); lineTo(sx(c.x), sy(c.y)) }
            UiKit.metalPath(canvas, p, sr(4.5f))
            UiKit.enamel(canvas, p, CAT_COLOR[c.cat], sr(1.8f))
        }
        // Placeholders: all of the chosen circle's; elsewhere the trained or branched ones.
        for (c in circles) {
            val angs = slotAngles(c)
            for (s in c.slots) {
                val isActive = c.index == active
                if (!isActive && s.have == 0 && !s.branched) continue
                val (x, y) = slotPos(c, s.index)
                val col = CAT_COLOR[s.cat]
                // Its stem: steel wire, broken (dashed) until a point is in it.
                UiKit.metalLine(canvas, sx(c.x), sy(c.y), sx(x), sy(y), sr(if (isActive) 2.2f else 1.6f), UiKit.Metal.STEEL,
                    if (isActive) 230 else 170, if (s.have > 0) null else floatArrayOf(sr(6f), sr(6f)))
                val met = s.need < 0 || s.have >= s.need
                val pickedHere = picked?.let { it.first == c.index && it.second == s.index } == true
                val r = PR * (if (pickedHere) 1.15f + 0.08f * pulse else 1f)
                // A socket in the category's light: lit gold once its need is met, dim while empty.
                glow(canvas, sx(x), sy(y), sr(r * 1.5f), col, if (s.have > 0) 150 else 70)
                dim.alpha = if (s.have > 0) 255 else 170
                UiKit.drawSprite(canvas, context, if (met && s.have > 0) R.drawable.ui_badge_lit else R.drawable.ui_socket_ring,
                    sx(x), sy(y), sr(r * 2.1f), 0f, dim)
                if (s.have == 0) UiKit.drawSprite(canvas, context, R.drawable.ui_plus, sx(x), sy(y), sr(r * 0.95f), 0f, dim)
                else {
                    text.textSize = sr(11f); text.color = Color.rgb(237, 230, 214)
                    canvas.drawText(if (s.need >= 0) "${s.have}/${s.need}" else "${s.have}", sx(x), sy(y) + sr(4f), text)
                }
                if (isActive) {
                    val a = Math.toRadians(angs[s.index].toDouble())
                    val lx = x + cos(a).toFloat() * (PR + 8f); val ly = y + sin(a).toFloat() * (PR + 8f) + (if (sin(a) > 0.5) 9f else if (sin(a) < -0.5) -2f else 4f)
                    text.textAlign = if (cos(a) > 0.3) Paint.Align.LEFT else if (cos(a) < -0.3) Paint.Align.RIGHT else Paint.Align.CENTER
                    text.color = Color.rgb(176, 170, 160)
                    canvas.drawText(s.label, sx(lx), sy(ly), text)
                    text.textAlign = Paint.Align.CENTER
                }
            }
        }
        // Title circles, the chosen one larger; the newest blooms.
        for (c in circles) {
            val col = CAT_COLOR[c.cat]
            val grow = if (c.index == bloomAt) bloom else 1f
            if (c.index == bloomAt && bloom < 1f) {
                line.color = withAlpha(Color.rgb(239, 159, 39), ((1f - bloom) * 255).toInt().coerceIn(0, 255))
                line.strokeWidth = sr(3f)
                canvas.drawCircle(sx(c.x), sy(c.y), sr((CR - 4f) * (0.6f + 1.7f * bloom)), line)
            }
            val r = (if (c.index == active) CR else CR - 6f) * grow
            // The title's socket in its category's light; the chosen one's gold is lit.
            glow(canvas, sx(c.x), sy(c.y), sr(r * 1.45f), col, if (c.index == active) 190 else 110)
            UiKit.drawSprite(canvas, context, if (c.index == active) R.drawable.ui_badge_lit else R.drawable.ui_socket_ring,
                sx(c.x), sy(c.y), sr(r * 2.15f))
            if (grow < 0.4f) continue
            val words = c.name.split(" ")
            val half = (words.size + 1) / 2
            title.textSize = sr(10.5f) * min(1f, grow)
            if (words.size > 1) {
                canvas.drawText(words.take(half).joinToString(" "), sx(c.x), sy(c.y) - sr(3f), title)
                canvas.drawText(words.drop(half).joinToString(" "), sx(c.x), sy(c.y) + sr(10f), title)
            } else canvas.drawText(c.name, sx(c.x), sy(c.y) + sr(4f), title)
            text.textSize = sr(9f); text.color = withAlpha(col, 255)
            canvas.drawText(c.rankName, sx(c.x), sy(c.y) + sr(r + 12f), text)
        }
    }

    private fun drawStart(canvas: Canvas) {
        for (k in 0..2) {
            val a = Math.toRadians(CAT_ANGLE[k].toDouble())
            val x = cos(a).toFloat() * SR * 1.3f; val y = sin(a).toFloat() * SR * 1.3f
            UiKit.metalLine(canvas, sx(0f), sy(0f), sx(x), sy(y), sr(1.8f), UiKit.Metal.STEEL, 190, floatArrayOf(sr(6f), sr(6f)))
            val pickedHere = picked?.let { it.first == -1 && it.second == k } == true
            val r = PR * (if (pickedHere) 1.15f + 0.08f * pulse else 1f + 0.06f * pulse)
            glow(canvas, sx(x), sy(y), sr(r * 1.5f), CAT_COLOR[k], 120)
            UiKit.drawSprite(canvas, context, R.drawable.ui_socket_ring, sx(x), sy(y), sr(r * 2.1f))
            UiKit.drawSprite(canvas, context, R.drawable.ui_plus, sx(x), sy(y), sr(r * 0.95f))
            text.textSize = sr(11f); text.color = Color.rgb(176, 170, 160)
            canvas.drawText(CAT_NAME[k], sx(x), sy(y) + sr(if (y > 0) PR + 14f else -PR - 6f), text)
        }
        UiKit.drawSprite(canvas, context, R.drawable.ui_badge_lit, sx(0f), sy(0f), sr(CR * 2.15f))
        title.textSize = sr(12f); canvas.drawText("Begin", sx(0f), sy(0f) + sr(4f), title)
    }

    // --- Touch -----------------------------------------------------------------------

    private fun hit(px: Float, py: Float, x: Float, y: Float, r: Float) = hypot(px - sx(x), py - sy(y)) <= sr(r) + 10f * density

    private fun tap(px: Float, py: Float) {
        if (circles.isEmpty()) {
            for (k in 0..2) {
                val a = Math.toRadians(CAT_ANGLE[k].toDouble())
                if (hit(px, py, cos(a).toFloat() * SR * 1.3f, sin(a).toFloat() * SR * 1.3f, PR)) { onPlaceholder?.invoke(-1, k); return }
            }
            return
        }
        // Placeholders first (they sit close to their circle), the chosen circle's before others'.
        val order = circles.sortedBy { if (it.index == active) 0 else 1 }
        for (c in order) for (s in c.slots) {
            if (c.index != active && s.have == 0 && !s.branched) continue
            val (x, y) = slotPos(c, s.index)
            if (hit(px, py, x, y, PR)) { active = c.index; onPlaceholder?.invoke(c.index, s.index); return }
        }
        for (c in circles) if (hit(px, py, c.x, c.y, CR)) { active = c.index; picked = null; onCircle?.invoke(c.index); invalidate(); return }
    }

    private val gestures = GestureDetector(context, object : GestureDetector.SimpleOnGestureListener() {
        override fun onDown(e: MotionEvent) = true
        override fun onSingleTapConfirmed(e: MotionEvent): Boolean { tap(e.x, e.y); return true }
        override fun onDoubleTap(e: MotionEvent): Boolean { userMoved = false; fit(); invalidate(); return true }
        override fun onScroll(e1: MotionEvent?, e2: MotionEvent, dx: Float, dy: Float): Boolean {
            panX -= dx; panY -= dy; userMoved = true; invalidate(); return true
        }
    })
    private val scaler = ScaleGestureDetector(context, object : ScaleGestureDetector.SimpleOnScaleGestureListener() {
        override fun onScale(d: ScaleGestureDetector): Boolean {
            val f = d.scaleFactor
            val ns = (scale * f).coerceIn(0.3f, 2.5f)
            val k = ns / scale
            // Zoom about the fingers.
            panX = (panX + width / 2f - d.focusX) * k - width / 2f + d.focusX
            panY = (panY + height / 2f - d.focusY) * k - height / 2f + d.focusY
            scale = ns; userMoved = true; invalidate(); return true
        }
    })

    override fun onTouchEvent(e: MotionEvent): Boolean {
        scaler.onTouchEvent(e)
        if (!scaler.isInProgress) gestures.onTouchEvent(e)
        return true
    }

    /** After the tree changes shape (a new circle), frame it again unless the player has moved it. */
    fun refit() { userMoved = false; fit(); invalidate() }

}
