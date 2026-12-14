package com.example.rifts

import android.content.Context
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
import android.widget.Button
import android.widget.FrameLayout
import android.widget.ImageView
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import androidx.core.content.ContextCompat
import androidx.core.content.res.ResourcesCompat
import kotlin.math.cos
import kotlin.math.min
import kotlin.math.sin
import kotlin.random.Random

// Ranking a weapon up, at the anvil (docs/SETTLEMENT.md, section 7).
//
// Three boxes sit over the anvil: the weapon, the mana stone and the metal.
// Tapping one opens the player's own weapons, stones or bars to choose from.
// With all three placed, the weapon's rank and its attempts show: one pip an
// attempt, filling as they're spent, the last one certain. Then STRIKE THE
// STEEL (three blows on the anvil; how well they land moves the chance) or
// AUTO RANK UP. A rank gained goes off in a burst of light and sparks. A
// failed attempt can be a critical fail: a red crack, and a rank or two lost
// (never below the safe ranks, 1, 4 and 7).
//
// Native side (Renderer.h): getRankUpWeapons / getForgeStonesInfo / getRankUpBars
// fill the pickers, getRankUpInfo is the state, temperWeapon makes an attempt.
class RankUpScreen(
    context: Context,
    private val sound: (String) -> Unit,
    private val weapons: () -> Array<String>?,
    private val stones: () -> Array<String>?,
    private val bars: () -> Array<String>?,
    private val info: (Int, Int) -> String,
    private val smithInfo: () -> String,
    private val temper: (Int, Int, Float) -> String,
    private val close: () -> Unit
) {
    private val ctx = context
    private val dp = context.resources.displayMetrics.density
    private val stoneNames = listOf("Common", "Uncommon", "Rare", "Legendary")

    // What's on the anvil. weapon: null none, -1 the one in hand, else its place in the inventory.
    private var weapon: Int? = null
    private var stone = -1
    private var material = -1
    private var note = ""          // the last attempt's outcome, or a hint

    // fallback: the picture an empty box shows (the first thing on its list), in place of the flat one.
    private class Box(val root: LinearLayout, val value: TextView, val sub: TextView, val icon: ImageView, val plain: Int, val fallback: String?)
    private val weaponBox = box("WEAPON", R.drawable.ic_sword, null) { pickWeapon() }
    private val stoneBox = box("MANA STONE", R.drawable.ic_stone, "stone_common") { pickStone() }
    private val materialBox = box("MATERIAL", R.drawable.ic_ingot, "bar_iron") { pickMaterial() }

    private val rankTitle = text("", 22f, R.color.rifts_gold_light).apply { typeface = cinzel(); gravity = Gravity.CENTER; setShadowLayer(8 * dp, 0f, 0f, Color.BLACK) }
    private val pips = PipsView(context)
    private val attemptLine = text("", 13f, R.color.rifts_text).apply { gravity = Gravity.CENTER; setShadowLayer(6 * dp, 0f, 0f, Color.BLACK) }
    private val riskLine = text("", 11f, R.color.rifts_text).apply { gravity = Gravity.CENTER; setTextColor(Color.rgb(240, 130, 96)); setShadowLayer(6 * dp, 0f, 0f, Color.BLACK) }
    private val topLine = text("Place a weapon, a mana stone and the metal on the anvil", 12f, R.color.rifts_text)
    private var spot = 1f          // the smith's perks, on the anvil's hot spot
    private var cool = 1f          // and on how long it stays hot
    private val costLine = text("", 11f, R.color.rifts_text_dim).apply { gravity = Gravity.CENTER; setShadowLayer(6 * dp, 0f, 0f, Color.BLACK) }
    private val noteLine = text("", 14f, R.color.rifts_gold).apply { gravity = Gravity.CENTER; setShadowLayer(6 * dp, 0f, 0f, Color.BLACK) }
    private val strike = button("STRIKE THE STEEL", R.drawable.ui_button_gold_small) { startStrike() }
    private val auto = button("AUTO RANK UP", R.drawable.pause_row_button) { attempt(-1f) }
    private val fx = BurstView(context)
    private val smith = SmithPanel(context)
    private val anvil = ForgeAnvilView(context).apply { visibility = View.GONE; isClickable = true; sound = { this@RankUpScreen.sound(it) } }

    private val pickerTitle = text("", 15f, R.color.rifts_gold).apply { typeface = cinzel() }
    private val pickerList = LinearLayout(context).apply { orientation = LinearLayout.VERTICAL }
    private val picker = LinearLayout(context).apply {
        orientation = LinearLayout.VERTICAL
        setBackgroundResource(R.drawable.panel_card)
        setPadding(px(22), px(14), px(18), px(14))
        isClickable = true
        visibility = View.GONE
    }
    private val shade = View(context).apply { setBackgroundColor(Color.argb(150, 0, 0, 0)); isClickable = true; visibility = View.GONE; setOnClickListener { hidePicker() } }

    val view = FrameLayout(context).apply {
        setBackgroundColor(Color.BLACK)
        isClickable = true
        visibility = View.GONE
        // The anvil itself, the same picture the strikes are played on.
        try {
            val bmp = context.assets.open("ui/forge/smithy.jpg").use { android.graphics.BitmapFactory.decodeStream(it) }
            addView(ImageView(context).apply {
                setImageBitmap(bmp); scaleType = ImageView.ScaleType.CENTER_CROP
                setColorFilter(Color.argb(70, 0, 0, 0), android.graphics.PorterDuff.Mode.SRC_ATOP)
            }, FrameLayout.LayoutParams(-1, -1))
        } catch (e: Exception) { }

        val page = LinearLayout(context).apply { orientation = LinearLayout.VERTICAL; setPadding(px(30), px(6), px(30), px(8)) }
        val top = LinearLayout(context).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            setBackgroundResource(R.drawable.tab_active)
            setPadding(px(20), px(4), px(8), px(4))
        }
        top.addView(text("RANK UP", 16f, R.color.rifts_gold).apply { typeface = cinzel() })
        top.addView(topLine, LinearLayout.LayoutParams(0, -2, 1f).apply { leftMargin = px(16) })
        top.addView(button("BACK", R.drawable.btn_fantasy) { close() }, LinearLayout.LayoutParams(px(92), px(38)))
        page.addView(top)

        val boxes = LinearLayout(context).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_HORIZONTAL }
        for ((i, b) in listOf(weaponBox, stoneBox, materialBox).withIndex())
            boxes.addView(b.root, LinearLayout.LayoutParams(px(196), px(84)).apply { if (i > 0) leftMargin = px(12) })
        page.addView(boxes, LinearLayout.LayoutParams(-1, -2).apply { topMargin = px(8) })

        // Down the left side: the smith's Smithing and Luck, and what each does to an attempt.
        val centre = LinearLayout(context).apply { orientation = LinearLayout.VERTICAL }
        centre.addView(rankTitle, LinearLayout.LayoutParams(-1, -2))
        centre.addView(pips, LinearLayout.LayoutParams(-1, px(24)).apply { topMargin = px(4) })
        centre.addView(attemptLine, LinearLayout.LayoutParams(-1, -2).apply { topMargin = px(2) })
        centre.addView(riskLine, LinearLayout.LayoutParams(-1, -2))
        centre.addView(costLine, LinearLayout.LayoutParams(-1, -2))
        centre.addView(noteLine, LinearLayout.LayoutParams(-1, -2).apply { topMargin = px(2) })
        val across = LinearLayout(context).apply { orientation = LinearLayout.HORIZONTAL }
        across.addView(smith.view, LinearLayout.LayoutParams(px(200), -1))
        across.addView(centre, LinearLayout.LayoutParams(0, -1, 1f).apply { leftMargin = px(8); rightMargin = px(8) })
        across.addView(View(context), LinearLayout.LayoutParams(px(80), -1))
        page.addView(across, LinearLayout.LayoutParams(-1, 0, 1f).apply { topMargin = px(8); bottomMargin = px(8) })

        val actions = LinearLayout(context).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_HORIZONTAL }
        actions.addView(strike, LinearLayout.LayoutParams(px(230), px(46)))
        actions.addView(auto, LinearLayout.LayoutParams(px(200), px(46)).apply { leftMargin = px(12) })
        page.addView(actions)
        addView(page, FrameLayout.LayoutParams(-1, -1))

        addView(fx, FrameLayout.LayoutParams(-1, -1))
        addView(shade, FrameLayout.LayoutParams(-1, -1))
        val head = LinearLayout(context).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_VERTICAL }
        head.addView(pickerTitle, LinearLayout.LayoutParams(0, -2, 1f))
        head.addView(button("BACK", R.drawable.btn_fantasy) { hidePicker() }, LinearLayout.LayoutParams(px(92), px(38)))
        picker.addView(head)
        picker.addView(ScrollView(context).apply { addView(pickerList) }, LinearLayout.LayoutParams(-1, 0, 1f).apply { topMargin = px(6) })
        addView(picker, FrameLayout.LayoutParams(px(520), -1).apply { gravity = Gravity.CENTER_HORIZONTAL; topMargin = px(20); bottomMargin = px(20) })
        addView(anvil, FrameLayout.LayoutParams(-1, -1))
    }

    // Nothing on the anvil each time the player comes to it.
    fun show() {
        weapon = null; stone = -1; material = -1; note = ""
        anvil.visibility = View.GONE
        hidePicker()
        refresh()
    }

    // The phone's back button: out of a picker first. True if it was used.
    fun back(): Boolean {
        if (anvil.visibility == View.VISIBLE) return true      // mid-strike: the blows have to be finished
        if (picker.visibility != View.VISIBLE) return false
        hidePicker()
        return true
    }

    // --- The state ---------------------------------------------------------------
    private class Info(f: List<String>) {
        val name = f[0]; val damage = f[1]
        val rank = f[4].toInt(); val maxRank = f[5].toInt(); val metal = f[6]
        val fails = f[7].toInt(); val attempts = f[8].toInt(); val chance = f[9].toInt()
        val barsNeed = f[10].toInt(); val barsHeld = f[11].toInt()
        val ironNeed = f[12].toInt(); val ironHeld = f[13].toInt()
        val goldNeed = f[14].toInt(); val goldHeld = f[15].toInt()
        val stonesHeld = f[16].toInt()
        val full = f[17] == "1"; val why = f[18]; val metalIndex = f[19].toInt(); val icon = f.getOrElse(20) { "sword" }
        val crit = (f.getOrNull(21)?.toIntOrNull() ?: 0) / 10f      // percent of auto attempts that end in a critical fail
        val safe = f.getOrNull(22)?.toIntOrNull() ?: 1
        val gap = f.getOrNull(23)?.toIntOrNull() ?: 0               // 1: the metal is one Blacksmith rank above the smith's
    }

    private fun read(): Info? {
        val w = weapon ?: return null
        val f = info(w, stone).split("|")
        return if (f.size >= 20) try { Info(f) } catch (e: Exception) { null } else null
    }

    private fun refresh() {
        val sm = smithInfo().split("|")
        val level = sm.getOrNull(0)?.toIntOrNull() ?: 0; val lk = sm.getOrNull(1)?.toIntOrNull() ?: 0
        spot = sm.getOrNull(2)?.toFloatOrNull() ?: 1f; cool = sm.getOrNull(3)?.toFloatOrNull() ?: 1f
        val perks = sm.getOrNull(5)?.split(";")?.filter { it.isNotEmpty() } ?: emptyList()
        // What the settlement's forge adds at its level, when it adds anything.
        topLine.text = sm.getOrNull(6)?.takeIf { it.isNotEmpty() } ?: "Place a weapon, a mana stone and the metal on the anvil"
        val rankName = sm.getOrNull(7)?.takeIf { it.isNotEmpty() } ?: "Novice"
        val ownMetal = sm.getOrNull(8) ?: ""
        smith.set("${rankName.uppercase()} SMITH",
            "+${6 * level}% to every attempt (Smithing $level of 10). Your metal is $ownMetal. " +
                (if (perks.isEmpty()) "No perks yet: see the skill web." else "Perks: " + perks.joinToString(", ") + "."),
            "LUCK $lk",
            "+${minOf(lk, 20)}% to every attempt, critical fails ${"%.1f".format(0.15f * minOf(lk, 20))}% rarer.")
        var i = read()
        if (i == null) weapon = null
        // What was placed may no longer fit: the stones ran out, or the weapon moved on to a rarer metal.
        if (i != null && stone >= 0 && i.stonesHeld <= 0) { stone = -1; note = "$note Out of that mana stone: place another.".trim(); i = read() }
        if (i != null && material >= 0 && material != i.metalIndex) { material = -1; note = "$note It takes ${i.metal} now: place the new metal.".trim() }

        fill(weaponBox, i?.name, i?.let { "Damage ${it.damage}" }, i?.icon)
        fill(stoneBox, if (stone >= 0) stoneNames[stone] + " stone" else null, i?.takeIf { stone >= 0 }?.let { "${it.stonesHeld} held" } ?: if (stone >= 0) "" else null,
            if (stone >= 0) ItemIcons.stone(stoneNames[stone]) else null)
        fill(materialBox, if (material >= 0 && i != null) cap(i.metal) + " bars" else null, i?.takeIf { material >= 0 }?.let { "${it.barsHeld} held" },
            if (material >= 0 && i != null) ItemIcons.bar(i.metal) else null)

        val ready = i != null && stone >= 0 && material >= 0
        if (i == null || !ready) {
            rankTitle.text = i?.let { if (it.full) "FULLY RANKED" else "${it.metal.uppercase()}  ·  RANK ${it.rank} OF ${it.maxRank}" } ?: ""
            pips.set(0, 0)
            attemptLine.text = when {
                i == null -> "Tap the weapon box to choose what to rank up."
                i.full -> "This weapon has nothing left to gain."
                stone < 0 -> "Now a mana stone: a better one raises the chance."
                else -> "Now the metal: it takes ${i.metal} bars at this rank."
            }
            costLine.text = ""
            riskLine.text = ""
        } else {
            rankTitle.text = if (i.full) "FULLY RANKED" else "${i.metal.uppercase()}  ·  RANK ${i.rank} OF ${i.maxRank}"
            pips.set(i.attempts, i.fails)
            val sure = i.fails + 1 >= i.attempts
            attemptLine.text = if (i.full) "This weapon has nothing left to gain."
                else "Attempt ${i.fails + 1} of ${i.attempts}  ·  " + (if (sure) "this one can't fail" else "about ${i.chance}% to take, more if you strike it well")
            riskLine.setTextColor(if (i.rank <= i.safe || i.crit <= 0f) ContextCompat.getColor(ctx, R.color.rifts_text_dim) else Color.rgb(240, 130, 96))
            riskLine.text = when {
                i.full || sure -> ""
                i.rank <= i.safe -> "Rank ${i.rank} is a safe rank: nothing to lose here."
                i.crit <= 0f -> "No risk of a critical fail."
                else -> (if (i.gap >= 1) "${cap(i.metal)} is above your rank. " else "") +
                    "Critical fail: ${"%.1f".format(i.crit)}% an attempt. The steel cracks and drops 1 or 2 ranks, never below rank ${i.safe}. Blows of 90% rule it out."
            }
            costLine.text = if (i.full) "" else "Each attempt: ${i.barsNeed} ${i.metal} bars" + (if (i.ironNeed > 0) ", ${i.ironNeed} iron bars" else "") +
                ", 1 ${stoneNames[stone]} stone, ${i.goldNeed} gold  ·  you have ${i.goldHeld} gold"
        }
        val short = when {
            i == null || !ready || i.full -> ""
            i.why.isNotEmpty() -> i.why
            i.barsHeld < i.barsNeed -> "Not enough ${i.metal} bars"
            i.ironHeld < i.ironNeed -> "Not enough iron bars"
            i.goldHeld < i.goldNeed -> "Not enough gold"
            else -> ""
        }
        noteLine.text = if (short.isNotEmpty()) short else note
        noteLine.setTextColor(ContextCompat.getColor(ctx, R.color.rifts_gold))
        val go = ready && i != null && !i.full && short.isEmpty()
        for (b in listOf(strike, auto)) { b.isEnabled = go; b.alpha = if (go) 1f else 0.4f }
    }

    private fun fill(b: Box, value: String?, sub: String?, icon: String?) {
        val picture = (icon ?: b.fallback)?.let { ItemIcons.get(ctx, it) }
        if (picture != null) b.icon.setImageBitmap(picture) else b.icon.setImageResource(b.plain)
        b.root.setBackgroundResource(if (value != null) R.drawable.slot_selected else R.drawable.creator_box)
        b.value.text = value ?: "Tap to choose"
        b.value.setTextColor(ContextCompat.getColor(ctx, if (value != null) R.color.rifts_gold_light else R.color.rifts_text_dim))
        b.sub.text = sub ?: ""
    }

    // --- An attempt --------------------------------------------------------------
    private fun startStrike() {
        val done = { blows: FloatArray -> anvil.visibility = View.GONE; attempt(if (blows.isEmpty()) 0f else blows.average().toFloat()) }
        // The smith's Strength, Dexterity and forge, in the rank's metal (temper -3: ForgeCraft::anvilRow).
        val spec = weapon?.let { ForgeAnvilView.Spec.parse(temper(it, stone, -3f)) }
        if (spec != null) anvil.start("Rank up", spec, done) else anvil.start("Rank up", 3, spot, 1.7f * cool, done)
    }

    private fun attempt(accuracy: Float) {
        val w = weapon ?: return
        val before = read() ?: return
        val result = temper(w, stone, accuracy)
        val after = read()
        val gained = result.startsWith("1")
        note = result.substringAfter("|")
        val cx = view.width * 0.5f; val cy = view.height * 0.66f
        if (gained) {
            sound("level_up"); sound("anvil")
            pips.celebrate()
            fx.burst(cx, cy)
            rankTitle.scaleX = 1.5f; rankTitle.scaleY = 1.5f
            rankTitle.animate().scaleX(1f).scaleY(1f).setDuration(650).setInterpolator(android.view.animation.OvershootInterpolator(2.5f)).start()
            view.postDelayed({ refresh() }, 700)     // the pips blaze, then the next rank's row comes up
            rankTitle.text = after?.let { if (it.full) "FULLY RANKED" else "${it.metal.uppercase()}  ·  RANK ${it.rank} OF ${it.maxRank}" } ?: rankTitle.text
            noteLine.text = note
            for (b in listOf(strike, auto)) { b.isEnabled = false; b.alpha = 0.4f }
        } else if (result.startsWith("2")) {
            // A critical fail: the steel cracks, the rank falls and the attempts start again.
            sound("anvil_dull"); sound("hurt")
            fx.crack(cx, cy)
            refresh()
            rankTitle.setTextColor(Color.rgb(255, 90, 70))
            rankTitle.translationX = 14 * dp
            rankTitle.animate().translationX(0f).setDuration(600).setInterpolator(android.view.animation.CycleInterpolator(4f))
                .withEndAction { rankTitle.setTextColor(ContextCompat.getColor(ctx, R.color.rifts_gold_light)) }.start()
            noteLine.setTextColor(Color.rgb(255, 110, 90))
        } else {
            // A spent attempt fills a pip; a refusal (nothing spent) only says why.
            if (after != null && after.fails > before.fails) { sound("anvil_dull"); fx.fizzle(cx, cy) }
            refresh()
        }
    }

    // --- The pickers: the player's own things -------------------------------------
    private fun pickWeapon() {
        val rows = (weapons() ?: emptyArray()).map { it.split("|") }.filter { it.size >= 5 }
        openPicker("YOUR WEAPONS")
        if (rows.isEmpty()) pickerList.addView(text("You have no weapon to work on.", 13f, R.color.rifts_text))
        for (r in rows) {
            val index = r[0].toIntOrNull() ?: continue
            row(r[1] + if (r[4] == "1") "  (in hand)" else "", "Damage ${r[2]}  ·  ${r[3]}", weapon == index, true, r.getOrNull(5)) {
                weapon = index; material = -1; note = ""
                done()
            }
        }
    }

    private fun pickStone() {
        val rows = (stones() ?: emptyArray()).map { it.split("|") }
        openPicker("YOUR MANA STONES")
        for ((i, r) in rows.withIndex()) {
            val held = r.getOrNull(1)?.toIntOrNull() ?: 0
            row("${r[0]} mana stone", "$held held  ·  " + (if (i == 0) "no change to the chance" else "+${5 * i}% chance"), stone == i, held > 0, ItemIcons.stone(r[0])) {
                stone = i; note = ""
                done()
            }
        }
    }

    private fun pickMaterial() {
        val i = read()
        if (i == null) { note = "Choose the weapon first: its rank decides the metal."; refresh(); return }
        openPicker("YOUR BARS")
        for (r in (bars() ?: emptyArray()).map { it.split("|") }.filter { it.size >= 3 }) {
            val index = r[0].toIntOrNull() ?: continue
            val held = r[2].toIntOrNull() ?: 0
            val right = index == i.metalIndex && !i.full
            row("${r[1]} bars", if (right) "$held held  ·  ${i.barsNeed} an attempt" else "$held held  ·  this weapon takes ${i.metal} now",
                material == index, right && held > 0, ItemIcons.bar(r[1])) {
                material = index; note = ""
                done()
            }
        }
    }

    private fun openPicker(title: String) {
        pickerTitle.text = title
        pickerList.removeAllViews()
        shade.visibility = View.VISIBLE
        picker.visibility = View.VISIBLE
    }

    private fun hidePicker() { picker.visibility = View.GONE; shade.visibility = View.GONE }
    private fun done() { sound("steel_down"); hidePicker(); refresh() }

    private fun row(title: String, sub: String, selected: Boolean, enabled: Boolean, icon: String?, click: () -> Unit) {
        val row = LinearLayout(ctx).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            setBackgroundResource(if (selected) R.drawable.slot_selected else R.drawable.creator_box)
            setPadding(px(10), px(5), px(12), px(5))
            alpha = if (enabled) 1f else 0.45f
            isClickable = true
            setOnClickListener { if (enabled) click() }
        }
        row.addView(ImageView(ctx).apply { icon?.let { ItemIcons.get(ctx, it) }?.let { setImageBitmap(it) } }, LinearLayout.LayoutParams(px(52), px(52)))
        val words = LinearLayout(ctx).apply { orientation = LinearLayout.VERTICAL }
        words.addView(text(title, 13f, R.color.rifts_gold_light))
        words.addView(text(sub, 11f, R.color.rifts_text_dim))
        row.addView(words, LinearLayout.LayoutParams(0, -2, 1f).apply { leftMargin = px(10) })
        pickerList.addView(row, LinearLayout.LayoutParams(-1, -2).apply { bottomMargin = px(6) })
    }

    // --- Pieces ------------------------------------------------------------------
    private fun box(label: String, icon: Int, fallback: String?, click: () -> Unit): Box {
        val value = text("Tap to choose", 12f, R.color.rifts_text_dim).apply { gravity = Gravity.CENTER; maxLines = 1; ellipsize = android.text.TextUtils.TruncateAt.END }
        val sub = text("", 10f, R.color.rifts_text_dim).apply { gravity = Gravity.CENTER }
        val root = LinearLayout(ctx).apply {
            orientation = LinearLayout.VERTICAL
            gravity = Gravity.CENTER
            setBackgroundResource(R.drawable.creator_box)
            setPadding(px(8), px(4), px(8), px(4))
            isClickable = true
            setOnClickListener { click() }
        }
        // The picture on the left, the words beside it.
        root.orientation = LinearLayout.HORIZONTAL
        val picture = ImageView(ctx).apply { setImageResource(icon) }
        root.addView(picture, LinearLayout.LayoutParams(px(54), px(54)))
        val words = LinearLayout(ctx).apply { orientation = LinearLayout.VERTICAL; gravity = Gravity.CENTER }
        words.addView(text(label, 10f, R.color.rifts_gold).apply { letterSpacing = 0.12f; setTypeface(typeface, Typeface.BOLD); gravity = Gravity.CENTER })
        words.addView(value, LinearLayout.LayoutParams(-1, -2).apply { topMargin = px(3) })
        words.addView(sub, LinearLayout.LayoutParams(-1, -2))
        root.addView(words, LinearLayout.LayoutParams(0, -2, 1f).apply { leftMargin = px(4) })
        return Box(root, value, sub, picture, icon, fallback)
    }

    private fun cap(s: String) = s.replaceFirstChar { it.uppercase() }

    private fun button(s: String, bg: Int, click: () -> Unit) = Button(ctx).apply {
        text = s
        textSize = 12f
        setBackgroundResource(bg)
        setTextColor(ContextCompat.getColor(ctx, R.color.rifts_text))
        setPadding(0, 0, 0, 0)
        setOnClickListener { click() }
    }

    private fun cinzel() = ResourcesCompat.getFont(ctx, R.font.cinzel) ?: Typeface.DEFAULT_BOLD
    private fun px(v: Int) = (v * dp).toInt()
    private fun text(s: String, size: Float, color: Int) = TextView(ctx).apply {
        text = s
        textSize = size
        setTextColor(ContextCompat.getColor(ctx, color))
    }

    // The attempts for this rank: one pip each, lit as they're spent. The
    // last is ringed in gold: it can't fail. A rank gained sets them all ablaze.
    private class PipsView(c: Context) : View(c) {
        private val dp = resources.displayMetrics.density
        private val p = Paint(Paint.ANTI_ALIAS_FLAG)
        private val dim = Paint(Paint.FILTER_BITMAP_FLAG).apply { alpha = 170 }
        private var total = 0
        private var filled = 0
        private var newest = -1          // the pip just spent, swelling in
        private var newestAt = 0L
        private var blazeAt = 0L         // celebrate(): every pip gold for a moment

        fun set(total: Int, filled: Int) {
            if (total == this.total && filled == this.filled + 1) { newest = filled - 1; newestAt = System.nanoTime() }
            this.total = total; this.filled = filled
            invalidate()
        }

        fun celebrate() { blazeAt = System.nanoTime(); invalidate() }

        override fun onDraw(c: Canvas) {
            if (total <= 0) return
            val now = System.nanoTime()
            val blaze = if (blazeAt > 0) 1f - ((now - blazeAt) / 700e6f) else 0f
            val gap = 5f * dp
            val d = min(height - 6f * dp, (width - gap * (total - 1)) / total).coerceAtMost(15f * dp)
            var x = (width - (d * total + gap * (total - 1))) / 2f + d / 2f
            val y = height / 2f
            var moving = blaze > 0f
            for (i in 0 until total) {
                var r = d / 2f
                val lit = i < filled || blaze > 0f
                if (i == newest) {
                    val t = ((now - newestAt) / 350e6f).coerceIn(0f, 1f)
                    r *= 1f + 0.9f * (1f - t)
                    if (t < 1f) moving = true
                }
                // Each pip a steel socket (the last, which can't fail, in lit gold); a spent one burns with the
                // gold star-gem and a glow round it.
                val grow = 1f + 0.35f * blaze.coerceAtLeast(0f)
                if (lit) {
                    val g = r * 2.2f * grow
                    p.shader = RadialGradient(x, y, g, intArrayOf(if (blaze > 0f) Color.argb(200, 255, 220, 120) else Color.argb(170, 255, 110, 30), Color.argb(0, 255, 110, 30)),
                        null, Shader.TileMode.CLAMP)
                    c.drawCircle(x, y, g, p)
                    p.shader = null
                }
                UiKit.drawSprite(c, context, if (i == total - 1) R.drawable.ui_badge_lit else R.drawable.ui_socket_ring, x, y, d * 1.15f, 0f, if (lit) null else dim)
                if (lit) UiKit.drawSprite(c, context, R.drawable.hud_ultimate, x, y, r * 1.7f * grow)
                x += d + gap
            }
            if (moving) postInvalidateOnAnimation()
        }

    }
}
