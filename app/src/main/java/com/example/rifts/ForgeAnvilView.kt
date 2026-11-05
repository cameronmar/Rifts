package com.example.rifts

import android.content.Context
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.LinearGradient
import android.graphics.Paint
import android.graphics.Path
import android.graphics.RadialGradient
import android.graphics.Shader
import android.view.MotionEvent
import android.view.View
import kotlin.math.abs
import kotlin.math.cos
import kotlin.math.max
import kotlin.math.min
import kotlin.math.roundToInt
import kotlin.math.sin
import kotlin.random.Random

// The anvil: the strike minigame. Tongs bring the hot steel onto the anvil;
// each blow, one part of it flares white-hot and starts to cool. Tap that
// heart of the heat: the closer to its centre (and the hotter it still is),
// the better the blow. Every blow says how close it was. After the last, the
// steel is quenched and `done` gets each blow's accuracy (0..1).
//
// spot: the hot spot's size (1 = plain forging, smaller for the harder
// techniques); cool: seconds it stays hot.
class ForgeAnvilView(context: Context) : View(context) {
    private val dp = resources.displayMetrics.density
    private var strikes = 3
    private var spot = 1f
    private var cool = 1.7f
    private var title = ""
    private var done: ((FloatArray) -> Unit)? = null
    var sound: ((String) -> Unit)? = null   // "steel_down", "anvil", "anvil_dull", "quench" (Sfx)

    private enum class Phase { INTRO, HEAT, HIT, QUENCH, OVER }
    private var phase = Phase.OVER
    private var phaseT = 0f
    private var last = 0L
    private val results = ArrayList<Float>()
    private var spotX = 0.5f          // along the bar, 0..1
    private var heat = 0f
    private var hitX = 0f; private var hitY = 0f
    private var hitAcc = 0f
    private var verdict = ""
    private var shake = 0f

    private class Spark(var x: Float, var y: Float, var vx: Float, var vy: Float, var life: Float, val hot: Boolean)
    private val sparks = ArrayList<Spark>()
    private class Puff(var x: Float, var y: Float, var r: Float, var life: Float)
    private val puffs = ArrayList<Puff>()

