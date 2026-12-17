package com.example.rifts

import android.animation.ValueAnimator
import android.content.Context
import android.graphics.BlendMode
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.LinearGradient
import android.graphics.Paint
import android.graphics.Path
import android.graphics.RadialGradient
import android.graphics.Shader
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

// The banner for a finished daily or weekly task (QuestBoard.h): a medallion
// in a turning crown of light, a ribbon naming what was done, sparks, and the
// rewards coming up one by one. Each kind has its colours:
//   0 a daily task      gold
//   1 the day's chest   gold, more light, a bigger burst
//   2 a weekly task     violet and gold
//   3 the week's chest  violet and white, the biggest
// Banners queue and show one at a time, each for a few seconds; touches pass through.
// Native side: takeBoardCelebrations() rows "kind|title|reward;reward;...".
class RewardBanner(context: Context, private val sound: () -> Unit) {
    private val ctx = context
    private val dp = context.resources.displayMetrics.density
    private val queue = ArrayDeque<Triple<Int, String, List<String>>>()
    private var showing = false
    private val handler = android.os.Handler(android.os.Looper.getMainLooper())

    private val rays = RaysView(context)
    private val burst = BurstView(context)
    private val ribbon = RibbonView(context)
    private val title = TextView(context).apply {
        textSize = 15f; setTextColor(Color.rgb(250, 238, 206)); gravity = Gravity.CENTER
        setShadowLayer(6f * dp, 0f, 1.5f * dp, Color.BLACK)
    }
    private val rewards = LinearLayout(context).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER }

    val view = FrameLayout(context).apply {
        visibility = View.GONE
        isClickable = false
        addView(rays, FrameLayout.LayoutParams(-1, -1))
        addView(ribbon, FrameLayout.LayoutParams(px(460), px(66)).apply { gravity = Gravity.CENTER_HORIZONTAL; topMargin = px(168) })
        addView(title, FrameLayout.LayoutParams(px(560), -2).apply { gravity = Gravity.CENTER_HORIZONTAL; topMargin = px(238) })
        addView(rewards, FrameLayout.LayoutParams(-1, -2).apply { gravity = Gravity.CENTER_HORIZONTAL; topMargin = px(272) })
        addView(burst, FrameLayout.LayoutParams(-1, -1))
        // It takes no touches: the fight goes on under it (a tap meant for ATK
        // mustn't send it away), and it leaves on its own.
    }

    fun add(rows: Array<String>?) {
        for (r in rows ?: return) {
            val f = r.split("|")
            if (f.size < 3) continue
            queue.addLast(Triple(f[0].toIntOrNull() ?: 0, f[1], f[2].split(";").filter { it.isNotBlank() }))
        }
        android.util.Log.i("AO", "BANNER: add ${rows.size}, showing=$showing, queued=${queue.size}")
        if (!showing) next()
    }

    private fun next() {
        val item = queue.removeFirstOrNull() ?: run { showing = false; view.visibility = View.GONE; return }
        showing = true
        val (kind, what, pays) = item
        android.util.Log.i("AO", "BANNER: show $kind $what")
        val weekly = kind == 2 || kind == 3
        val chest = kind == 1 || kind == 3
        rays.set(kind)
        ribbon.set(when (kind) {
            0 -> "DAILY TASK COMPLETE"
            1 -> "DAILY CHEST OPENED"
            2 -> "WEEKLY TASK COMPLETE"
            4 -> "CAMP FREED"   // a slaver camp (SlaverCamps.h)
            5 -> "LEGENDARY FOUND"   // a named legendary (Legendary.h)
            6 -> "BOSS BEATEN"   // the first boss (Simulation::grantKillRewards)
            else -> "WEEKLY CHEST OPENED"
        }, weekly)
        title.text = what
        rewards.removeAllViews()
        pays.forEachIndexed { i, p ->
            val chip = chip(p, weekly)
            chip.alpha = 0f; chip.translationY = 18f * dp
            rewards.addView(chip, LinearLayout.LayoutParams(-2, px(40)).apply { if (i > 0) leftMargin = px(10) })
            chip.animate().alpha(1f).translationY(0f).setStartDelay(520L + 170L * i).setDuration(280).setInterpolator(DecelerateInterpolator()).start()
        }
        view.visibility = View.VISIBLE
        view.alpha = 0f
        view.animate().alpha(1f).setDuration(180).start()
        rays.pop()
        ribbon.scaleX = 0.2f; ribbon.alpha = 0f
        ribbon.animate().scaleX(1f).alpha(1f).setStartDelay(220).setDuration(340).setInterpolator(OvershootInterpolator(1.6f)).start()
        title.alpha = 0f
        title.animate().alpha(1f).setStartDelay(380).setDuration(300).start()
        sound()
        view.post {
            val cx = view.width / 2f
            val cy = rays.medallionY()
            burst.burst(cx, cy, if (kind == 3) 2.2f else if (chest || weekly) 1.6f else 1.1f)
        }
        handler.removeCallbacksAndMessages(null)
        handler.postDelayed({ dismiss() }, if (chest) 5200L else 4000L)
    }

    private fun dismiss() {
        if (!showing) return
        handler.removeCallbacksAndMessages(null)
        view.animate().alpha(0f).setStartDelay(0).setDuration(260).withEndAction { next() }.start()
    }

    // A reward: its picture (gold, a stone, bars) and the amount.
    private fun chip(p: String, weekly: Boolean): View = LinearLayout(ctx).apply {
        orientation = LinearLayout.HORIZONTAL
        gravity = Gravity.CENTER_VERTICAL
        setPadding(px(8), 0, px(12), 0)
        background = UiKit.box(context, if (weekly) UiKit.Box.VIOLET else UiKit.Box.LIT)
        val lower = p.lowercase()
        val icon = when {
            lower.contains("gold") -> "gold"
            lower.contains("mana stone") -> ItemIcons.stone(listOf("legendary", "rare", "uncommon", "common").first { lower.contains(it) })
            lower.contains("steel bar") -> ItemIcons.bar("steel")
            lower.contains("iron bar") -> ItemIcons.bar("iron")
            else -> null
        }
        val bmp = icon?.let { ItemIcons.get(ctx, it) }
        if (bmp != null) addView(ImageView(ctx).apply { setImageBitmap(bmp) }, LinearLayout.LayoutParams(px(30), px(30)).apply { rightMargin = px(6) })
        else addView(StarMark(ctx, weekly), LinearLayout.LayoutParams(px(26), px(26)).apply { rightMargin = px(6) })
        addView(TextView(ctx).apply { text = p; textSize = 13f; setTextColor(Color.rgb(250, 238, 206)); typeface = Typeface.DEFAULT_BOLD })
    }

    private fun px(v: Int) = (v * dp).toInt()

    // The crown of light and the medallion: rays turning behind a ringed disc
    // with a star in it; for a chest the rays are longer and there are two rings.
    private class RaysView(c: Context) : View(c) {
        private val dp = resources.displayMetrics.density
        private val paint = Paint(Paint.ANTI_ALIAS_FLAG)
        private val add = Paint(Paint.ANTI_ALIAS_FLAG).apply { blendMode = BlendMode.PLUS }
        private var kind = 0
        private var spin = 0f
        private var grow = 0f
        private var last = 0L

        fun set(k: Int) { kind = k }
        fun medallionY() = 104f * dp
        fun pop() {
            grow = 0f
            ValueAnimator.ofFloat(0f, 1f).apply {
                duration = 620; interpolator = OvershootInterpolator(2.2f)
                addUpdateListener { grow = it.animatedValue as Float; invalidate() }
            }.start()
            last = System.nanoTime(); postInvalidateOnAnimation()
        }

        override fun onDraw(c: Canvas) {
            val now = System.nanoTime()
            val dt = ((now - last) / 1e9f).coerceIn(0f, 0.05f)
            last = now
            spin += dt * 14f
            val weekly = kind == 2 || kind == 3
            val chest = kind == 1 || kind == 3
            val cx = width / 2f
            val cy = medallionY()
            // The screen dims a little so the banner reads over the fight.
            c.drawColor(Color.argb(70, 0, 0, 0))
            val main = if (weekly) Color.rgb(170, 120, 255) else Color.rgb(255, 196, 80)
            val hot = if (kind == 3) Color.rgb(255, 255, 255) else if (weekly) Color.rgb(230, 200, 255) else Color.rgb(255, 240, 190)
            // Glow.
            val gr = (150f + (if (chest) 90f else 40f)) * dp * grow
            if (gr > 1f) {
                add.shader = RadialGradient(cx, cy, gr, intArrayOf(Color.argb(200, Color.red(hot), Color.green(hot), Color.blue(hot)),
                    Color.argb(90, Color.red(main), Color.green(main), Color.blue(main)), Color.argb(0, 0, 0, 0)), floatArrayOf(0f, 0.4f, 1f), Shader.TileMode.CLAMP)
                c.drawCircle(cx, cy, gr, add)
                add.shader = null
            }
            // Rays: two sets turning opposite ways.
            val n = if (chest) 20 else 14
            val len = (if (chest) 260f else 190f) * dp * grow
            for (set in 0..1) {
                if (len < 2f) break   // not grown yet (a gradient needs a radius)
                val dir = if (set == 0) 1f else -0.6f
                val rays = if (set == 0) n else n / 2
                for (i in 0 until rays) {
                    val a = Math.toRadians((spin * dir + i * 360f / rays).toDouble()).toFloat()
                    val w = Math.toRadians(if (set == 0) 4.5 else 2.5).toFloat()
                    val p = Path()
                    p.moveTo(cx, cy)
                    p.lineTo(cx + cos(a - w) * len, cy + sin(a - w) * len)
                    p.lineTo(cx + cos(a + w) * len, cy + sin(a + w) * len)
                    p.close()
                    add.shader = RadialGradient(cx, cy, len, intArrayOf(Color.argb(if (set == 0) 150 else 110, Color.red(main), Color.green(main), Color.blue(main)), Color.argb(0, 0, 0, 0)),
                        null, Shader.TileMode.CLAMP)
                    c.drawPath(p, add)
                }
            }
            add.shader = null
            // The medallion: struck gold with its eight-pointed star (amethyst for the week), turning slowly;
            // a chest's has a second, outer ring of gold wire.
            val r = 54f * dp * grow
            if (r > 1f) {
                UiKit.drawSprite(c, context, if (weekly) R.drawable.ui_medallion_violet else R.drawable.ui_medallion, cx, cy, 2.1f * r, spin * 0.4f)
                if (chest) UiKit.metalRing(c, cx, cy, r + 9f * dp, 3f * dp)
            }
            postInvalidateOnAnimation()
        }
    }

    // The ribbon across the medallion's foot, with forked ends.
    private class RibbonView(c: Context) : View(c) {
        private val dp = resources.displayMetrics.density
        private val paint = Paint(Paint.ANTI_ALIAS_FLAG)
        private val textPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
            textAlign = Paint.Align.CENTER
            typeface = ResourcesCompat.getFont(c, R.font.cinzel) ?: Typeface.DEFAULT_BOLD
            letterSpacing = 0.08f
        }
        private var label = ""
        private var weekly = false
        fun set(s: String, w: Boolean) { label = s; weekly = w; invalidate() }

        override fun onDraw(c: Canvas) {
            val w = width.toFloat(); val h = height.toFloat()
            // The silk ribbon with its forked tails (tools/ui/kit_sheets.py), crimson or amethyst.
            UiKit.drawBox(c, context, if (weekly) R.drawable.ui_ribbon_violet else R.drawable.ui_ribbon, 0f, 0f, w, h)
            textPaint.textSize = 19f * dp
            textPaint.color = Color.rgb(255, 240, 200)
            textPaint.setShadowLayer(3f * dp, 0f, 1.2f * dp, Color.BLACK)
            c.drawText(label, w / 2f, h * 0.37f + textPaint.textSize * 0.36f, textPaint)
        }
    }

    // A small star for rewards without a picture (XP): polished gold, or amethyst for the week.
    private class StarMark(c: Context, weekly: Boolean) : ImageView(c) {
        init { setImageResource(if (weekly) R.drawable.ui_star_violet else R.drawable.ui_star) }
    }
}
