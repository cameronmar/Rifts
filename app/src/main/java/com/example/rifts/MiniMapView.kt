package com.example.rifts

import android.content.Context
import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.Path
import android.graphics.RectF
import android.util.AttributeSet
import android.view.View
import kotlin.math.abs
import kotlin.math.cos
import kotlin.math.max
import kotlin.math.min
import kotlin.math.sin

// The map, drawn to scale from the ground's own colour map (Terrain.cpp bakes
// it; Renderer::mapImage stamps the settlements on). North (-z) is up, as the
// camera sees it out of a fight. Docked, it's the ground round you at a fixed
// scale (kDockedRadius metres to the edge); full screen, the whole zone with
// names and a legend. What you haven't walked near is under fog.
//
// Markers come from Renderer::refreshNav ("TYPE|x|z|..."): you, monsters,
// people with their ! and ?, quest beacons, the tracked objective (gold).
class MiniMapView @JvmOverloads constructor(context: Context, attrs: AttributeSet? = null) : View(context, attrs) {
    interface Source {
        fun image(known: Int): IntArray?   // [version, half*100, centreX*100, pixels...] or null when unchanged
        fun fog(): ByteArray?
        fun markers(): Array<String>?
    }

    var source: Source? = null
    var full = false
        set(v) { field = v; invalidate() }

    private val dp = resources.displayMetrics.density
    private var base: Bitmap? = null
    private var baseVersion = 0
    private var half = 100f
    private var centreX = 0f   // the map's middle (a zone grown west sits off 0)
    private var lastImageFetch = 0L
    private var fogBmp: Bitmap? = null
    private var markers: List<List<String>> = emptyList()
    private var playerX = 0f
    private var playerZ = 0f
    private var playerYaw = 0f

