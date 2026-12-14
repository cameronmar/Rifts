package com.example.rifts

import android.app.Activity
import android.app.AlertDialog
import android.content.Context
import android.content.ContextWrapper
import android.content.DialogInterface
import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.DashPathEffect
import android.graphics.LinearGradient
import android.graphics.Paint
import android.graphics.Path
import android.graphics.RectF
import android.graphics.Shader
import android.graphics.drawable.Drawable
import android.graphics.drawable.GradientDrawable
import android.graphics.drawable.LayerDrawable
import android.os.Handler
import android.os.Looper
import android.view.Gravity
import android.view.View
import android.view.ViewGroup
import android.widget.AbsListView
import android.widget.ArrayAdapter
import android.widget.Checkable
import android.widget.FrameLayout
import android.widget.ImageView
import android.widget.LinearLayout
import android.widget.TextView
import android.widget.Toast

// The textured boxes every menu card, plate and small button uses (tools/ui/kit_variants.py), so no screen
// draws a flat outlined rectangle (Cameron, 21 Nov 2026: no plain 2D borders on menus).
object UiKit {
    enum class Box { PLAIN, LIT, VIOLET, HOLO, HOLO_LIT }

    fun box(ctx: Context, kind: Box): Drawable = ctx.getDrawable(when (kind) {
        Box.PLAIN -> R.drawable.ui_box
        Box.LIT -> R.drawable.ui_box_lit
        Box.VIOLET -> R.drawable.ui_box_violet
        Box.HOLO -> R.drawable.ui_box_holo
        Box.HOLO_LIT -> R.drawable.ui_box_holo_lit
    })!!

    // A colour swatch sitting in the steel-and-gold socket ring (lit when it's the chosen one).
    fun swatch(ctx: Context, fill: GradientDrawable, selected: Boolean, insetPx: Int): Drawable {
        fill.shape = GradientDrawable.OVAL
        val ring = ctx.getDrawable(if (selected) R.drawable.ui_badge_lit else R.drawable.ui_socket_ring)!!
        return LayerDrawable(arrayOf(ring, fill)).apply { setLayerInset(1, insetPx, insetPx, insetPx, insetPx) }
    }

    // A bar on a canvas: the recessed steel track (ui_bar_trough), then a glossy fill to `frac` of it,
    // lit from above like the HUD's bars. `from` lets a bar fill a second colour from part-way along.
    fun bar(c: Canvas, ctx: Context, w: Float, h: Float, frac: Float, colour: Int, from: Float = 0f, track: Boolean = true) {
        if (track) ctx.getDrawable(R.drawable.ui_bar_trough)?.apply { setBounds(0, 0, w.toInt(), h.toInt()); draw(c) }
        val inset = (h * 0.18f).coerceAtLeast(1.5f)
        val x0 = inset + (w - 2 * inset) * from.coerceIn(0f, 1f)
        val x1 = inset + (w - 2 * inset) * frac.coerceIn(0f, 1f)
        if (x1 - x0 < 1f) return
        val light = Color.rgb(minOf(255, Color.red(colour) + 70), minOf(255, Color.green(colour) + 70), minOf(255, Color.blue(colour) + 70))
        val dark = Color.rgb(Color.red(colour) * 5 / 10, Color.green(colour) * 5 / 10, Color.blue(colour) * 5 / 10)
        val p = Paint(Paint.ANTI_ALIAS_FLAG).apply {
            shader = LinearGradient(0f, inset, 0f, h - inset, intArrayOf(light, colour, dark), floatArrayOf(0f, 0.45f, 1f), Shader.TileMode.CLAMP)
        }
        val r = (h - 2 * inset) / 2
        c.drawRoundRect(x0, inset, x1, h - inset, r, r, p)
    }

    // A warm light behind something that wants attention: lighting, not an outline.
    fun glow(): Drawable = GradientDrawable().apply {
        gradientType = GradientDrawable.RADIAL_GRADIENT
        gradientRadius = 140f
        colors = intArrayOf(Color.argb(120, 0xF2, 0xD1, 0x6B), Color.argb(0, 0xE3, 0xB8, 0x5C))
    }

    // ---- Pictures drawn on a canvas (map marks, the compass, skill sockets): decoded once, at full size.
    private val sprites = HashMap<Int, Bitmap>()
    fun sprite(ctx: Context, id: Int): Bitmap = sprites.getOrPut(id) {
        BitmapFactory.decodeResource(ctx.resources, id, BitmapFactory.Options().apply { inScaled = false })
    }

    private val spritePaint = Paint(Paint.ANTI_ALIAS_FLAG or Paint.FILTER_BITMAP_FLAG)
    private val spriteRect = RectF()

