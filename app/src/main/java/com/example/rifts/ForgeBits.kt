package com.example.rifts

import android.content.Context
import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.graphics.BlendMode
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.RadialGradient
import android.graphics.Shader
import android.graphics.Typeface
import android.graphics.drawable.GradientDrawable
import android.view.Gravity
import android.view.View
import android.widget.ImageView
import android.widget.LinearLayout
import android.widget.TextView
import androidx.core.content.ContextCompat
import kotlin.math.cos
import kotlin.math.min
import kotlin.math.sin
import kotlin.random.Random

// Pieces the forge's screens share (ForgeScreen, RankUpScreen).

// The item pictures in assets/ui/icons (rendered by tools/ui/item_icons.py):
// stone_<grade>, bar_<metal>, coal, and one for each weapon, shield and
// armour type, named as the forge names it ("Dane Axe" -> dane_axe).
object ItemIcons {
    private val cache = HashMap<String, Bitmap?>()

    fun get(context: Context, name: String): Bitmap? = cache.getOrPut(name) {
        try { context.assets.open("ui/icons/$name.png").use { BitmapFactory.decodeStream(it) } } catch (e: Exception) { null }
    }

    fun slug(name: String) = name.trim().lowercase().replace(' ', '_')
    fun bar(metal: String) = "bar_" + slug(metal)
    fun stone(grade: String) = "stone_" + slug(grade)
}

// A burst of light off the anvil and a shower of sparks, for work that came
// out well; a few dull sparks for work that didn't. Laid over a screen; it
// takes no touches.
class BurstView(c: Context) : View(c) {
    private val dp = resources.displayMetrics.density
    private class Spark(var x: Float, var y: Float, var vx: Float, var vy: Float, var life: Float, val max: Float, val gold: Boolean)
    private val sparks = ArrayList<Spark>()
    private val line = Paint(Paint.ANTI_ALIAS_FLAG).apply { style = Paint.Style.STROKE; strokeCap = Paint.Cap.ROUND; blendMode = BlendMode.PLUS }
    private val glow = Paint(Paint.ANTI_ALIAS_FLAG).apply { blendMode = BlendMode.PLUS }
    private var flash = 0f           // 1 at the burst, fading
    private var red = false          // crack(): the light is a dull red, not gold
    private var fx = 0f
    private var fy = 0f
    private var last = 0L

    // strength: 1 a good piece of work, more for a great one (more sparks, thrown further).
    fun burst(x: Float, y: Float, strength: Float = 1f) {
        fx = x; fy = y; flash = 1f; red = false
        repeat((150 * strength).toInt()) {
            val a = Random.nextFloat() * 6.2832f
            val v = (260f + Random.nextFloat() * 900f) * dp / 2.5f * (0.8f + 0.2f * strength)
            val life = 0.6f + Random.nextFloat() * 1.0f
            sparks.add(Spark(x, y, cos(a) * v, sin(a) * v - 260f * dp / 2.5f, life, life, Random.nextFloat() < 0.6f))
        }
        kick()
    }

    fun fizzle(x: Float, y: Float) {
        repeat(16) {
            val a = -3.1416f * Random.nextFloat()
            val v = (120f + Random.nextFloat() * 260f) * dp / 2.5f
            val life = 0.3f + Random.nextFloat() * 0.4f
            sparks.add(Spark(x, y, cos(a) * v, sin(a) * v, life, life, false))
        }
        kick()
    }

    // A critical fail: the steel cracks. A dull red flash and dark cinders thrown low.
    fun crack(x: Float, y: Float) {
        fx = x; fy = y; flash = 1f; red = true
        repeat(70) {
            val a = -3.1416f * Random.nextFloat()
            val v = (160f + Random.nextFloat() * 520f) * dp / 2.5f
            val life = 0.5f + Random.nextFloat() * 0.9f
            sparks.add(Spark(x, y, cos(a) * v, sin(a) * v * 0.6f, life, life, false))
        }
        kick()
    }

    private fun kick() { last = System.nanoTime(); postInvalidateOnAnimation() }

