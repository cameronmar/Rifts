package com.example.rifts

import android.content.Context
import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.graphics.BitmapShader
import android.graphics.BlendMode
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.LightingColorFilter
import android.graphics.LinearGradient
import android.graphics.Matrix
import android.graphics.Paint
import android.graphics.Path
import android.graphics.PointF
import android.graphics.RadialGradient
import android.graphics.Rect
import android.graphics.RectF
import android.graphics.Shader
import android.view.MotionEvent
import android.view.View
import org.json.JSONObject
import kotlin.math.abs
import kotlin.math.cos
import kotlin.math.exp
import kotlin.math.max
import kotlin.math.min
import kotlin.math.roundToInt
import kotlin.math.sin
import kotlin.math.sqrt
import kotlin.random.Random

// The anvil: the strike minigame, in the smithy (rendered by
// tools/forge/smithy.py into assets/ui/forge/). The tongs bring the hot bar
// out of the fire onto the anvil; each blow, one part of it flares white-hot
// and starts to cool. Tap that heart of the heat: the closer to its centre
// (and the hotter it still is), the better the blow. Every blow says how
// close it was. After the last, the bar goes into the quench barrel, comes
// back out cold to lie on the anvil while the light runs along it, and
// `done` gets each blow's accuracy (0..1).
//
// The picture is drawn centre-cropped to the view; layout.json says where its
// pieces are (fractions of the picture), so the bar, the hammer and the
// tongs land on the rendered anvil. The light the hot bar throws on the anvil
// (barlight.jpg) and the coals' light (hearth.jpg) are added on top, tinted by
// the steel's heat and flickering with the fire.
//
// spot: the hot spot's size (1 = plain forging, smaller for the harder
// techniques); cool: seconds it stays hot. The hot spot's size on screen and
// the scoring are the same as the old flat anvil's (difficulty unchanged).
//
// Tight by design: a tap is read at the moment of the touch (not the next
// frame); the white core drawn on the steel is exactly where a blow scores
// GREAT or better and its glow ends where a blow scores nothing; the core
// yellows as it cools (the heat you'd strike at); after each blow a tick
// shows where the heart was against where you hit. Taps aren't dropped: the
// hammer is ready again 0.45 s after a blow, and a tap in the flare's first
// instant is held and lands as it ends. The quench can be tapped through.
//
// Work and heat (ForgeCraft::Anvil, handed in as a Spec): the piece is done
// when its WORK is done, not after a fixed count of blows. Each blow does work
// by the smith's Strength and how good it was, so strong arms take fewer
// blows (within the technique's floor and ceiling). The bar's own HEAT
// carries from blow to blow: each blow cools it; below the working band (the
// HEAT strip's marks) blows count for less. Hold the fire (the hearth behind
// the anvil) and the tongs put the bar in the coals; let go and it comes back
// at whatever heat it reached. Too long at white and it burns: every blow of
// the piece is worth less. The forge's level sets how fast the coals heat it
// and how long it can sit at white. Smithing is in the hot spot's size;
// Dexterity softens the fall-off past it and puts a floor under a tapped miss.
class ForgeAnvilView(context: Context) : View(context) {
    private val dp = resources.displayMetrics.density
    // What the smith and forge bring (ForgeCraft::anvilRow, "A|..."): see the header.
    class Spec(val strikes: Int = 3, val work: Float = 2.4f, val perBlow: Float = 1f, val minBlows: Int = 2, val maxBlows: Int = 8,
               val spot: Float = 1f, val cool: Float = 1.7f, val heatRate: Float = 0.3f, val burnGrace: Float = 0.35f,
               val coolPerBlow: Float = 0.11f, val strength: Int = 0, val dexterity: Int = 0, val forgeLevel: Int = 1,
               val typicalBlows: Int = 3, val smithReach: Float = 1f, val soften: Float = 1f, val floor: Float = 0f) {
        companion object {
            fun parse(row: String?): Spec? {
                val f = row?.split("|") ?: return null
                if (f.size < 18 || f[0] != "A") return null
                return try {
                    Spec(f[1].toInt(), f[2].toFloat(), f[3].toFloat(), f[4].toInt(), f[5].toInt(), f[6].toFloat(), f[7].toFloat(),
                        f[8].toFloat(), f[9].toFloat(), f[10].toFloat(), f[11].toInt(), f[12].toInt(), f[13].toInt(), f[14].toInt(), f[15].toFloat(), f[16].toFloat(), f[17].toFloat())
                } catch (e: NumberFormatException) { null }
            }
        }
    }
    private var spec = Spec()
    private val spot get() = spec.spot
    private val cool get() = spec.cool
    private var title = ""
    private var done: ((FloatArray) -> Unit)? = null
    var sound: ((String) -> Unit)? = null   // "steel_down", "anvil", "anvil_dull", "quench" (Sfx)

    private enum class Phase { INTRO, HEAT, HIT, FIRE, RETURN, QUENCH, REVEAL, OVER }
    private var phase = Phase.OVER
    private var phaseT = 0f
    private var clock = 0f
    private var last = 0L
    private var lastUp = 0L          // the frame's SystemClock.uptimeMillis (touch events' clock)
    private var queued = Float.NaN   // a tap in the flare's first instant: its x (lands at the guard's end)
    private var queuedY = 0f
    private var hissed = false
    private var heartX = 0f          // where the last blow's heart was (screen x)
    private val results = ArrayList<Float>()
    private var spotX = 0.5f          // along the bar, 0..1
    private var heat = 0f
    private var hitX = 0f; private var hitY = 0f
    private var hitAcc = 0f
    private var verdict = ""
    private var shake = 0f
    private var flash = 0f
    private var punch = 0f
    private val marks = ArrayList<Float>()   // hammer marks along the bar (0..1)
    private var barHeat = 0.85f      // the bar's own heat, blow to blow (0 black .. 1 white)
    private var work = 0f            // work done on the piece (of spec.work)
    private var burns = 0
    private var white = 0f           // seconds at white in the fire
    private var firePointer = -1     // the finger holding the fire
    private var fireIn = 0f          // how far into the coals the bar is (0 on the anvil .. 1 in), for the motion
    private val worked get() = if (spec.work <= 0f) 1f else min(1f, work / spec.work)

    // --- the art ---------------------------------------------------------------
    private class Art(val room: Bitmap, val barLight: Bitmap, val hearth: Bitmap,
                      val hammer: Bitmap, val hammerAt: PointF, val tongs: Bitmap, val tongsAt: PointF,
                      val l: JSONObject, val w: Int, val h: Int)
    companion object {
        @Volatile private var art: Art? = null
        @Volatile private var done = false
        // Started on a worker thread as the app opens (MainActivity), so the decode and the cut-outs' crop
        // (about a second on the phone) are off the start-up path; the forge waits for it if opened sooner.
        fun preload(c: Context) { val app = c.applicationContext; Thread({ load(app) }, "forge-art").start() }
        // Loaded once and kept: the forge is opened again and again.
        private fun load(c: Context): Art? {
            if (done) return art
            synchronized(this) { if (!done) { art = read(c); done = true } }
            return art
        }
        private fun read(c: Context): Art? {
            return try {
                val am = c.assets
                fun bmp(n: String) = am.open("ui/forge/$n").use { BitmapFactory.decodeStream(it) }
                val l = JSONObject(am.open("ui/forge/layout.json").bufferedReader().use { it.readText() })
                val size = l.getJSONArray("size")
                val (hm, hmAt) = cropped(bmp("hammer.png"))
                val (tg, tgAt) = cropped(bmp("tongs.png"))
                Art(bmp("smithy.jpg"), bmp("barlight.jpg"), bmp("hearth.jpg"), hm, hmAt, tg, tgAt, l, size.getInt(0), size.getInt(1))
            } catch (e: Exception) { null }
        }
        // The cut-outs are rendered full-frame: keep only their opaque part
        // (and where it sat in the frame).
        private fun cropped(b: Bitmap): Pair<Bitmap, PointF> {
            val w = b.width; val h = b.height
            val px = IntArray(w * h); b.getPixels(px, 0, w, 0, 0, w, h)
            var x0 = w; var y0 = h; var x1 = -1; var y1 = -1
            for (y in 0 until h) for (x in 0 until w) if ((px[y * w + x] ushr 24) > 8) {
                if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y
            }
            if (x1 < 0) return Pair(b, PointF(0f, 0f))
            val out = Bitmap.createBitmap(b, x0, y0, x1 - x0 + 1, y1 - y0 + 1)
            if (out !== b) b.recycle()
            return Pair(out, PointF(x0 / w.toFloat(), y0 / h.toFloat()))
        }
    }
    private val a: Art? get() = load(context)
    private val INTRO = 0.8f     // the tongs bring it out
    private val FLARE = 0.25f    // the spot flares up this long, then cools over `cool`
    private val GUARD = 0.12f    // a tap sooner than this is held to then (it can't be a reaction yet)
    private val RECOVER = 0.45f  // after a blow, the hammer's ready again
    // ForgeCraft.h's heat: out of the fire, the working band, the burn's cost.
    private val HEAT_OUT = 0.85f
    private val HEAT_LOW = 0.55f
    private val HEAT_HIGH = 0.92f
    private val BURN_COST = 0.88f
    private val BAR_COOLING = 0.012f  // heat a second, sitting on the anvil
    private val FIRE_MOVE = 0.22f     // seconds to swing the bar into the coals (or back)
    private var verdictT = 9f         // seconds since the last verdict
    private val debuggable = context.applicationInfo.flags and android.content.pm.ApplicationInfo.FLAG_DEBUGGABLE != 0