    private val bmpPaint = Paint(Paint.FILTER_BITMAP_FLAG)
    private val fill = Paint(Paint.ANTI_ALIAS_FLAG)
    private val stroke = Paint(Paint.ANTI_ALIAS_FLAG).apply { style = Paint.Style.STROKE }
    private val label = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = Color.rgb(0xED, 0xE6, 0xD6)
        setShadowLayer(3f, 0f, 1f, Color.BLACK)
    }
    private val gold = Color.rgb(0xE3, 0xB8, 0x5C)
    private val goldLight = Color.rgb(0xF4, 0xDD, 0xA0)

    companion object {
        const val kDockedRadius = 40f   // metres from the centre of the docked map to its edge
        const val kGrid = 64            // MapSystem::GRID_SIZE
    }

    // Polled (UI thread) a couple of times a second.
    fun refresh() {
        val src = source ?: return
        val now = System.currentTimeMillis()
        // A new world comes with a new version; otherwise a fresh copy now and
        // then, for the pieces the story takes away or brings (a cage, a wall).
        val stale = now - lastImageFetch > 8000
        src.image(if (stale) 0 else baseVersion)?.let { a ->
            if (a.size > 3) {
                val n = Math.sqrt((a.size - 3).toDouble()).toInt()
                val b = base?.takeIf { it.width == n } ?: Bitmap.createBitmap(n, n, Bitmap.Config.ARGB_8888)
                b.setPixels(a, 3, n, 0, 0, n, n)
                base = b
                baseVersion = a[0]
                half = a[1] / 100f
                centreX = a[2] / 100f
            }
            lastImageFetch = now
        }
        src.fog()?.let { f ->
            if (f.size == kGrid * kGrid) {
                val px = IntArray(kGrid * kGrid)
                for (x in 0 until kGrid) for (z in 0 until kGrid)
                    px[z * kGrid + x] = if (f[x * kGrid + z].toInt() != 0) 0 else Color.argb(235, 12, 12, 16)
                val b = fogBmp ?: Bitmap.createBitmap(kGrid, kGrid, Bitmap.Config.ARGB_8888)
                b.setPixels(px, 0, kGrid, 0, 0, kGrid, kGrid)
                fogBmp = b
            }
        }
        src.markers()?.let { rows ->
            markers = rows.map { it.split("|") }
            markers.firstOrNull { it[0] == "P" }?.let {
                playerX = it[1].toFloatOrNull() ?: 0f
                playerZ = it[2].toFloatOrNull() ?: 0f
                playerYaw = it.getOrNull(3)?.toFloatOrNull() ?: 0f
            }
        }
        invalidate()
    }

    override fun onDraw(canvas: Canvas) {
        super.onDraw(canvas)
        val w = width.toFloat(); val h = height.toFloat()
        if (w <= 0f || h <= 0f) return
        val inset = if (full) 0f else 7f * dp   // inside the docked frame's border
        val area = RectF(inset, inset, w - inset, h - inset)
        // World -> screen: centre on you (docked) or on the zone (full).
        val scale: Float
        val ox: Float; val oz: Float
        if (full) {
            val side = min(area.width(), area.height() - 30f * dp)
            scale = side / (2f * (half - 14f))   // the edge past the play area's hills mostly cropped
            ox = centreX; oz = 0f
        } else {
            scale = min(area.width(), area.height()) / (2f * kDockedRadius)
            ox = playerX; oz = playerZ
        }
        val cx = area.centerX()
        val cy = if (full) area.centerY() + 10f * dp else area.centerY()
        fun sx(x: Float) = cx + (x - ox) * scale
        fun sy(z: Float) = cy + (z - oz) * scale

        canvas.save()
        canvas.clipRect(area)
        canvas.drawColor(Color.rgb(10, 10, 14))
        val worldRect = RectF(sx(centreX - half), sy(-half), sx(centreX + half), sy(half))
        base?.let { canvas.drawBitmap(it, null, worldRect, bmpPaint) }
        fogBmp?.let { canvas.drawBitmap(it, null, worldRect, bmpPaint) }

        val tp = 1f * dp
        // Places' names (full map), under the markers.
        placed.clear()
        if (full) {
            label.textSize = 13f * dp
            label.textAlign = Paint.Align.CENTER
            label.color = goldLight
            for (m in markers) if (m[0] == "L" && m.size > 3) {
                val x = m[1].toFloat(); val z = m[2].toFloat()
                placeLabel(canvas, m[3], sx(x), sy(z) - 34f * dp)
            }
        }
        // Camp fire.
        for (m in markers) if (m[0] == "C") {
            fill.color = Color.rgb(240, 140, 50)
            canvas.drawCircle(sx(m[1].toFloat()), sy(m[2].toFloat()), 3f * tp, fill)
        }
        // Quest beacons.
        for (m in markers) if (m[0] == "B") {
            stroke.color = gold; stroke.strokeWidth = 2f * tp
            canvas.drawCircle(sx(m[1].toFloat()), sy(m[2].toFloat()), 5f * tp, stroke)
        }
        // Monsters.
        for (m in markers) if (m[0] == "E") {
            fill.color = Color.rgb(225, 55, 45)
            canvas.drawCircle(sx(m[1].toFloat()), sy(m[2].toFloat()), 2.6f * tp, fill)
        }
        // People: ! has something for you, ? is waiting for you.
        label.textAlign = Paint.Align.CENTER
        for (m in markers) if (m[0] == "N" && m.size > 4) {
            val x = sx(m[1].toFloat()); val y = sy(m[2].toFloat())
            when (m[4]) {
                "1", "2" -> {
                    fill.color = Color.argb(200, 20, 16, 8)
                    canvas.drawCircle(x, y, 6.5f * tp, fill)
                    label.textSize = 11f * dp; label.color = gold
                    canvas.drawText(if (m[4] == "1") "!" else "?", x, y + 4f * tp, label)
                }
                else -> { fill.color = Color.rgb(120, 190, 235); canvas.drawCircle(x, y, 2.2f * tp, fill) }
            }
            if (full) {
                label.textSize = 10f * dp; label.color = Color.rgb(0xED, 0xE6, 0xD6)
                placeLabel(canvas, m[3], x, y + 16f * tp)
            }
        }
        // The tracked objective: a gold diamond (on the docked map's rim when it's off the edge).
        for (m in markers) if (m[0] == "Q") {
            var x = sx(m[1].toFloat()); var y = sy(m[2].toFloat())
            val edge = RectF(area.left + 7f * tp, area.top + 7f * tp, area.right - 7f * tp, area.bottom - 7f * tp)
            val off = !edge.contains(x, y)
            if (off) {
                val dx = x - cx; val dy = y - cy
                val k = min(abs((edge.width() / 2f) / max(abs(dx), 0.01f)), abs((edge.height() / 2f) / max(abs(dy), 0.01f)))
                x = cx + dx * k; y = cy + dy * k
            }
            diamond(canvas, x, y, (if (off) 5f else 6.5f) * tp)
            if (full && m.size > 3) {
                label.textSize = 11f * dp; label.color = goldLight
                canvas.drawText(m[3], x, y - 10f * tp, label)
            }
        }
        // You: an arrow the way you face.
        run {
            val x = sx(playerX); val y = sy(playerZ)
            val a = Math.toRadians(playerYaw.toDouble())
            val fx = sin(a).toFloat(); val fz = cos(a).toFloat()   // yaw 0 faces +z (down the map)
            val r = 7f * tp
            val path = Path().apply {
                moveTo(x + fx * r, y + fz * r)
                lineTo(x - fx * r * 0.6f - fz * r * 0.6f, y - fz * r * 0.6f + fx * r * 0.6f)
                lineTo(x - fx * r * 0.25f, y - fz * r * 0.25f)
                lineTo(x - fx * r * 0.6f + fz * r * 0.6f, y - fz * r * 0.6f - fx * r * 0.6f)
                close()
            }
            fill.color = Color.WHITE
            canvas.drawPath(path, fill)
            stroke.color = Color.BLACK; stroke.strokeWidth = 1.2f * tp
            canvas.drawPath(path, stroke)
        }
        canvas.restore()

        // North, and in full screen the scale and the legend.
        label.textAlign = Paint.Align.CENTER
        label.textSize = (if (full) 13f else 9f) * dp
        label.color = goldLight
        canvas.drawText("N", area.centerX(), area.top + (if (full) 20f else 11f) * dp, label)
        if (full) {
            label.textAlign = Paint.Align.LEFT
            label.textSize = 11f * dp
            label.color = Color.rgb(0xED, 0xE6, 0xD6)
            val left = 16f * dp
            var y = h - 16f * dp
            // Scale bar: 50 m.
            val bar = 50f * scale
            stroke.color = goldLight; stroke.strokeWidth = 2f * tp
            canvas.drawLine(left, y, left + bar, y, stroke)
            canvas.drawLine(left, y - 4f * tp, left, y + 4f * tp, stroke)
            canvas.drawLine(left + bar, y - 4f * tp, left + bar, y + 4f * tp, stroke)
            canvas.drawText("50 m", left + bar + 6f * dp, y + 4f * dp, label)
            y -= 22f * dp
            val keys = listOf("Objective", "Quest spot", "Quest (!)", "Return (?)", "Person", "Enemy", "Fire")
            for ((i, k) in keys.withIndex()) {
                val ky = y - (keys.size - 1 - i) * 17f * dp
                val kx = left + 6f * dp
                when (i) {
                    0 -> diamond(canvas, kx, ky - 4f * dp, 5f * tp)
                    1 -> { stroke.color = gold; canvas.drawCircle(kx, ky - 4f * dp, 4.5f * tp, stroke) }
                    2, 3 -> { label.color = gold; label.textAlign = Paint.Align.CENTER; canvas.drawText(if (i == 2) "!" else "?", kx, ky, label) }
                    4 -> { fill.color = Color.rgb(120, 190, 235); canvas.drawCircle(kx, ky - 4f * dp, 2.5f * tp, fill) }
                    5 -> { fill.color = Color.rgb(225, 55, 45); canvas.drawCircle(kx, ky - 4f * dp, 2.8f * tp, fill) }
                    6 -> { fill.color = Color.rgb(240, 140, 50); canvas.drawCircle(kx, ky - 4f * dp, 3f * tp, fill) }
                }
                label.textAlign = Paint.Align.LEFT; label.color = Color.rgb(0xED, 0xE6, 0xD6)
                canvas.drawText(k, kx + 12f * dp, ky, label)
            }
            label.textAlign = Paint.Align.RIGHT
            label.color = Color.rgb(0xB0, 0xAA, 0xA0)
            canvas.drawText("Tap to close", w - 16f * dp, h - 12f * dp, label)
        }
    }

    // Full-map names: one that would overlap a name already drawn is left off
    // (the den's people stand close together).
    private val placed = ArrayList<RectF>()
    private fun placeLabel(canvas: Canvas, s: String, x: Float, y: Float) {
        val w = label.measureText(s)
        val r = RectF(x - w / 2f - 2f * dp, y - label.textSize, x + w / 2f + 2f * dp, y + 3f * dp)
        if (placed.any { RectF.intersects(it, r) }) return
        placed.add(r)
        canvas.drawText(s, x, y, label)
    }

    private fun diamond(canvas: Canvas, x: Float, y: Float, r: Float) {
        val p = Path().apply { moveTo(x, y - r); lineTo(x + r, y); lineTo(x, y + r); lineTo(x - r, y); close() }
        fill.color = gold
        canvas.drawPath(p, fill)
        stroke.color = Color.rgb(40, 28, 8); stroke.strokeWidth = 1.2f * dp
        canvas.drawPath(p, stroke)
    }
}