    override fun onDraw(c: Canvas) {
        val now = System.nanoTime()
        val dt = ((now - last) / 1e9f).coerceIn(0f, 0.05f)
        last = now
        if (flash > 0f) {
            // The light: a white-gold bloom that swells and fades, and a ring running out from it.
            val grow = 1f - flash
            val r = (140f + 520f * grow) * dp
            glow.style = Paint.Style.FILL
            glow.shader = RadialGradient(fx, fy, r, if (red) intArrayOf(
                Color.argb((230 * flash).toInt(), 255, 120, 90), Color.argb((170 * flash).toInt(), 200, 30, 20), Color.argb(0, 90, 0, 0))
                else intArrayOf(
                Color.argb((255 * flash).toInt(), 255, 250, 225), Color.argb((190 * flash).toInt(), 255, 200, 90), Color.argb(0, 255, 120, 20)),
                floatArrayOf(0f, 0.35f, 1f), Shader.TileMode.CLAMP)
            c.drawCircle(fx, fy, r, glow)
            glow.shader = null
            glow.style = Paint.Style.STROKE
            glow.strokeWidth = 3f * dp * flash
            glow.color = if (red) Color.argb((220 * flash).toInt(), 255, 70, 50) else Color.argb((220 * flash).toInt(), 255, 226, 150)
            c.drawCircle(fx, fy, (60f + 700f * grow) * dp, glow)
            // The whole room lights for an instant.
            if (flash > 0.75f) c.drawColor(if (red) Color.argb((120 * (flash - 0.75f) * 4f).toInt(), 200, 20, 10)
                else Color.argb((150 * (flash - 0.75f) * 4f).toInt(), 255, 240, 200), BlendMode.PLUS)
            flash -= dt / 0.9f
        }
        val g = 900f * dp / 2.5f
        val it = sparks.iterator()
        while (it.hasNext()) {
            val s = it.next()
            s.life -= dt
            if (s.life <= 0f) { it.remove(); continue }
            s.vy += g * dt; s.x += s.vx * dt; s.y += s.vy * dt
            val k = s.life / s.max
            line.strokeWidth = (if (s.gold) 2.4f else 1.6f) * dp
            line.color = if (s.gold) Color.argb((255 * min(1f, k * 2f)).toInt(), 255, (150 + 90 * k).toInt(), (40 + 150 * k).toInt())
                         else Color.argb((200 * min(1f, k * 2f)).toInt(), 230, (90 + 60 * k).toInt(), 40)
            c.drawLine(s.x, s.y, s.x - s.vx * 0.022f, s.y - s.vy * 0.022f, line)
        }
        if (flash > 0f || sparks.isNotEmpty()) postInvalidateOnAnimation()
    }
}

// The smith's own two, down the side of the forge's screens: Smithing (the
// anvil) and Luck (the horseshoe), and under each what it does to the work
// in hand. The settlement's building screen uses it for the town's people
// and builders.
class SmithPanel(context: Context, firstIcon: String = "smithing", secondIcon: String = "luck") {
    private val ctx = context
    private val dp = context.resources.displayMetrics.density
    private fun px(v: Int) = (v * dp).toInt()
    private class Block(val title: TextView, val about: TextView)
    private val skill = Block(label(11f, R.color.rifts_gold_light, true), label(9f, R.color.rifts_text, false))
    private val luck = Block(label(11f, R.color.rifts_gold_light, true), label(9f, R.color.rifts_text, false))
    // The body at the anvil (the forge only): Strength and Dexterity, hidden until body() is called.
    private val physique = Block(label(10f, R.color.rifts_gold_light, true), label(9f, R.color.rifts_text, false))
    private lateinit var physiqueView: View

    val view = LinearLayout(context).apply {
        orientation = LinearLayout.VERTICAL
        background = UiKit.box(context, UiKit.Box.PLAIN)
        setPadding(px(8), px(6), px(8), px(6))
        addView(block(firstIcon, skill), LinearLayout.LayoutParams(-1, -2))
        addView(block(secondIcon, luck), LinearLayout.LayoutParams(-1, -2).apply { topMargin = px(6) })
        physiqueView = block("great_hammer", physique, 22).also { it.visibility = View.GONE }
        addView(physiqueView, LinearLayout.LayoutParams(-1, -2).apply { topMargin = px(5) })
    }

    // Shown once called (and the first two get smaller icons, to make room).
    fun body(title: String, about: String) {
        physique.title.text = title; physique.about.text = about
        if (physiqueView.visibility != View.VISIBLE) {
            physiqueView.visibility = View.VISIBLE
            for (i in 0 until 2) ((view.getChildAt(i) as LinearLayout).getChildAt(0) as LinearLayout).getChildAt(0).layoutParams =
                LinearLayout.LayoutParams(px(22), px(22))
        }
    }

    fun set(skillTitle: String, skillAbout: String, luckTitle: String, luckAbout: String) {
        skill.title.text = skillTitle; skill.about.text = skillAbout
        luck.title.text = luckTitle; luck.about.text = luckAbout
    }

    private fun block(icon: String, b: Block, size: Int = 28) = LinearLayout(ctx).apply {
        orientation = LinearLayout.VERTICAL
        val head = LinearLayout(ctx).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_VERTICAL }
        head.addView(ImageView(ctx).apply { ItemIcons.get(ctx, icon)?.let { setImageBitmap(it) } }, LinearLayout.LayoutParams(px(size), px(size)))
        head.addView(b.title, LinearLayout.LayoutParams(0, -2, 1f).apply { leftMargin = px(6) })
        addView(head)
        addView(b.about, LinearLayout.LayoutParams(-1, -2).apply { topMargin = px(1) })
    }

    private fun label(size: Float, color: Int, bold: Boolean) = TextView(ctx).apply {
        textSize = size
        setTextColor(ContextCompat.getColor(ctx, color))
        if (bold) setTypeface(typeface, Typeface.BOLD)
    }
}