    // A picture centred on (cx, cy), `size` across, turned `deg` clockwise; `paint` for alpha or a tint.
    fun drawSprite(c: Canvas, ctx: Context, id: Int, cx: Float, cy: Float, size: Float, deg: Float = 0f, paint: Paint? = null) {
        val b = sprite(ctx, id)
        val h = size / 2f
        spriteRect.set(cx - h, cy - h, cx + h, cy + h)
        if (deg != 0f) { c.save(); c.rotate(deg, cx, cy) }
        c.drawBitmap(b, null, spriteRect, paint ?: spritePaint)
        if (deg != 0f) c.restore()
    }

    // A drawable (9-patch or picture) drawn into a box on a canvas. One copy of each is kept (its own, so the
    // alpha set here touches nothing else that uses the art).
    private val boxes = HashMap<Int, Drawable>()
    fun drawBox(c: Canvas, ctx: Context, id: Int, l: Float, t: Float, r: Float, b: Float, alpha: Int = 255) {
        val d = boxes.getOrPut(id) { ctx.getDrawable(id)!!.mutate() }
        d.setBounds(l.toInt(), t.toInt(), r.toInt(), b.toInt()); d.alpha = alpha; d.draw(c)
    }

    // A paint that tints a picture by multiplying (keeps its shading, unlike a flat SRC_IN tint), with alpha.
    fun tint(colour: Int, alpha: Int = 255) = Paint(Paint.ANTI_ALIAS_FLAG or Paint.FILTER_BITMAP_FLAG).apply {
        colorFilter = android.graphics.PorterDuffColorFilter(colour, android.graphics.PorterDuff.Mode.MULTIPLY)
        this.alpha = alpha
    }

    // ---- Raised metal lines: a tree's branches, a map's roads, a dial's spokes. A shadow under it, a dark
    // edge, the metal, and a thin highlight on the side the light comes from (top left), so it reads as a
    // gold (or steel) wire standing off the page rather than a flat stroke.
    enum class Metal { GOLD, STEEL, BRONZE }
    private val metalPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply { style = Paint.Style.STROKE; strokeCap = Paint.Cap.ROUND; strokeJoin = Paint.Join.ROUND }
    private fun tones(m: Metal) = when (m) {
        Metal.GOLD -> intArrayOf(Color.rgb(74, 50, 16), Color.rgb(196, 150, 66), Color.rgb(255, 238, 178))
        Metal.STEEL -> intArrayOf(Color.rgb(18, 20, 26), Color.rgb(92, 98, 110), Color.rgb(190, 198, 210))
        Metal.BRONZE -> intArrayOf(Color.rgb(48, 30, 12), Color.rgb(140, 100, 52), Color.rgb(220, 180, 120))
    }

    fun metalPath(c: Canvas, p: Path, w: Float, metal: Metal = Metal.GOLD, alpha: Int = 255, dash: FloatArray? = null) {
        val t = tones(metal)
        val mp = metalPaint
        mp.pathEffect = dash?.let { DashPathEffect(it, 0f) }
        val off = w * 0.32f
        // The shadow it casts, down and to the right.
        mp.color = Color.argb(alpha * 140 / 255, 0, 0, 0); mp.strokeWidth = w * 1.35f
        c.save(); c.translate(off * 0.5f, off); c.drawPath(p, mp); c.restore()
        mp.color = t[0]; mp.alpha = alpha; mp.strokeWidth = w; c.drawPath(p, mp)
        mp.color = t[1]; mp.alpha = alpha; mp.strokeWidth = w * 0.62f; c.drawPath(p, mp)
        mp.color = t[2]; mp.alpha = alpha * 210 / 255; mp.strokeWidth = maxOf(1f, w * 0.2f)
        c.save(); c.translate(-off * 0.35f, -off * 0.5f); c.drawPath(p, mp); c.restore()
        mp.pathEffect = null
    }

    fun metalLine(c: Canvas, x0: Float, y0: Float, x1: Float, y1: Float, w: Float, metal: Metal = Metal.GOLD, alpha: Int = 255, dash: FloatArray? = null) =
        metalPath(c, Path().apply { moveTo(x0, y0); lineTo(x1, y1) }, w, metal, alpha, dash)