    // The picture's placement in the view (centre-cropped).
    private var sc = 1f; private var ox = 0f; private var oy = 0f
    private fun place() {
        val g = a ?: return
        sc = max(width / g.w.toFloat(), height / g.h.toFloat())
        ox = (width - g.w * sc) / 2f; oy = (height - g.h * sc) / 2f
    }
    private fun px(u: Float, v: Float) = PointF(ox + u * (a?.w ?: width) * sc, oy + v * (a?.h ?: height) * sc)
    private fun pt(key: String): PointF {
        val j = a?.l?.optJSONArray(key) ?: return PointF(width / 2f, height / 2f)
        return px(j.getDouble(0).toFloat(), j.getDouble(1).toFloat())
    }

    // --- particles -----------------------------------------------------------------
    private class Spark(var x: Float, var y: Float, var vx: Float, var vy: Float, var life: Float, val max: Float, val hot: Boolean)
    private val sparks = ArrayList<Spark>()
    private class Flake(var x: Float, var y: Float, var vx: Float, var vy: Float, var life: Float, var spin: Float)
    private val flakes = ArrayList<Flake>()
    private class Puff(var x: Float, var y: Float, var r: Float, var life: Float, val drift: Float)
    private val puffs = ArrayList<Puff>()
    private class Ember(var x: Float, var y: Float, var vy: Float, var life: Float, val phase: Float)
    private val embers = ArrayList<Ember>()
    private class Drip(var x: Float, var y: Float, var vy: Float, var life: Float)
    private val drips = ArrayList<Drip>()