    private val fill = Paint(Paint.ANTI_ALIAS_FLAG)
    private val stroke = Paint(Paint.ANTI_ALIAS_FLAG).apply { style = Paint.Style.STROKE }
    private val text = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        textAlign = Paint.Align.CENTER
        setShadowLayer(6f, 0f, 2f, Color.BLACK)
    }

    fun start(title: String, strikes: Int, spot: Float, cool: Float, done: (FloatArray) -> Unit) {
        this.title = title
        this.strikes = strikes.coerceIn(1, 8)
        this.spot = spot.coerceIn(0.4f, 1.5f)
        this.cool = cool.coerceIn(0.6f, 3f)
        this.done = done
        results.clear(); sparks.clear(); puffs.clear()
        verdict = ""
        phase = Phase.INTRO; phaseT = 0f
        last = System.nanoTime()
        visibility = VISIBLE
        postInvalidateOnAnimation()
    }

    // --- Layout -----------------------------------------------------------
    private val anvilTop get() = height * 0.60f
    private val barLeft get() = width * 0.30f
    private val barRight get() = width * 0.70f
    private val barH get() = (height * 0.055f) * (1f - 0.07f * results.size)   // drawn out thinner with each blow
    private val barY get() = anvilTop - barH / 2f - 2f * dp
    private val spotR get() = (barRight - barLeft) * 0.07f * spot

    private fun newSpot() {
        spotX = 0.12f + Random.nextFloat() * 0.70f
        heat = 0f
        phase = Phase.HEAT; phaseT = 0f
    }

    override fun onTouchEvent(e: MotionEvent): Boolean {
        if (e.action != MotionEvent.ACTION_DOWN) return true
        if (phase != Phase.HEAT || phaseT < 0.15f) return true
        val sx = barLeft + spotX * (barRight - barLeft)
        val onBar = e.y > barY - barH * 2.2f && e.y < barY + barH * 2.2f && e.x > barLeft - 20 * dp && e.x < barRight + 20 * dp
        val pos = if (onBar) (1f - abs(e.x - sx) / (spotR * 2.4f)).coerceIn(0f, 1f) else 0f
        strike(e.x, if (onBar) barY else e.y, pos * (0.6f + 0.4f * heat))
        return true
    }

    private fun strike(x: Float, y: Float, acc: Float) {
        hitAcc = acc
        hitX = x; hitY = y
        results.add(acc)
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
            val n = (12 + 40 * acc).toInt()
            repeat(n) {
                val a = Random.nextFloat() * Math.PI.toFloat() + Math.PI.toFloat()   // upward fan
                val v = (180f + Random.nextFloat() * 520f * (0.4f + acc)) * dp / 2.5f
                sparks.add(Spark(x, y, cos(a) * v, sin(a) * v, 0.35f + Random.nextFloat() * 0.5f, Random.nextFloat() < acc))
            }
            shake = 6f * dp * (0.3f + acc)
        }
        phase = Phase.HIT; phaseT = 0f
        sound?.invoke(if (acc >= 0.5f) "anvil" else if (acc > 0f) "anvil_dull" else "tap")
    }

    // --- Frame -------------------------------------------------------------
    override fun onDraw(canvas: Canvas) {
        super.onDraw(canvas)
        val now = System.nanoTime()
        val dt = min(0.05f, (now - last) / 1e9f)
        last = now
        step(dt)

        canvas.save()
        if (shake > 0f) canvas.translate((Random.nextFloat() - 0.5f) * shake, (Random.nextFloat() - 0.5f) * shake)
        drawSmithy(canvas)
        drawAnvil(canvas)
        drawSteel(canvas)
        drawHammer(canvas)
        drawFx(canvas, dt)
        canvas.restore()
        drawHud(canvas)
        if (phase != Phase.OVER) postInvalidateOnAnimation()
    }

    private fun step(dt: Float) {
        phaseT += dt
        shake = max(0f, shake - 40f * dp * dt)
        when (phase) {
            Phase.INTRO -> if (phaseT > 1.1f) { sound?.invoke("steel_down"); newSpot() }
            Phase.HEAT -> {
                // Flares up fast, then cools over `cool` seconds.
                heat = if (phaseT < 0.25f) phaseT / 0.25f else max(0f, 1f - (phaseT - 0.25f) / cool)
                if (phaseT > 0.25f && heat <= 0f) { strike(barLeft + spotX * (barRight - barLeft), barY, 0f); verdict = "TOO COLD" }
            }
            Phase.HIT -> if (phaseT > 0.7f) {
                if (results.size >= strikes) { phase = Phase.QUENCH; phaseT = 0f; sound?.invoke("quench") } else newSpot()
            }
            Phase.QUENCH -> {
                if (Random.nextFloat() < 0.6f) puffs.add(Puff(barLeft + Random.nextFloat() * (barRight - barLeft), barY - barH, 8f * dp, 1f))
                if (phaseT > 1.4f) {
                    phase = Phase.OVER
                    val out = results.toFloatArray()
                    post { done?.invoke(out) }
                }
            }
            Phase.OVER -> {}
        }
    }

    private fun drawSmithy(c: Canvas) {
        val w = width.toFloat(); val h = height.toFloat()
        fill.alpha = 255; fill.shader = LinearGradient(0f, 0f, 0f, h, Color.rgb(18, 12, 10), Color.rgb(44, 22, 12), Shader.TileMode.CLAMP)
        c.drawRect(0f, 0f, w, h, fill)
        // The forge's glow behind the anvil.
        fill.alpha = 255; fill.shader = RadialGradient(w * 0.5f, anvilTop, w * 0.45f, Color.argb(120, 255, 110, 30), Color.TRANSPARENT, Shader.TileMode.CLAMP)
        c.drawRect(0f, 0f, w, h, fill)
        fill.shader = null
        // Floor.
        fill.color = Color.rgb(24, 16, 12)
        c.drawRect(0f, h * 0.86f, w, h, fill)
    }

    private fun drawAnvil(c: Canvas) {
        val w = width.toFloat(); val h = height.toFloat()
        val top = anvilTop
        val faceL = w * 0.27f; val faceR = w * 0.76f
        val face = Path().apply {
            moveTo(faceL, top); lineTo(faceR, top); lineTo(faceR - 6 * dp, top + h * 0.06f); lineTo(faceL + 6 * dp, top + h * 0.06f); close()
        }
        // The horn, to the left.
        val horn = Path().apply {
            moveTo(faceL, top); quadTo(faceL - w * 0.08f, top + 4 * dp, faceL - w * 0.12f, top + h * 0.02f)
            quadTo(faceL - w * 0.05f, top + h * 0.05f, faceL + 6 * dp, top + h * 0.06f); close()
        }
        val waist = Path().apply {
            moveTo(w * 0.40f, top + h * 0.06f); lineTo(w * 0.63f, top + h * 0.06f)
            lineTo(w * 0.60f, top + h * 0.17f); lineTo(w * 0.43f, top + h * 0.17f); close()
        }
        val foot = Path().apply {
            moveTo(w * 0.36f, top + h * 0.17f); lineTo(w * 0.67f, top + h * 0.17f)
            lineTo(w * 0.70f, h * 0.87f); lineTo(w * 0.33f, h * 0.87f); close()
        }
        fill.alpha = 255; fill.shader = LinearGradient(0f, top, 0f, h * 0.87f, Color.rgb(70, 68, 72), Color.rgb(22, 22, 26), Shader.TileMode.CLAMP)
        for (p in listOf(foot, waist, horn, face)) c.drawPath(p, fill)
        fill.shader = null
        // Lit edge of the face.
        stroke.color = Color.argb(160, 255, 170, 110); stroke.strokeWidth = 2f * dp
        c.drawLine(faceL - w * 0.1f, top + 1f, faceR, top + 1f, stroke)
    }

    private fun steelColour(): IntArray {
        // Cherry red while it's being worked, cooling to grey in the quench.
        val q = if (phase == Phase.QUENCH || phase == Phase.OVER) min(1f, phaseT / 1.0f) else 0f
        fun mix(a: Int, b: Int) = Color.rgb(
            (Color.red(a) + (Color.red(b) - Color.red(a)) * q).toInt(),
            (Color.green(a) + (Color.green(b) - Color.green(a)) * q).toInt(),
            (Color.blue(a) + (Color.blue(b) - Color.blue(a)) * q).toInt())
        return intArrayOf(mix(Color.rgb(150, 40, 18), Color.rgb(90, 94, 100)), mix(Color.rgb(230, 90, 30), Color.rgb(150, 156, 164)))
    }

    private fun drawSteel(c: Canvas) {
        // The intro: the tongs carry the bar in from the left and set it down.
        val introK = if (phase == Phase.INTRO) min(1f, phaseT / 0.9f) else 1f
        val ease = 1f - (1f - introK) * (1f - introK)
        val off = (1f - ease) * (-width * 0.55f)
        val lift = (1f - ease) * (-height * 0.12f)
        val l = barLeft + off; val r = barRight + off
        val y = barY + lift; val hh = barH
        val blade = Path().apply {
            moveTo(l, y - hh / 2); lineTo(r - hh * 1.2f, y - hh / 2); lineTo(r, y); lineTo(r - hh * 1.2f, y + hh / 2); lineTo(l, y + hh / 2); close()
        }
        val col = steelColour()
        fill.alpha = 255; fill.shader = LinearGradient(0f, y - hh / 2, 0f, y + hh / 2, col[1], col[0], Shader.TileMode.CLAMP)
        c.drawPath(blade, fill)
        fill.shader = null
        // The tongs, holding the left end.
        stroke.color = Color.rgb(40, 38, 40); stroke.strokeWidth = 5f * dp
        c.drawLine(l - 4 * dp, y - hh * 0.3f, l - width * 0.16f, y - hh * 2.2f + lift * 0.2f, stroke)
        c.drawLine(l - 4 * dp, y + hh * 0.3f, l - width * 0.16f, y - hh * 0.6f + lift * 0.2f, stroke)
        // The hot spot.
        if (phase == Phase.HEAT || phase == Phase.HIT) {
            val sx = l + spotX * (r - l)
            val k = if (phase == Phase.HEAT) heat else max(0f, 0.6f - phaseT)
            if (k > 0.01f) {
                val rr = spotR * (1.6f + 0.4f * sin(phaseT * 18f) * k)
                fill.alpha = 255; fill.shader = RadialGradient(sx, y, rr * 1.6f,
                    intArrayOf(Color.argb((255 * k).toInt(), 255, 255, 235), Color.argb((230 * k).toInt(), 255, 200, 80),
                        Color.argb((150 * k).toInt(), 255, 110, 20), Color.TRANSPARENT),
                    floatArrayOf(0f, 0.25f, 0.6f, 1f), Shader.TileMode.CLAMP)
                c.drawCircle(sx, y, rr * 1.6f, fill)
                fill.shader = null
                // The white-hot heart: the bit to hit.
                fill.color = Color.argb((255 * k).toInt(), 255, 252, 225)
                c.drawCircle(sx, y, max(barH * 0.42f, rr * 0.38f), fill)
            }
        }
    }

    private fun drawHammer(c: Canvas) {
        if (phase != Phase.HIT) return
        // Down in 0.1 s, held, back up.
        val t = phaseT
        val raise = if (t < 0.1f) 1f - t / 0.1f else if (t < 0.25f) 0f else min(1f, (t - 0.25f) / 0.3f)
        val ang = 70f * raise   // clockwise lifts the head (left of the pivot) up
        c.save()
        val pivotX = hitX + width * 0.16f; val pivotY = hitY - height * 0.05f
        c.rotate(ang, pivotX, pivotY)
        stroke.color = Color.rgb(96, 64, 36); stroke.strokeWidth = 7f * dp
        c.drawLine(hitX + 10 * dp, hitY - 26 * dp, pivotX + width * 0.08f, pivotY - height * 0.02f, stroke)
        fill.color = Color.rgb(60, 60, 66)
        c.drawRect(hitX - 18 * dp, hitY - 44 * dp, hitX + 22 * dp, hitY - 4 * dp - barH / 2, fill)
        fill.color = Color.rgb(120, 120, 128)
        c.drawRect(hitX - 18 * dp, hitY - 12 * dp - barH / 2, hitX + 22 * dp, hitY - 4 * dp - barH / 2, fill)
        c.restore()
    }

    private fun drawFx(c: Canvas, dt: Float) {
        val g = 900f * dp / 2.5f
        val it = sparks.iterator()
        while (it.hasNext()) {
            val s = it.next()
            s.life -= dt
            if (s.life <= 0f) { it.remove(); continue }
            s.vy += g * dt; s.x += s.vx * dt; s.y += s.vy * dt
            fill.color = if (s.hot) Color.argb((255 * min(1f, s.life * 2)).toInt(), 255, 240, 170)
                         else Color.argb((255 * min(1f, s.life * 2)).toInt(), 255, 140, 40)
            c.drawCircle(s.x, s.y, (if (s.hot) 2.6f else 1.8f) * dp, fill)
        }
        val pi = puffs.iterator()
        while (pi.hasNext()) {
            val p = pi.next()
            p.life -= dt * 0.9f
            if (p.life <= 0f) { pi.remove(); continue }
            p.r += 40f * dp * dt; p.y -= 50f * dp * dt
            fill.color = Color.argb((110 * p.life).toInt(), 230, 230, 235)
            c.drawCircle(p.x, p.y, p.r, fill)
        }
    }

    private fun drawHud(c: Canvas) {
        val w = width.toFloat()
        text.color = Color.rgb(0xF4, 0xDD, 0xA0)
        text.textSize = 20f * dp
        c.drawText(title.uppercase(), w / 2, 40f * dp, text)
        text.textSize = 13f * dp
        text.color = Color.rgb(0xED, 0xE6, 0xD6)
        val n = min(results.size + if (phase == Phase.HEAT) 1 else 0, strikes)
        val line = when (phase) {
            Phase.INTRO -> "The steel comes out of the fire..."
            Phase.QUENCH, Phase.OVER -> "Into the quench."
            else -> "Strike $n of $strikes  ·  Tap the white-hot heart of the steel"
        }
        c.drawText(line, w / 2, 64f * dp, text)
        // Blow marks so far.
        val dotsY = 86f * dp
        for (i in 0 until strikes) {
            val x = w / 2 + (i - (strikes - 1) / 2f) * 22f * dp
            val a = results.getOrNull(i)
            fill.color = when {
                a == null -> Color.argb(90, 255, 255, 255)
                a >= 0.92f -> Color.rgb(255, 236, 150)
                a >= 0.5f -> Color.rgb(230, 150, 60)
                else -> Color.rgb(150, 60, 40)
            }
            c.drawCircle(x, dotsY, 6f * dp, fill)
        }
        // The blow's verdict, rising off the hit.
        if (phase == Phase.HIT || (phase == Phase.QUENCH && phaseT < 0.6f)) {
            val t = if (phase == Phase.HIT) phaseT else 0.7f + phaseT
            text.textSize = (if (hitAcc >= 0.92f) 30f else 24f) * dp
            text.color = when {
                hitAcc >= 0.92f -> Color.rgb(255, 236, 150)
                hitAcc >= 0.5f -> Color.rgb(240, 170, 80)
                else -> Color.rgb(220, 110, 90)
            }
            text.alpha = (255 * (1f - min(1f, t / 1.3f))).toInt().coerceIn(0, 255)
            c.drawText(verdict, w / 2, height * 0.36f - t * 30f * dp, text)
            text.alpha = 255
        }
        if (phase == Phase.QUENCH || phase == Phase.OVER) {
            val avg = if (results.isEmpty()) 0f else results.average().toFloat()
            text.textSize = 16f * dp
            text.color = Color.rgb(0xF4, 0xDD, 0xA0)
            c.drawText("Your blows: ${(avg * 100).roundToInt()}% of perfect", w / 2, height * 0.30f, text)
        }
    }
}