    // Colour laid into a gold channel drawn with metalPath (a skill category's, a branch's): the colour, lighter
    // along its top edge. `w` is the inlay's width, about 0.4 of the wire's.
    private val enamelPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply { style = Paint.Style.STROKE; strokeCap = Paint.Cap.ROUND; strokeJoin = Paint.Join.ROUND }
    fun enamel(c: Canvas, p: Path, colour: Int, w: Float, alpha: Int = 230) {
        enamelPaint.color = colour; enamelPaint.alpha = alpha; enamelPaint.strokeWidth = w
        c.drawPath(p, enamelPaint)
        enamelPaint.color = Color.rgb(minOf(255, Color.red(colour) + 80), minOf(255, Color.green(colour) + 80), minOf(255, Color.blue(colour) + 80))
        enamelPaint.alpha = alpha * 2 / 3; enamelPaint.strokeWidth = maxOf(1f, w * 0.35f)
        c.save(); c.translate(-w * 0.1f, -w * 0.18f); c.drawPath(p, enamelPaint); c.restore()
    }

    fun metalRing(c: Canvas, cx: Float, cy: Float, r: Float, w: Float, metal: Metal = Metal.GOLD, alpha: Int = 255, dash: FloatArray? = null) =
        metalPath(c, Path().apply { addCircle(cx, cy, r, Path.Direction.CW) }, w, metal, alpha, dash)

    // A stepper's face: the gold plus or minus (tools/ui/kit_sheets.py) centred on a button's art, `signDp` across.
    fun sign(ctx: Context, plus: Boolean, base: Int = R.drawable.ui_box, signDp: Int = 16): Drawable {
        val px = (signDp * ctx.resources.displayMetrics.density).toInt()
        return LayerDrawable(arrayOf(ctx.getDrawable(base)!!, ctx.getDrawable(if (plus) R.drawable.ui_plus else R.drawable.ui_minus)!!)).apply {
            setLayerGravity(1, Gravity.CENTER); setLayerSize(1, px, px)
        }
    }

    // A divider between rows: a fine raised gold wire, faint (in place of a 1 px coloured line).
    fun rule(ctx: Context, alpha: Int = 110): View = object : View(ctx) {
        override fun onDraw(c: Canvas) {
            val d = resources.displayMetrics.density
            metalLine(c, 2 * d, height / 2f, width - 2 * d, height / 2f, 1.5f * d, Metal.GOLD, alpha)
        }
    }

    // A small picture at the start of a line of text (a journal mark, a lock), `sizeDp` square.
    fun lead(t: TextView, id: Int, sizeDp: Int = 16) {
        val px = (sizeDp * t.resources.displayMetrics.density).toInt()
        val d = t.context.getDrawable(id)?.mutate()?.apply { setBounds(0, 0, px, px) }
        t.setCompoundDrawables(d, null, null, null)
        t.compoundDrawablePadding = (6 * t.resources.displayMetrics.density).toInt()
    }

    // Swaps symbols in a line of text (★, ☠, ✔...) for the kit's pictures, sized to the text.
    fun glyphs(t: TextView, map: Map<String, Int>) {
        val s = t.text.toString()
        if (map.keys.none { s.contains(it) }) return
        val sp = android.text.SpannableString(s)
        val px = (t.textSize * 1.25f).toInt()
        for ((g, id) in map) {
            var i = s.indexOf(g)
            while (i >= 0) {
                val d = t.context.getDrawable(id)!!.mutate().apply { setBounds(0, 0, px, px) }
                sp.setSpan(android.text.style.ImageSpan(d, android.text.style.DynamicDrawableSpan.ALIGN_CENTER), i, i + g.length, 0)
                i = s.indexOf(g, i + g.length)
            }
        }
        t.text = sp
    }

    // ---- The game's own toast: a small steel-and-gold plate near the foot of the screen, in place of the
    // system's grey pill. The same words, for Toast's SHORT (2 s) or LONG (3.5 s). A new one replaces the
    // one showing. Outside an activity it falls back to a plain Toast.
    private val handler = Handler(Looper.getMainLooper())
    private var toastView: TextView? = null
    private var toastHide: Runnable? = null