    private val fill = Paint(Paint.ANTI_ALIAS_FLAG)
    private val add = Paint(Paint.ANTI_ALIAS_FLAG or Paint.FILTER_BITMAP_FLAG).apply { blendMode = BlendMode.PLUS }
    private val img = Paint(Paint.FILTER_BITMAP_FLAG)
    private val bloom = Paint(Paint.ANTI_ALIAS_FLAG).apply { blendMode = BlendMode.PLUS; maskFilter = android.graphics.BlurMaskFilter(9f * resources.displayMetrics.density, android.graphics.BlurMaskFilter.Blur.NORMAL) }
    private val stroke = Paint(Paint.ANTI_ALIAS_FLAG).apply { style = Paint.Style.STROKE; strokeCap = Paint.Cap.ROUND }
    private val text = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        textAlign = Paint.Align.CENTER
        setShadowLayer(8f, 0f, 2f, Color.BLACK)
        typeface = androidx.core.content.res.ResourcesCompat.getFont(context, R.font.cinzel)
    }
    // Forge scale on the bar: a fine mottled grey, multiplied over the heat.
    private val scale: Bitmap by lazy { Bitmap.createBitmap(256, 64, Bitmap.Config.ARGB_8888).also { b ->
        val r = Random(5)
        val base = FloatArray(256 * 64) { 0f }
        repeat(5) { o ->
            val n = 4 shl o
            val g = FloatArray((n + 1) * (n / 4 + 2)) { r.nextFloat() }
            for (y in 0 until 64) for (x in 0 until 256) {
                val fx = x * n / 256f; val fy = y * n / 256f
                val ix = fx.toInt(); val iy = fy.toInt(); val tx = fx - ix; val ty = fy - iy
                val st = n + 1
                fun at(i: Int, j: Int) = g[(j.coerceAtMost(n / 4 + 1)) * st + (i % st)]
                val v = (at(ix, iy) * (1 - tx) + at(ix + 1, iy) * tx) * (1 - ty) + (at(ix, iy + 1) * (1 - tx) + at(ix + 1, iy + 1) * tx) * ty
                base[y * 256 + x] += v / (1 shl o)
            }
        }
        val px = IntArray(256 * 64) { i ->
            val v = (0.55f + 0.45f * (base[i] / 1.9f)).coerceIn(0f, 1f)
            val c = (v * 255).toInt(); Color.rgb(c, c, c)
        }
        b.setPixels(px, 0, 256, 0, 0, 256, 64)
    } }
    private val scalePaint by lazy { Paint(Paint.ANTI_ALIAS_FLAG).apply {
        shader = BitmapShader(scale, Shader.TileMode.REPEAT, Shader.TileMode.MIRROR); blendMode = BlendMode.MULTIPLY
    } }

    // Without the smith's settings: a plain, fixed-feel anvil.
    fun start(title: String, strikes: Int, spot: Float, cool: Float, done: (FloatArray) -> Unit) =
        start(title, Spec(strikes = strikes, work = strikes * 0.8f, minBlows = max(2, strikes - 2), maxBlows = strikes * 2 + 2,
            spot = spot, cool = cool, typicalBlows = strikes), done)

    fun start(title: String, spec: Spec, done: (FloatArray) -> Unit) {
        this.title = title
        this.spec = Spec(spec.strikes.coerceIn(1, 8), max(0.1f, spec.work), spec.perBlow.coerceIn(0.5f, 3f),
            spec.minBlows.coerceIn(1, 14), spec.maxBlows.coerceIn(max(1, spec.minBlows), 14), spec.spot.coerceIn(0.4f, 2f),
            spec.cool.coerceIn(0.6f, 3f), spec.heatRate.coerceIn(0.1f, 2f), spec.burnGrace.coerceIn(0.1f, 3f), spec.coolPerBlow.coerceIn(0f, 0.4f),
            spec.strength, spec.dexterity, spec.forgeLevel, spec.typicalBlows, spec.smithReach, spec.soften.coerceIn(1f, 2f), spec.floor.coerceIn(0f, 0.3f))
        this.done = done
        barHeat = HEAT_OUT; work = 0f; burns = 0; white = 0f; firePointer = -1; fireIn = 0f
        results.clear(); sparks.clear(); flakes.clear(); puffs.clear(); marks.clear(); drips.clear()
        verdict = ""; flash = 0f; punch = 0f
        queued = Float.NaN; hissed = false; hitX = Float.NaN
        phase = Phase.INTRO; phaseT = 0f
        last = System.nanoTime(); lastUp = android.os.SystemClock.uptimeMillis()
        visibility = VISIBLE
        postInvalidateOnAnimation()
    }

    // --- layout ------------------------------------------------------------------
    private val barLeftP get() = pt("barLeft")
    private val barRightP get() = pt("barRight")
    private val barLeft get() = barLeftP.x
    private val barRight get() = barRightP.x + (barRightP.x - barLeftP.x) * 0.105f * worked   // drawn out longer as it's worked
    private val barY get() = (pt("barTop").y + pt("barBottom").y) / 2f
    // Half its thickness on screen, thinner with each blow; and the top face's depth.
    private val barHalf get() = max(3f * dp, (pt("barBottom").y - pt("barTop").y) / 2f) * (1f - 0.24f * worked)
    private val barDepth get() = max(2f * dp, pt("barFront").y - pt("barBack").y) * (1f + 0.18f * worked)
    // The old flat anvil's hot spot in pixels (its bar was 40% of the width).
    private val spotR get() = width * 0.4f * 0.07f * spot

    // Each blow somewhere new: at least a fifth of the bar from the last.
    private fun newSpot() {
        val prev = if (results.isEmpty()) -1f else spotX
        do spotX = 0.12f + Random.nextFloat() * 0.70f while (prev >= 0f && abs(spotX - prev) < 0.2f)
        if (hitX.isNaN()) hitX = barLeft + spotX * (barRight - barLeft)   // the hammer starts over the first one
        heat = 0f; queued = Float.NaN
        phase = Phase.HEAT; phaseT = 0f
        if (debuggable) android.util.Log.i("FORGE", "spot ${(barLeft + spotX * (barRight - barLeft)).roundToInt()} ${barY.roundToInt()}")
    }

    // The spot's heat t seconds into the flare: up fast, then cooling over `cool`.
    private fun heatAt(t: Float) = if (t < FLARE) t / FLARE else max(0f, 1f - (t - FLARE) / cool)
    // How a blow at x scores along the bar: 1 at the heart, 0.75 at the GREAT
    // zone's edge (0.6 spots out), then down to nothing 1.8 spots further, or
    // further with Dexterity (spec.soften). Never under Dexterity's floor.
    private val greatR get() = spotR * 0.6f
    private val outerR get() = greatR + spotR * 1.8f * spec.soften
    private fun posAt(x: Float): Float {
        val d = abs(x - (barLeft + spotX * (barRight - barLeft)))
        val p = if (d <= greatR) 1f - 0.25f * d / greatR else 0.75f * (1f - (d - greatR) / (outerR - greatR))
        return max(spec.floor, p.coerceIn(0f, 1f))
    }

    // The hearth behind the anvil, above the bar: hold it to put the bar in the fire.
    private fun inFireZone(x: Float, y: Float): Boolean {
        val h = pt("hearth"); val r = abs(pt("hearthEdge").x - h.x)
        val reach = max(barHalf * 2.2f, height * 0.09f)
        return abs(x - h.x) < max(r * 2.4f, 120 * dp) && y < barY - reach - 8 * dp
    }

    override fun onTouchEvent(e: MotionEvent): Boolean {
        val m = e.actionMasked
        if (m == MotionEvent.ACTION_UP || m == MotionEvent.ACTION_POINTER_UP || m == MotionEvent.ACTION_CANCEL) {
            if (phase == Phase.FIRE && (m == MotionEvent.ACTION_CANCEL || e.getPointerId(e.actionIndex) == firePointer)) outOfFire()
            return true
        }
        if (m != MotionEvent.ACTION_DOWN && m != MotionEvent.ACTION_POINTER_DOWN) return true
        val i = e.actionIndex
        val x = e.getX(i); val y = e.getY(i)
        when (phase) {
            Phase.QUENCH, Phase.REVEAL -> if (phase == Phase.REVEAL || phaseT > 0.25f) finish()   // tapped through
            Phase.HEAT -> {
                if (inFireZone(x, y)) {   // into the fire: this blow's spot is let go
                    firePointer = e.getPointerId(i); white = 0f; queued = Float.NaN
                    phase = Phase.FIRE; phaseT = 0f
                    sound?.invoke("tap")
                    return true
                }
                // When the finger came down, not when the frame drew.
                val t = phaseT + (e.eventTime - lastUp) / 1000f
                if (t < GUARD) { if (queued.isNaN()) { queued = x; queuedY = y }; return true }   // too soon to be a reaction: held
                hammer(x, y, heatAt(t))
            }
            else -> {}
        }
        return true
    }

    private fun hammer(x: Float, y: Float, h: Float) {
        val reach = max(barHalf * 2.2f, height * 0.09f)
        val onBar = y > barY - reach && y < barY + reach && x > barLeft - 20 * dp && x < barRight + 20 * dp
        heartX = barLeft + spotX * (barRight - barLeft)
        // The spot's own flare and the bar's heat: a blow on cold steel counts for less.
        strike(x, if (onBar) barY - barHalf else y, (if (onBar) posAt(x) else spec.floor) * (0.6f + 0.4f * h) * heatWorth(barHeat))
    }

    // ForgeCraft::heatWorth: full in the working band, down to 45% at a dull red.
    private fun heatWorth(t: Float) = if (t >= HEAT_LOW) 1f else 0.45f + 0.55f * ((t - 0.3f) / (HEAT_LOW - 0.3f)).coerceIn(0f, 1f)

    // Out of the fire (let go, or burnt): back onto the anvil at the heat it reached.
    private fun outOfFire() {
        if (phase != Phase.FIRE) return
        firePointer = -1
        phase = Phase.RETURN; phaseT = 0f
    }

    private fun burn() {
        burns++
        verdict = "BURNT"; hitAcc = 0f
        heartX = Float.NaN
        sound?.invoke("anvil_dull")
        val h = pt("hearth")
        repeat(60) {
            val a = Math.PI.toFloat() * (1f + Random.nextFloat())
            val v = (200f + Random.nextFloat() * 500f) * dp / 2.2f
            sparks.add(Spark(h.x + (Random.nextFloat() - 0.5f) * 60 * dp, h.y, cos(a) * v * 0.6f, sin(a) * v, 0.8f, 0.8f, true))
        }
        if (debuggable) android.util.Log.i("FORGE", "burnt $burns")
        outOfFire()
        verdictT = 0f
    }

    private fun finish() {
        if (phase == Phase.OVER) return
        if (!hissed) { hissed = true; sound?.invoke("quench") }
        phase = Phase.OVER
        // Each burn costs the whole piece (ForgeCraft::kBurnCost).
        val k = Math.pow(BURN_COST.toDouble(), burns.toDouble()).toFloat()
        val out = FloatArray(results.size) { results[it] * k }
        post { done?.invoke(out) }
    }

    private fun strike(x: Float, y: Float, acc: Float) {
        hitAcc = acc
        hitX = x; hitY = y
        results.add(acc)
        verdictT = 0f
        // ForgeCraft::blowWork: Strength's share, by how good it was; a miss does none. Every blow cools the bar.
        if (acc > 0f) work += spec.perBlow * (0.35f + 0.65f * min(1f, acc))
        barHeat = max(0f, barHeat - spec.coolPerBlow)
        if (debuggable) android.util.Log.i("FORGE", "blow ${(acc * 100).roundToInt()} at ${x.roundToInt()} heart ${heartX.roundToInt()} heat ${(barHeat * 100).roundToInt()} work ${(worked * 100).roundToInt()}")
        val pct = (acc * 100).roundToInt()
        verdict = when {
            acc >= 0.92f -> "PERFECT"
            acc >= 0.75f -> "GREAT"
            acc >= 0.50f -> "GOOD"
            acc >= 0.25f -> "ROUGH"
            acc > 0f -> "GLANCING"
            else -> "MISS"
        } + if (acc > 0f) "  $pct%" else ""
        if (acc > 0f) {
            marks.add(((x - barLeft) / (barRight - barLeft)).coerceIn(0f, 1f))
            val n = (18 + 70 * acc).toInt()
            repeat(n) {
                // A fan off the face, most of it low and fast, some thrown high.
                val a = Math.PI.toFloat() * (1f + Random.nextFloat())
                val v = (160f + Random.nextFloat() * 620f * (0.4f + acc)) * dp / 2.2f
                val life = 0.35f + Random.nextFloat() * 0.75f
                sparks.add(Spark(x, y, cos(a) * v, sin(a) * v * (0.45f + Random.nextFloat() * 0.8f), life, life, Random.nextFloat() < 0.35f + 0.5f * acc))
            }
            repeat((4 + 8 * acc).toInt()) {
                flakes.add(Flake(x + (Random.nextFloat() - 0.5f) * 30 * dp, y, (Random.nextFloat() - 0.5f) * 160 * dp,
                    -(60 + Random.nextFloat() * 140) * dp, 1.2f, Random.nextFloat() * 6f))
            }
            shake = 7f * dp * (0.3f + acc)
            flash = 0.4f + 0.6f * acc
            punch = if (acc >= 0.92f) 1f else 0.4f * acc
        }
        phase = Phase.HIT; phaseT = 0f
        sound?.invoke(if (acc >= 0.5f) "anvil" else if (acc > 0f) "anvil_dull" else "tap")
    }

    // --- frame -----------------------------------------------------------------
    override fun onDraw(canvas: Canvas) {
        super.onDraw(canvas)
        val now = System.nanoTime()
        val dt = min(0.05f, (now - last) / 1e9f)
        last = now
        lastUp = android.os.SystemClock.uptimeMillis()
        clock += dt
        place()
        step(dt)

        canvas.save()
        if (shake > 0f) canvas.translate((Random.nextFloat() - 0.5f) * shake, (Random.nextFloat() - 0.5f) * shake)
        if (punch > 0f) { val k = 1f + 0.018f * punch; canvas.scale(k, k, hitX, hitY) }
        drawRoom(canvas)
        drawSteel(canvas)
        drawHammer(canvas)
        drawFx(canvas, dt)
        canvas.restore()
        drawVignette(canvas)
        drawHud(canvas)
        if (phase != Phase.OVER) postInvalidateOnAnimation()
    }

    // The steel's overall heat (0 black .. 1 white): out of the fire at a
    // bright orange, losing a little with every blow, gone in the quench.
    private fun bodyHeat(): Float {
        val base = barHeat
        return when (phase) {
            Phase.INTRO -> base + 0.04f * (1f - min(1f, phaseT))
            Phase.QUENCH -> base * max(0f, 1f - max(0f, phaseT - 0.55f) / 0.35f)
            Phase.REVEAL, Phase.OVER -> 0f
            else -> base
        }
    }
    private fun spotHeat(): Float = when (phase) {
        Phase.HEAT -> heat
        Phase.HIT -> max(0f, 0.7f - phaseT) / 0.7f * 0.8f
        else -> 0f
    }

    private fun step(dt: Float) {
        phaseT += dt
        verdictT += dt
        shake = max(0f, shake - 40f * dp * dt)
        flash = max(0f, flash - dt * 3.5f)
        punch = max(0f, punch - dt * 7f)
        when (phase) {
            Phase.INTRO -> if (phaseT > INTRO) { sound?.invoke("steel_down"); newSpot() }
            Phase.HEAT -> {
                barHeat = max(0f, barHeat - BAR_COOLING * dt)
                heat = heatAt(phaseT)
                if (!queued.isNaN() && phaseT >= GUARD) hammer(queued, queuedY, heat)
                else if (phaseT > FLARE && heat <= 0f) { heartX = barLeft + spotX * (barRight - barLeft); strike(heartX, barY - barHalf, 0f); verdict = "TOO COLD" }
            }
            Phase.HIT -> {
                barHeat = max(0f, barHeat - BAR_COOLING * dt)
                if (phaseT > RECOVER) {
                    // Done when the work is (and the technique's fewest blows are struck), or at its most.
                    val n = results.size
                    if ((work >= spec.work - 1e-4f && n >= spec.minBlows) || n >= spec.maxBlows) { phase = Phase.QUENCH; phaseT = 0f } else newSpot()
                }
            }
            Phase.FIRE -> {
                // Into the coals, then heating at the forge's rate; at white the clock to the burn runs.
                fireIn = min(1f, fireIn + dt / FIRE_MOVE)
                if (fireIn >= 1f) {
                    barHeat = min(1f, barHeat + spec.heatRate * dt)
                    if (barHeat >= 0.999f) { white += dt; if (white > spec.burnGrace) burn() }
                    val h = pt("hearth")
                    if (Random.nextFloat() < dt * 30f) sparks.add(Spark(h.x + (Random.nextFloat() - 0.5f) * 80 * dp, h.y, (Random.nextFloat() - 0.5f) * 80 * dp,
                        -(80 + Random.nextFloat() * 160) * dp, 0.6f, 0.6f, barHeat > 0.85f))
                }
            }
            Phase.RETURN -> {
                fireIn = max(0f, fireIn - dt / FIRE_MOVE)
                if (fireIn <= 0f) { sound?.invoke("steel_down"); newSpot() }
            }
            Phase.QUENCH -> {
                // Lifted off the anvil and into the barrel; it hisses as it goes in.
                if (phaseT >= 0.55f && !hissed) {
                    hissed = true
                    sound?.invoke("quench")
                    val w = pt("water")
                    repeat(26) { puffs.add(Puff(w.x + (Random.nextFloat() - 0.5f) * 110 * dp, w.y - Random.nextFloat() * 8 * dp, (5 + Random.nextFloat() * 8) * dp, 0.6f + Random.nextFloat() * 0.4f, (Random.nextFloat() - 0.5f) * 50 * dp)) }
                }
                if (phaseT > 0.55f && phaseT < 1.6f && Random.nextFloat() < 0.7f) {
                    val w = pt("water")
                    puffs.add(Puff(w.x + (Random.nextFloat() - 0.5f) * 80 * dp, w.y, (4 + Random.nextFloat() * 6) * dp, 0.5f + Random.nextFloat() * 0.5f, (Random.nextFloat() - 0.5f) * 40 * dp))
                }
                if (phaseT > 1.55f) { phase = Phase.REVEAL; phaseT = 0f }
            }
            Phase.REVEAL -> {
                // Out of the water, dripping, laid back on the anvil; then done.
                if (phaseT < 0.5f && Random.nextFloat() < 0.5f) {
                    val o = barOffset()
                    drips.add(Drip(barLeft + Random.nextFloat() * (barRight - barLeft) + o.x, barY + o.y, 0f, 0.6f))
                }
                if (phaseT >= 0.55f && phaseT - dt < 0.55f) sound?.invoke("steel_down")
                if (phaseT > 1.6f) finish()
            }
            Phase.OVER -> {}
        }
        // Embers off the coals, all the time.
        if (Random.nextFloat() < dt * 9f) {
            val h = pt("hearth"); val e = pt("hearthEdge")
            val r = abs(e.x - h.x)
            embers.add(Ember(h.x + (Random.nextFloat() - 0.5f) * r * 1.6f, h.y + 6 * dp, (18 + Random.nextFloat() * 30) * dp, 1.6f + Random.nextFloat() * 1.6f, Random.nextFloat() * 6f))
        }
    }

    // A smooth flicker for the fire (a few sines out of step).
    private fun flicker() = 0.55f + 0.2f * sin(clock * 7.3f) + 0.15f * sin(clock * 13.1f + 1.3f) + 0.1f * sin(clock * 23.7f + 0.4f)

    private val src = Rect(); private val dst = RectF()
    private fun drawLayer(c: Canvas, b: Bitmap, p: Paint) {
        val g = a ?: return
        src.set(0, 0, b.width, b.height)
        dst.set(ox, oy, ox + g.w * sc, oy + g.h * sc)
        c.drawBitmap(b, src, dst, p)
    }

    private fun drawRoom(c: Canvas) {
        val g = a
        if (g == null) {   // no art: a plain dark room
            fill.shader = LinearGradient(0f, 0f, 0f, height.toFloat(), Color.rgb(18, 12, 10), Color.rgb(44, 22, 12), Shader.TileMode.CLAMP)
            c.drawRect(0f, 0f, width.toFloat(), height.toFloat(), fill); fill.shader = null
            return
        }
        drawLayer(c, g.room, img)
        // The coals breathe.
        add.colorFilter = null
        val stoked = if (phase == Phase.FIRE || phase == Phase.RETURN) fireIn else 0f
        // When the bar has gone cold, the coals call (a slow pulse).
        val call = if (phase == Phase.HEAT && barHeat < HEAT_LOW) 0.25f * (0.5f + 0.5f * sin(clock * 5f)) else 0f
        add.alpha = (255 * min(1f, 0.18f * flicker() + 0.45f * stoked + call)).toInt().coerceIn(0, 255)
        drawLayer(c, g.hearth, add)
        // The hot bar lights the anvil, horn and stump in its own colour.
        val away = if (phase == Phase.QUENCH || phase == Phase.OVER) min(1f, phaseT / 0.4f) else 0f
        val k = (glowOf(bodyHeat(), spotHeat()) + flash * 0.6f) * (1f - away) * (1f - fireIn)   // not while it's in the coals
        if (k > 0.01f) {
            val col = heatColour(max(bodyHeat(), spotHeat() * 0.9f))
            add.colorFilter = LightingColorFilter(col, 0)
            add.alpha = (255 * min(1f, k)).toInt()
            drawLayer(c, g.barLight, add)
            add.colorFilter = null
        }
    }

    // How much light hot steel throws: none below a dull red, a lot at white.
    private fun glowOf(body: Float, spot: Float): Float {
        fun g(t: Float) = ((t - 0.3f) / 0.7f).coerceIn(0f, 1f).let { it * it }
        return g(body) * 0.9f + g(spot) * 0.5f
    }

    // Steel by its heat: black-grey, blood red, cherry, orange, yellow, white.
    private val heatStops = floatArrayOf(0f, 0.25f, 0.42f, 0.58f, 0.72f, 0.86f, 1f)
    private val heatCols = intArrayOf(Color.rgb(58, 57, 60), Color.rgb(70, 22, 14), Color.rgb(150, 26, 10), Color.rgb(215, 58, 12),
        Color.rgb(255, 118, 26), Color.rgb(255, 196, 84), Color.rgb(255, 250, 222))
    private fun heatColour(t: Float): Int {
        val x = t.coerceIn(0f, 1f)
        var i = 0
        while (i < heatStops.size - 2 && x > heatStops[i + 1]) i++
        val f = ((x - heatStops[i]) / (heatStops[i + 1] - heatStops[i])).coerceIn(0f, 1f)
        val a0 = heatCols[i]; val b0 = heatCols[i + 1]
        return Color.rgb((Color.red(a0) + (Color.red(b0) - Color.red(a0)) * f).toInt(),
            (Color.green(a0) + (Color.green(b0) - Color.green(a0)) * f).toInt(),
            (Color.blue(a0) + (Color.blue(b0) - Color.blue(a0)) * f).toInt())
    }
    private fun scaleRgb(c: Int, k: Float) = Color.rgb((Color.red(c) * k).toInt().coerceIn(0, 255), (Color.green(c) * k).toInt().coerceIn(0, 255), (Color.blue(c) * k).toInt().coerceIn(0, 255))

    // Where the bar is this frame: carried in by the tongs, then (the quench)
    // lifted off toward the barrel and dipped.
    private fun barOffset(): PointF {
        return when (phase) {
            Phase.INTRO -> {
                val k = min(1f, phaseT / (INTRO * 0.85f)); val e = 1f - (1f - k) * (1f - k)
                PointF((1f - e) * (-width * 0.55f), (1f - e) * (-height * 0.12f) - sin(e * Math.PI.toFloat()) * height * 0.05f)
            }
            Phase.FIRE, Phase.RETURN -> {
                // Lifted back over the anvil into the coals (a little smaller: they're further off).
                val h = pt("hearth")
                val mid = PointF((barLeft + barRight) / 2f, barY)
                val e = fireIn * fireIn * (3 - 2 * fireIn)
                val lift = sin(e * Math.PI.toFloat()) * height * 0.06f
                PointF((h.x - mid.x) * e, (h.y + 26 * dp - mid.y) * e - lift)
            }
            Phase.REVEAL -> {
                val w = pt("water")
                val mid = PointF((barLeft + barRight) / 2f, barY)
                val k = min(1f, phaseT / 0.55f); val e = 1f - k * k * (3 - 2 * k)
                val lift = sin((1f - e) * Math.PI.toFloat()) * height * 0.10f
                PointF((w.x - mid.x) * e, (w.y - mid.y - height * 0.02f) * e - lift)
            }
            Phase.QUENCH -> {
                val w = pt("water")
                val mid = PointF((barLeft + barRight) / 2f, barY)
                val k = min(1f, phaseT / 0.55f); val e = k * k * (3 - 2 * k)
                val lift = sin(e * Math.PI.toFloat()) * height * 0.10f
                val dip = if (phaseT > 0.55f) min(1f, (phaseT - 0.55f) / 0.25f) * height * 0.06f else 0f
                PointF((w.x - mid.x) * e, (w.y - mid.y - height * 0.02f) * e - lift + dip)
            }
            else -> PointF(0f, 0f)
        }
    }

    private fun drawSteel(c: Canvas) {
        val off = barOffset()
        val l = barLeft; val r = barRight
        val y = barY; val hh = barHalf; val d = barDepth
        c.save()
        // Lifted, swung over the barrel and tipped in point first (and back
        // out again cold): cut off at the water while it's in.
        if ((phase == Phase.QUENCH && phaseT > 0.45f) || (phase == Phase.REVEAL && phaseT < 0.3f)) {
            val w = pt("water")
            c.clipRect(0f, 0f, width.toFloat(), w.y + 2 * dp)
        }
        c.translate(off.x, off.y)
        if (phase == Phase.FIRE || phase == Phase.RETURN) {
            val e = fireIn * fireIn * (3 - 2 * fireIn)
            c.scale(1f - 0.45f * e, 1f - 0.45f * e, (l + r) / 2f, y)
        }
        if (phase == Phase.QUENCH || phase == Phase.REVEAL) {
            val k = min(1f, phaseT / 0.55f)
            val e = if (phase == Phase.REVEAL) 1f - k * k * (3 - 2 * k) else k * k * (3 - 2 * k)
            val mid = (l + r) / 2f
            c.rotate(38f * e, mid + (r - l) * 0.15f, y)
            c.scale(1f - 0.2f * e, 1f - 0.1f * e, mid, y)
        }
        // The blade draws out to a point on the right as it's worked.
        val tip = hh * (1.0f + 1.6f * worked)
        val top = Path().apply {   // the top face, seen from above at an angle
            moveTo(l, y - hh - d); lineTo(r - tip, y - hh - d); lineTo(r, y - hh * 0.35f - d * 0.5f); lineTo(r - tip, y - hh); lineTo(l, y - hh); close()
        }
        val front = Path().apply {
            moveTo(l, y - hh); lineTo(r - tip, y - hh); lineTo(r, y - hh * 0.35f - d * 0.5f); lineTo(r - tip, y + hh); lineTo(l, y + hh); close()
        }
        // Its heat along its length: the body's, with the hot spot's flare.
        val n = 28
        val cols = IntArray(n); val pos = FloatArray(n)
        val bh = bodyHeat(); val sh = spotHeat()
        val sw = (spotR * 1.5f / max(1f, r - l))
        for (i in 0 until n) {
            val t = i / (n - 1f)
            pos[i] = t
            val g = exp(-((t - spotX) * (t - spotX)) / (2 * sw * sw))
            val ends = 1f - 0.12f * (1f - min(t, 1f - t) * 2f)   // the ends cool first
            cols[i] = heatColour(max(bh * ends, sh * g * (0.75f + 0.25f * sh) + bh * ends * (1 - g)))
        }
        fill.shader = LinearGradient(l, 0f, r, 0f, cols, pos, Shader.TileMode.CLAMP)
        c.drawPath(top, fill)
        fill.shader = LinearGradient(l, 0f, r, 0f, IntArray(n) { scaleRgb(cols[it], 0.62f) }, pos, Shader.TileMode.CLAMP)
        c.drawPath(front, fill)
        fill.shader = null
        // Scale on the surface, and the marks of every blow so far (a
        // darker, cooler dent where the face of the hammer came down).
        scalePaint.alpha = (255 * (0.55f + 0.45f * (1f - bh))).toInt().coerceIn(0, 255)
        c.drawPath(top, scalePaint); c.drawPath(front, scalePaint)
        val whole = Path(top).apply { op(front, Path.Op.UNION) }
        c.save()
        c.clipPath(whole)
        for (m in marks) {
            val mx = l + m * (r - l)
            fill.shader = RadialGradient(mx, y - hh - d * 0.5f, spotR * 0.6f, intArrayOf(Color.argb(60, 30, 8, 0), Color.TRANSPARENT), null, Shader.TileMode.CLAMP)
            c.drawOval(mx - spotR * 0.6f, y - hh - d, mx + spotR * 0.6f, y - hh, fill)
        }
        fill.shader = null
        c.restore()
        // The edge catching the light.
        stroke.strokeWidth = 1.2f * dp
        stroke.color = heatColour(min(1f, bh + 0.12f)); stroke.alpha = 200
        c.drawLine(l, y - hh, r - tip, y - hh, stroke)
        stroke.alpha = 255
        // Cold, it's steel: a cool grey with a hint of temper colour, and the
        // light running down the blade once it's back on the anvil.
        if (phase == Phase.REVEAL || phase == Phase.OVER) {
            c.save()
            c.clipPath(whole)
            fill.shader = LinearGradient(0f, y - hh - d, 0f, y + hh, intArrayOf(Color.rgb(150, 154, 162), Color.rgb(96, 98, 106), Color.rgb(52, 52, 58)),
                floatArrayOf(0f, 0.4f, 1f), Shader.TileMode.CLAMP)
            fill.alpha = 235
            c.drawRect(l - 4 * dp, y - hh - d - 4 * dp, r + 4 * dp, y + hh + 4 * dp, fill)
            fill.shader = LinearGradient(l, 0f, r, 0f, intArrayOf(Color.argb(60, 200, 160, 90), Color.argb(0, 0, 0, 0), Color.argb(50, 90, 110, 200)),
                floatArrayOf(0f, 0.5f, 1f), Shader.TileMode.CLAMP)
            c.drawRect(l - 4 * dp, y - hh - d - 4 * dp, r + 4 * dp, y + hh + 4 * dp, fill)
            fill.shader = null
            fill.alpha = 255
            scalePaint.alpha = 140
            c.drawPath(whole, scalePaint)
            val t = ((phaseT - 0.6f) / 0.8f)
            if (phase == Phase.REVEAL && t > 0f && t < 1.2f) {
                val sx = l - 40 * dp + (r - l + 80 * dp) * t
                add.shader = LinearGradient(sx - 36 * dp, 0f, sx + 36 * dp, 0f, intArrayOf(Color.TRANSPARENT, Color.argb(230, 255, 252, 240), Color.TRANSPARENT),
                    null, Shader.TileMode.CLAMP)
                c.drawRect(l - 4 * dp, y - hh - d - 4 * dp, r + 4 * dp, y + hh + 4 * dp, add)
                add.shader = null
            }
            c.restore()
        }
        // Bloom: hot steel bleeds light past its edges.
        val glow = glowOf(bh, 0f)
        if (glow > 0.01f) {
            val col = heatColour(bh)
            bloom.color = col
            bloom.alpha = (150 * glow).toInt().coerceIn(0, 255)
            c.drawPath(whole, bloom)
            c.save()
            val cx = (l + r) / 2f
            c.scale(1f, 0.35f, cx, y)
            add.shader = RadialGradient(cx, y, (r - l) * 0.75f, intArrayOf(Color.argb((90 * glow).toInt(), Color.red(col), Color.green(col), Color.blue(col)), Color.TRANSPARENT), null, Shader.TileMode.CLAMP)
            c.drawCircle(cx, y, (r - l) * 0.75f, add)
            add.shader = null
            c.restore()
        }
        // The hot spot: the steel itself flaring white, inside the bar, with
        // its light spilling out round it.
        if (phase == Phase.HEAT || phase == Phase.HIT) {
            val sx = l + spotX * (r - l)
            val k = if (phase == Phase.HEAT) heat else max(0f, 0.45f - phaseT) / 0.45f * 0.8f
            if (k > 0.01f) {
                val rr = spotR * (1.6f + 0.4f * sin(phaseT * 18f) * k)
                add.shader = RadialGradient(sx, y - hh, rr * 2.4f,
                    intArrayOf(Color.argb((170 * k).toInt(), 255, 220, 140), Color.argb((90 * k).toInt(), 255, 120, 30), Color.TRANSPARENT),
                    floatArrayOf(0f, 0.35f, 1f), Shader.TileMode.CLAMP)
                c.drawCircle(sx, y - hh, rr * 2.4f, add)
                add.shader = null
                c.save()
                c.clipPath(whole)
                // Along the bar it's the scoring itself: solid white-hot out to
                // the GREAT zone's edge, fading to nothing where a blow scores
                // nothing (further with Dexterity). Its colour is the heat a blow would strike at.
                val reach = outerR
                val g = greatR / (2 * reach); val mid = (greatR + (reach - greatR) * 0.5f) / (2 * reach)
                val hot = heatColour(0.72f + 0.28f * k)
                val core = Color.argb((255 * min(1f, k * 1.3f)).toInt(), Color.red(hot), Color.green(hot), Color.blue(hot))
                val edge = Color.argb((150 * k).toInt(), 255, 150, 50)
                fill.shader = LinearGradient(sx - reach, 0f, sx + reach, 0f,
                    intArrayOf(Color.TRANSPARENT, edge, core, core, edge, Color.TRANSPARENT),
                    floatArrayOf(0f, 0.5f - mid, 0.5f - g, 0.5f + g, 0.5f + mid, 1f), Shader.TileMode.CLAMP)
                c.drawRect(sx - reach, y - hh - d - 2 * dp, sx + reach, y + hh + 2 * dp, fill)
                fill.shader = null
                c.restore()
                bloom.color = hot; bloom.alpha = (200 * k).toInt()
                c.drawOval(sx - greatR, y - hh - d, sx + greatR, y + hh, bloom)
            }
        }
        // The tongs on its left end, moving with it.
        a?.let { g ->
            val at = px(g.tongsAt.x, g.tongsAt.y)
            val jaw = pt("jaw")
            // Rendered on the unworked bar's end; the bar's end doesn't move, so neither do they.
            dst.set(at.x, at.y, at.x + g.tongs.width * sc, at.y + g.tongs.height * sc)
            c.drawBitmap(g.tongs, null, dst, img)
            if (bh > 0.3f) {   // the jaws glow a little where they hold it
                add.shader = RadialGradient(jaw.x, jaw.y, 16 * dp, intArrayOf(Color.argb((90 * glowOf(bh, 0f)).toInt(), 255, 120, 40), Color.TRANSPARENT), null, Shader.TileMode.CLAMP)
                c.drawCircle(jaw.x, jaw.y, 16 * dp, add); add.shader = null
            }
        }
        c.restore()
    }

    private val hammerM = Matrix()
    private fun drawHammer(c: Canvas) {
        val g = a ?: return
        if (phase == Phase.INTRO || phase == Phase.QUENCH || phase == Phase.REVEAL || phase == Phase.OVER) return
        if (phase == Phase.FIRE || phase == Phase.RETURN) return
        // Raised over the steel while it heats; down in 0.08 s on the blow,
        // a moment on the bar, back up.
        val hitP = pt("hit"); val grip = pt("grip")
        val targetX: Float
        val raise: Float
        if (phase == Phase.HIT) {
            val t = phaseT
            raise = if (t < 0.06f) 1f - t / 0.06f else if (t < 0.16f) 0f else min(1f, (t - 0.16f) / (RECOVER - 0.18f))
            targetX = hitX
        } else {
            raise = 1f + 0.04f * sin(clock * 3f)
            val sx = barLeft + spotX * (barRight - barLeft)
            targetX = hitX + (sx - hitX) * min(1f, phaseT * 4f)
        }
        val dx = targetX - hitP.x
        val ang = 52f * raise
        val at = px(g.hammerAt.x, g.hammerAt.y)
        hammerM.reset()
        hammerM.setScale(sc, sc)
        hammerM.postTranslate(at.x + dx, at.y)
        hammerM.postRotate(ang, grip.x + dx, grip.y)
        c.drawBitmap(g.hammer, hammerM, img)
    }

    private fun drawFx(c: Canvas, dt: Float) {
        // Sparks: white-hot streaks cooling to orange, bouncing off the face.
        val g = 1100f * dp / 2.5f
        val faceY = barY + barHalf
        stroke.strokeWidth = 1.8f * dp
        val it = sparks.iterator()
        while (it.hasNext()) {
            val s = it.next()
            s.life -= dt
            if (s.life <= 0f) { it.remove(); continue }
            s.vy += g * dt; s.x += s.vx * dt; s.y += s.vy * dt
            if (s.vy > 0 && s.y > faceY && s.x > barLeft - 40 * dp && s.x < barRight + 40 * dp && s.y < faceY + 12 * dp) { s.vy = -s.vy * 0.3f; s.vx *= 0.7f }
            val k = s.life / s.max
            val col = if (s.hot) heatColour(0.75f + 0.25f * k) else heatColour(0.6f + 0.3f * k)
            stroke.color = col
            stroke.alpha = (255 * min(1f, k * 2f)).toInt()
            stroke.blendMode = BlendMode.PLUS
            val tail = 0.018f
            c.drawLine(s.x, s.y, s.x - s.vx * tail, s.y - s.vy * tail, stroke)
        }
        stroke.blendMode = null
        stroke.alpha = 255
        // Scale knocked off: dark flakes tumbling down.
        val fi = flakes.iterator()
        while (fi.hasNext()) {
            val f = fi.next()
            f.life -= dt
            if (f.life <= 0f) { fi.remove(); continue }
            f.vy += g * 0.8f * dt; f.x += f.vx * dt; f.y += f.vy * dt; f.spin += dt * 9f
            fill.color = Color.argb((200 * min(1f, f.life * 2f)).toInt(), 40, 34, 30)
            val s = (1.5f + abs(sin(f.spin)) * 2f) * dp
            c.drawRect(f.x - s, f.y - 1.2f * dp, f.x + s, f.y + 1.2f * dp, fill)
        }
        // The blow's own flash.
        if (flash > 0f) {
            val r = 120 * dp * (0.6f + flash)
            add.shader = RadialGradient(hitX, hitY, r, intArrayOf(Color.argb((200 * flash).toInt(), 255, 236, 190), Color.argb((60 * flash).toInt(), 255, 140, 50), Color.TRANSPARENT),
                floatArrayOf(0f, 0.3f, 1f), Shader.TileMode.CLAMP)
            c.drawCircle(hitX, hitY, r, add)
            add.shader = null
        }
        // After a blow: where the heart was (a white tick) against where the
        // hammer came down (the blow's colour), joined, for a moment.
        if (phase == Phase.HIT && phaseT < RECOVER && !heartX.isNaN()) {
            val a = (1f - phaseT / RECOVER).coerceIn(0f, 1f)
            val ty = barY - barHalf - barDepth - 6 * dp
            val al = (255 * a).toInt()
            // The heart: a bright steel pin. The blow: a gold pin with its colour inlaid, joined by a fine wire.
            if (hitAcc > 0f && abs(hitX - heartX) > 2 * dp)
                UiKit.metalLine(c, heartX, ty - 8 * dp, hitX, ty - 8 * dp, 1.8f * dp, UiKit.Metal.STEEL, al * 3 / 4)
            val heart = Path().apply { moveTo(heartX, ty - 16 * dp); lineTo(heartX, ty) }
            UiKit.metalPath(c, heart, 4f * dp, UiKit.Metal.STEEL, al)
            UiKit.enamel(c, heart, Color.rgb(255, 250, 230), 1.8f * dp, al)   // white-hot, so it reads against the dark forge
            if (hitAcc > 0f && abs(hitX - heartX) > 2 * dp) {
                val pin = Path().apply { moveTo(hitX, ty - 16 * dp); lineTo(hitX, ty) }
                UiKit.metalPath(c, pin, 4f * dp, UiKit.Metal.GOLD, al)
                UiKit.enamel(c, pin, if (hitAcc >= 0.5f) Color.rgb(240, 160, 60) else Color.rgb(220, 90, 70), 1.6f * dp, (230 * a).toInt())
            }
        }
        // Embers rising from the hearth.
        val ei = embers.iterator()
        while (ei.hasNext()) {
            val e = ei.next()
            e.life -= dt
            if (e.life <= 0f || e.y < 0) { ei.remove(); continue }
            e.y -= e.vy * dt
            val x = e.x + sin(clock * 2.2f + e.phase) * 6 * dp
            add.color = Color.rgb(255, 120 + (60 * sin(e.phase)).toInt(), 30)
            add.alpha = (230 * min(1f, e.life)).toInt().coerceIn(0, 255)
            c.drawCircle(x, e.y, 1.4f * dp, add)
        }
        add.alpha = 255
        // Water dripping off the bar.
        val di = drips.iterator()
        while (di.hasNext()) {
            val q = di.next()
            q.life -= dt
            if (q.life <= 0f) { di.remove(); continue }
            q.vy += g * dt; q.y += q.vy * dt
            fill.color = Color.argb((180 * min(1f, q.life * 3f)).toInt(), 190, 205, 220)
            c.drawOval(q.x - 1.4f * dp, q.y - 2.6f * dp, q.x + 1.4f * dp, q.y + 2.6f * dp, fill)
        }
        // Steam off the quench.
        val pi = puffs.iterator()
        while (pi.hasNext()) {
            val p = pi.next()
            p.life -= dt * 0.55f
            if (p.life <= 0f) { pi.remove(); continue }
            p.r += 30f * dp * dt; p.y -= 85f * dp * dt; p.x += (p.drift + sin(clock * 3f + p.y * 0.05f) * 20 * dp) * dt
            fill.shader = RadialGradient(p.x, p.y, p.r, intArrayOf(Color.argb((70 * p.life).toInt(), 214, 214, 220), Color.argb((25 * p.life).toInt(), 200, 200, 210), Color.TRANSPARENT), floatArrayOf(0f, 0.5f, 1f), Shader.TileMode.CLAMP)
            c.drawCircle(p.x, p.y, p.r, fill)
            fill.shader = null
        }
    }

    private fun drawVignette(c: Canvas) {
        val w = width.toFloat(); val h = height.toFloat()
        fill.shader = RadialGradient(w / 2, h * 0.55f, sqrt(w * w + h * h) * 0.55f, intArrayOf(Color.TRANSPARENT, Color.TRANSPARENT, Color.argb(170, 0, 0, 0)),
            floatArrayOf(0f, 0.55f, 1f), Shader.TileMode.CLAMP)
        c.drawRect(0f, 0f, w, h, fill)
        // A dark band under the words at the top.
        fill.shader = LinearGradient(0f, 0f, 0f, 110 * dp, Color.argb(170, 0, 0, 0), Color.TRANSPARENT, Shader.TileMode.CLAMP)
        c.drawRect(0f, 0f, w, 110 * dp, fill)
        fill.shader = null
    }

    private fun drawHud(c: Canvas) {
        val w = width.toFloat()
        text.color = Color.rgb(0xF4, 0xDD, 0xA0)
        text.textSize = 20f * dp
        text.letterSpacing = 0.08f
        c.drawText(title.uppercase(), w / 2, 36f * dp, text)
        text.letterSpacing = 0f
        text.textSize = 13f * dp
        val cold = barHeat < HEAT_LOW
        text.color = Color.rgb(0xED, 0xE6, 0xD6)
        val line = when (phase) {
            Phase.INTRO -> "The steel comes out of the fire..."
            Phase.FIRE -> if (barHeat >= 0.999f) "White hot! Let go before it burns" else if (fireIn < 1f) "Into the coals..." else "Heating. Let go to take it out"
            Phase.RETURN -> "Back on the anvil."
            Phase.QUENCH -> "Into the quench.  (Tap to go on)"
            Phase.REVEAL, Phase.OVER -> "Quenched.  (Tap to go on)"
            else -> if (cold) { text.color = Color.rgb(255, 150, 110); "The steel's cooling: hold the fire behind the anvil to heat it" }
                    else "Blow ${results.size + if (phase == Phase.HEAT) 1 else 0}  ·  Tap the white-hot heart  ·  Hold the fire to reheat"
        }
        c.drawText(line, w / 2, 60f * dp, text)
        // Blows struck so far, bright for good ones.
        val dotsY = 80f * dp
        val n = results.size
        val gap = min(22f * dp, w * 0.5f / max(1, n))
        for (i in 0 until n) {
            val x = w / 2 + (i - (n - 1) / 2f) * gap
            val av = results[i]
            val col = when {
                av >= 0.92f -> Color.rgb(255, 240, 170)
                av >= 0.5f -> Color.rgb(240, 150, 50)
                av > 0f -> Color.rgb(160, 50, 30)
                else -> Color.rgb(70, 60, 60)
            }
            if (av >= 0.5f) {
                add.shader = RadialGradient(x, dotsY, 12f * dp, intArrayOf(Color.argb(160, Color.red(col), Color.green(col), Color.blue(col)), Color.TRANSPARENT), null, Shader.TileMode.CLAMP)
                c.drawCircle(x, dotsY, 12f * dp, add); add.shader = null
            }
            // Each blow's mark: a gold star for a perfect one, a gold stud for a good one, a ruby for a poor one,
            // dull steel for a miss.
            UiKit.drawSprite(c, context, when {
                av >= 0.92f -> R.drawable.ui_star
                av >= 0.5f -> R.drawable.ui_stud_gold
                av > 0f -> R.drawable.ui_gem_red
                else -> R.drawable.ui_stud_steel
            }, x, dotsY, (if (av >= 0.92f) 15f else 12f) * dp)
        }
        // The bar's heat and the work done, side by side under them.
        if (phase != Phase.REVEAL && phase != Phase.OVER) {
            val sw = min(170f * dp, w * 0.22f); val sy = 100f * dp
            drawHeatStrip(c, w / 2 - 12 * dp - sw, sy, sw)
            drawWorkStrip(c, w / 2 + 12 * dp, sy, sw)
        }
        // Over the hearth when the steel's gone cold: where to hold.
        if (phase == Phase.HEAT && cold) {
            val h = pt("hearth")
            text.textSize = 15f * dp
            text.color = Color.rgb(255, 190, 120)
            text.alpha = (150 + 105 * (0.5f + 0.5f * sin(clock * 5f))).toInt()
            c.drawText("HOLD HERE TO HEAT", h.x, max(h.y + 70 * dp, 150 * dp), text)
            text.alpha = 255
        }
        // The blow's verdict, rising.
        if (verdictT < 1.3f && phase != Phase.REVEAL && phase != Phase.OVER && verdict.isNotEmpty()) {
            val t = verdictT
            val pop = 1f + 0.35f * max(0f, 1f - t / 0.15f)
            text.textSize = (if (hitAcc >= 0.92f) 32f else 25f) * dp * pop
            text.color = when {
                verdict == "BURNT" -> Color.rgb(255, 90, 60)
                hitAcc >= 0.92f -> Color.rgb(255, 236, 150)
                hitAcc >= 0.5f -> Color.rgb(240, 170, 80)
                else -> Color.rgb(220, 110, 90)
            }
            text.alpha = (255 * (1f - min(1f, t / 1.3f))).toInt().coerceIn(0, 255)
            c.drawText(verdict, w / 2, max(height * 0.46f, 175 * dp) - t * 30f * dp, text)
            text.alpha = 255
        }
        if (phase == Phase.QUENCH || phase == Phase.REVEAL || phase == Phase.OVER) {
            val k = Math.pow(BURN_COST.toDouble(), burns.toDouble()).toFloat()
            val avg = if (results.isEmpty()) 0f else results.average().toFloat() * k
            text.textSize = 16f * dp
            text.color = Color.rgb(0xF4, 0xDD, 0xA0)
            c.drawText("Your blows: ${(avg * 100).roundToInt()}% of perfect" + (if (burns > 0) "  (burnt ${if (burns > 1) "$burns times" else "once"})" else ""), w / 2, height * 0.30f, text)
        }
    }

    // A strip of glowing steel, black to white, the working band marked in
    // gold and the bar's heat as a bright notch; a red end past the band.
    private val stripR = RectF()
    private fun trough(c: Canvas, x: Float, y: Float, sw: Float, sh: Float) {
        // The kit's recessed steel track with its gold lip (ui_bar_trough), as the HUD's bars use.
        stripR.set(x - 3 * dp, y - 3 * dp, x + sw + 3 * dp, y + sh + 3 * dp)
        UiKit.drawBox(c, context, R.drawable.ui_bar_trough, stripR.left, stripR.top, stripR.right, stripR.bottom)
    }
    private fun stripLabel(c: Canvas, s: String, x: Float, y: Float) {
        text.textSize = 10f * dp; text.letterSpacing = 0.15f
        text.color = Color.rgb(0xF4, 0xDD, 0xA0)
        c.drawText(s, x, y, text)
        text.letterSpacing = 0f
    }
    private fun drawHeatStrip(c: Canvas, x: Float, y: Float, sw: Float) {
        val sh = 8f * dp
        trough(c, x, y, sw, sh)
        val n = 12
        fill.shader = LinearGradient(x, 0f, x + sw, 0f, IntArray(n) { heatColour(it / (n - 1f)) }, null, Shader.TileMode.CLAMP)
        c.drawRoundRect(x, y, x + sw, y + sh, 3 * dp, 3 * dp, fill); fill.shader = null
        // Dim what's outside the working band.
        fill.color = Color.argb(120, 0, 0, 0)
        c.drawRect(x, y, x + sw * HEAT_LOW, y + sh, fill)
        // The working band's ends: raised gold pins.
        for (b in floatArrayOf(HEAT_LOW, HEAT_HIGH)) UiKit.metalLine(c, x + sw * b, y - 3 * dp, x + sw * b, y + sh + 3 * dp, 2.6f * dp)
        // The bar's heat.
        val hx = x + sw * bodyHeat().coerceIn(0f, 1f)
        val col = heatColour(bodyHeat())
        add.shader = RadialGradient(hx, y + sh / 2, 12 * dp, intArrayOf(Color.argb(220, Color.red(col), Color.green(col), Color.blue(col)), Color.TRANSPARENT), null, Shader.TileMode.CLAMP)
        c.drawCircle(hx, y + sh / 2, 12 * dp, add); add.shader = null
        // The bar's heat: a bright steel needle standing over the strip.
        UiKit.metalLine(c, hx, y - 5 * dp, hx, y + sh + 5 * dp, 3.4f * dp, UiKit.Metal.STEEL)
        stripLabel(c, if (phase == Phase.FIRE && barHeat >= 0.999f) "HEAT  -  WHITE: LET GO" else "HEAT", x + sw / 2, y + sh + 16 * dp)
    }
    private fun drawWorkStrip(c: Canvas, x: Float, y: Float, sw: Float) {
        val sh = 8f * dp
        trough(c, x, y, sw, sh)
        val k = worked
        if (k > 0f) {
            fill.shader = LinearGradient(x, 0f, x + sw, 0f, Color.rgb(170, 110, 40), Color.rgb(255, 226, 140), Shader.TileMode.CLAMP)
            c.drawRoundRect(x, y, x + sw * k, y + sh, 3 * dp, 3 * dp, fill); fill.shader = null
        }
        stripLabel(c, "WORK  ${(k * 100).roundToInt()}%", x + sw / 2, y + sh + 16 * dp)
    }
}