    fun toast(ctx: Context, text: CharSequence, long: Boolean = false) {
        var a: Context? = ctx
        while (a is ContextWrapper && a !is Activity) a = a.baseContext
        val root = (a as? Activity)?.window?.decorView as? FrameLayout
        if (root == null) { Toast.makeText(ctx, text, if (long) Toast.LENGTH_LONG else Toast.LENGTH_SHORT).show(); return }
        val dp = ctx.resources.displayMetrics.density
        toastView?.let { it.animate().cancel(); (it.parent as? ViewGroup)?.removeView(it) }
        toastHide?.let { handler.removeCallbacks(it) }
        val v = TextView(a).apply {
            this.text = text
            textSize = 12f
            gravity = Gravity.CENTER
            setTextColor(Color.rgb(0xF4, 0xDD, 0xA0))
            setShadowLayer(3f, 0f, 1f, Color.BLACK)
            // The small box plate, not the panel: a toast is a strip, and mustn't cover the fight.
            background = ctx.getDrawable(R.drawable.ui_box)
            setPadding((16 * dp).toInt(), (7 * dp).toInt(), (16 * dp).toInt(), (7 * dp).toInt())
            maxWidth = (ctx.resources.displayMetrics.widthPixels * 0.5f).toInt()
            elevation = 40 * dp
            accessibilityLiveRegion = View.ACCESSIBILITY_LIVE_REGION_POLITE
            alpha = 0f
        }
        // At the top, under the enemy's card: the middle and the foot of the screen are the fight and the buttons.
        root.addView(v, FrameLayout.LayoutParams(-2, -2, Gravity.TOP or Gravity.CENTER_HORIZONTAL).apply { topMargin = (74 * dp).toInt() })
        v.animate().alpha(1f).setDuration(150).start()
        toastView = v
        val hide = Runnable {
            v.animate().alpha(0f).setDuration(200).withEndAction {
                (v.parent as? ViewGroup)?.removeView(v)
                if (toastView === v) toastView = null
            }.start()
        }
        toastHide = hide
        handler.postDelayed(hide, if (long) 3500L else 2000L)
    }

    // ---- Rows for the pop-up lists (save slots, fighting styles, the fate choice): each a textured box,
    // and in a pick-one list a gem on the right that lights for the chosen one (like Settings' toggles),
    // in place of the system's plain rows and radio circles.
    class KitRow(ctx: Context, private val choice: Boolean) : LinearLayout(ctx), Checkable {
        private val dp = ctx.resources.displayMetrics.density
        val icon = ImageView(ctx).apply { visibility = View.GONE }          // a picture before the words, if wanted
        val label = TextView(ctx).apply { textSize = 14f }
        val right = TextView(ctx).apply {                                    // a price or count after them, if wanted
            textSize = 13f
            setTextColor(Color.rgb(0xF4, 0xDD, 0xA0))
            visibility = View.GONE
        }
        private val gem = ImageView(ctx)
        private var on = false

        init {
            gravity = Gravity.CENTER_VERTICAL
            minimumHeight = (50 * dp).toInt()
            addView(icon, LayoutParams((26 * dp).toInt(), (26 * dp).toInt()).apply { rightMargin = (10 * dp).toInt() })
            addView(label, LayoutParams(0, -2, 1f))
            addView(right, LayoutParams(-2, -2).apply { leftMargin = (8 * dp).toInt() })
            if (choice) addView(gem, LayoutParams((30 * dp).toInt(), (30 * dp).toInt()))
            show()
        }

        private fun show() {
            background = context.getDrawable(if (on) R.drawable.ui_box_lit else R.drawable.ui_box)
            setPadding((16 * dp).toInt(), (6 * dp).toInt(), (12 * dp).toInt(), (6 * dp).toInt())
            label.setTextColor(if (on) Color.rgb(0xF4, 0xDD, 0xA0) else Color.rgb(0xED, 0xE6, 0xD6))
            gem.setImageResource(if (on) R.drawable.hud_ultimate else R.drawable.ui_socket_ring)
            gem.alpha = if (on) 1f else 0.6f
        }

        override fun setChecked(checked: Boolean) { if (on != checked) { on = checked; show() } }
        override fun isChecked() = on
        override fun toggle() = setChecked(!on)
    }

    fun rowAdapter(ctx: Context, items: Array<out CharSequence>, choice: Boolean) =
        object : ArrayAdapter<CharSequence>(ctx, 0, items) {
            override fun getView(position: Int, convertView: View?, parent: ViewGroup): View {
                val row = (convertView as? KitRow) ?: KitRow(context, choice).apply { layoutParams = AbsListView.LayoutParams(-1, -2) }
                row.label.text = getItem(position)
                return row
            }
        }
}

// The pop-up lists in the kit's rows: drop-ins for setItems / setSingleChoiceItems (same items, same callback).
fun AlertDialog.Builder.kitItems(items: Array<out CharSequence>, l: DialogInterface.OnClickListener): AlertDialog.Builder =
    setAdapter(UiKit.rowAdapter(context, items, false), l)

fun AlertDialog.Builder.kitSingleChoice(items: Array<out CharSequence>, checked: Int, l: DialogInterface.OnClickListener): AlertDialog.Builder =
    setSingleChoiceItems(UiKit.rowAdapter(context, items, true), checked, l)

// Sets a background without letting a 9-patch's own padding replace the view's.
fun View.kitBackground(d: Drawable) {
    val l = paddingLeft; val t = paddingTop; val r = paddingRight; val b = paddingBottom
    background = d
    setPadding(l, t, r, b)
}
