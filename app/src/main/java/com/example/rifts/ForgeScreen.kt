package com.example.rifts

import android.content.Context
import android.graphics.Color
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
import kotlin.math.roundToInt

// The forge, at the anvil. Five boxes sit over it: what to make, the
// technique (what your Smithing has taught you), the metal, the mana stones
// and the properties to work in. Tapping one opens what the player has to
// choose from. With the piece and the metal placed, the range each stat can
// land in shows over the anvil. Then FORGE BY HAND (ForgeAnvilView: your
// blows decide where in each range the stats land, and Luck may carry them
// past the top) or AUTO FORGE (steady, middling work, and no chance for
// Luck). The finished piece comes off the anvil in a burst of light and
// sparks, with where every stat landed. The rank-up screen (RankUpScreen)
// works the same way.
//
// Native side: Renderer::forgeOptions / forgePreview / forgeMake (rows split by '|').
class ForgeScreen(
    context: Context,
    private val sound: (String) -> Unit,
    private val options: () -> Array<String>?,
    private val preview: (Int, Int, Int, Int, Int, Int, Int) -> Array<String>?,
    private val make: (Int, Int, Int, Int, Int, Int, Int, FloatArray) -> Array<String>?,
    private val openUpgrade: () -> Unit,
    private val close: () -> Unit,
    private val testKit: (() -> Unit)? = null   // debug builds only
) {
    private val ctx = context
    private val dp = context.resources.displayMetrics.density
    private val weights = listOf("Light", "Medium", "Heavy")

    // What's on the anvil. blueprint and metal: -1 until placed.
    private var technique = 0
    private var blueprint = -1
    private var metal = -1
    private var stone = 0
    private var stones = 0
    private var mask = 0
    private var weight = 1   // armour: 0 light, 1 medium, 2 heavy
    private var rows: List<List<String>> = emptyList()
    private var maxProps = 1
    private var maxStones = 1
    private var showingResult = false
    private var note = ""

    // fallback: the picture an empty box shows (the first thing on its list), in place of the flat one.
    private class Box(val root: LinearLayout, val value: TextView, val sub: TextView, val icon: ImageView, val plain: Int, val fallback: String?)
    private val itemBox = box("WHAT TO MAKE", R.drawable.ic_sword, null) { pickItem() }
    private val techBox = box("TECHNIQUE", R.drawable.ic_component, "technique") { pickTechnique() }
    private val metalBox = box("METAL", R.drawable.ic_ingot, "bar_iron") { pickMetal() }
    private val stoneBox = box("MANA STONES", R.drawable.ic_stone, "stone_common") { pickStones() }
    private val propBox = box("PROPERTIES", R.drawable.ic_component, "properties") { pickProps() }

    private val header = text("", 12f, R.color.rifts_text)
    private val stageIcon = ImageView(context).apply { visibility = View.GONE }
    private val stageTitle = text("", 18f, R.color.rifts_gold_light).apply { typeface = cinzel() }
    private val stageSub = text("", 11f, R.color.rifts_text_dim)
    private val stageList = LinearLayout(context).apply { orientation = LinearLayout.VERTICAL }
    private val costLine = text("", 11f, R.color.rifts_text)
    private val noteLine = text("", 12f, R.color.rifts_gold)
    private val stage = LinearLayout(context).apply {
        orientation = LinearLayout.VERTICAL
        background = UiKit.box(context, UiKit.Box.PLAIN)
        setPadding(px(16), px(8), px(16), px(8))
    }
    private val hint = text("", 13f, R.color.rifts_text).apply { gravity = Gravity.CENTER; setShadowLayer(6 * dp, 0f, 0f, Color.BLACK) }
    private val play = button("FORGE BY HAND", R.drawable.ui_button_gold_small) { startStrike() }
    private val auto = button("AUTO FORGE", R.drawable.pause_row_button) { finish(FloatArray(0)) }
    private val another = button("FORGE ANOTHER", R.drawable.ui_button_gold_small) { showingResult = false; note = ""; refresh() }
    private val fx = BurstView(context)
    private val smith = SmithPanel(context)
    private val anvil = ForgeAnvilView(context).apply { visibility = View.GONE; isClickable = true; sound = { this@ForgeScreen.sound(it) } }

    private val pickerTitle = text("", 15f, R.color.rifts_gold).apply { typeface = cinzel() }
    private val pickerList = LinearLayout(context).apply { orientation = LinearLayout.VERTICAL }
    private val pickerFoot = LinearLayout(context).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_VERTICAL }
    private val picker = LinearLayout(context).apply {
        orientation = LinearLayout.VERTICAL
        setBackgroundResource(R.drawable.panel_card)
        setPadding(px(22), px(14), px(18), px(14))
        isClickable = true
        visibility = View.GONE
    }
    private val shade = View(context).apply { setBackgroundColor(Color.argb(150, 0, 0, 0)); isClickable = true; visibility = View.GONE; setOnClickListener { closePicker() } }

    val view = FrameLayout(context).apply {
        setBackgroundColor(Color.BLACK)
        isClickable = true
        visibility = View.GONE
        // The anvil itself, the same picture the blows are struck on.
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
        top.addView(text("THE FORGE", 16f, R.color.rifts_gold).apply { typeface = cinzel() })
        top.addView(header, LinearLayout.LayoutParams(0, -2, 1f).apply { leftMargin = px(16) })
        testKit?.let { kit ->
            top.addView(button("TEST KIT", R.drawable.btn_fantasy) {
                kit(); sound("coin")
                postDelayed({ refresh() }, 300)   // the engine hands it out on its next frame
            }, LinearLayout.LayoutParams(px(110), px(38)).apply { rightMargin = px(6) })
        }
        top.addView(button("RANK UP", R.drawable.btn_fantasy) { openUpgrade() }, LinearLayout.LayoutParams(px(104), px(38)).apply { rightMargin = px(6) })
        top.addView(button("BACK", R.drawable.btn_fantasy) { close() }, LinearLayout.LayoutParams(px(92), px(38)))
        page.addView(top)

        val boxes = LinearLayout(context).apply { orientation = LinearLayout.HORIZONTAL }
        for ((i, b) in listOf(itemBox, techBox, metalBox, stoneBox, propBox).withIndex())
            boxes.addView(b.root, LinearLayout.LayoutParams(0, px(66), 1f).apply { if (i > 0) leftMargin = px(6) })
        page.addView(boxes, LinearLayout.LayoutParams(-1, -2).apply { topMargin = px(8) })

        // Over the anvil: the piece, and the range each stat can land in (or where it landed).
        val headRow = LinearLayout(context).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_VERTICAL }
        headRow.addView(stageIcon, LinearLayout.LayoutParams(px(58), px(58)).apply { rightMargin = px(10) })
        val titles = LinearLayout(context).apply { orientation = LinearLayout.VERTICAL }
        titles.addView(stageTitle); titles.addView(stageSub)
        headRow.addView(titles, LinearLayout.LayoutParams(0, -2, 1f))
        stage.addView(headRow)
        stage.addView(ScrollView(context).apply { addView(stageList) }, LinearLayout.LayoutParams(-1, 0, 1f).apply { topMargin = px(2) })
        stage.addView(costLine, LinearLayout.LayoutParams(-1, -2).apply { topMargin = px(2) })
        stage.addView(noteLine)
        val middle = FrameLayout(context)
        middle.addView(stage, FrameLayout.LayoutParams(-1, -1))
        middle.addView(hint, FrameLayout.LayoutParams(-1, -2).apply { gravity = Gravity.CENTER_HORIZONTAL; topMargin = px(40) })
        // Down the left side: the smith's Smithing and Luck, and what each does here.
        val across = LinearLayout(context).apply { orientation = LinearLayout.HORIZONTAL }
        across.addView(smith.view, LinearLayout.LayoutParams(px(200), -1))
        across.addView(middle, LinearLayout.LayoutParams(0, -1, 1f).apply { leftMargin = px(8) })
        page.addView(across, LinearLayout.LayoutParams(-1, 0, 1f).apply { topMargin = px(8); bottomMargin = px(8) })

        val actions = LinearLayout(context).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_HORIZONTAL }
        actions.addView(play, LinearLayout.LayoutParams(px(230), px(46)))
        actions.addView(auto, LinearLayout.LayoutParams(px(200), px(46)).apply { leftMargin = px(12) })
        actions.addView(another, LinearLayout.LayoutParams(px(260), px(46)))
        page.addView(actions)
        addView(page, FrameLayout.LayoutParams(-1, -1))

        addView(fx, FrameLayout.LayoutParams(-1, -1))
        addView(shade, FrameLayout.LayoutParams(-1, -1))
        val head = LinearLayout(context).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_VERTICAL }
        head.addView(pickerTitle, LinearLayout.LayoutParams(0, -2, 1f))
        head.addView(button("DONE", R.drawable.btn_fantasy) { closePicker() }, LinearLayout.LayoutParams(px(92), px(38)))
        picker.addView(head)
        picker.addView(ScrollView(context).apply { addView(pickerList) }, LinearLayout.LayoutParams(-1, 0, 1f).apply { topMargin = px(6) })
        picker.addView(pickerFoot, LinearLayout.LayoutParams(-1, -2).apply { topMargin = px(4) })
        addView(picker, FrameLayout.LayoutParams(px(560), -1).apply { gravity = Gravity.CENTER_HORIZONTAL; topMargin = px(16); bottomMargin = px(16) })
        addView(anvil, FrameLayout.LayoutParams(-1, -1))
    }

    fun show() {
        showingResult = false
        note = ""
        anvil.visibility = View.GONE
        closePicker()
    }

    // The phone's back button: out of a picker first. True if it was used.
    fun back(): Boolean {
        if (anvil.visibility == View.VISIBLE) return true      // mid-forging: the blows have to be finished
        if (picker.visibility != View.VISIBLE) return false
        closePicker()
        return true
    }

    private fun row(kind: String, index: Int) = rows.firstOrNull { it[0] == kind && it[1] == "$index" }
    private fun armour(b: List<String>?) = b?.getOrNull(4) == "1"

    private fun refresh() {
        rows = (options() ?: emptyArray()).map { it.split("|") }
        val s = rows.firstOrNull { it[0] == "S" }
        if (s != null && s.size >= 6) {
            header.text = headerText(s)
            maxStones = s[5].toIntOrNull() ?: 1
        }
        // A technique you haven't learned can't stay picked.
        if (rows.none { it[0] == "T" && it[1] == "$technique" && it[4] == "1" }) technique = 0
        stones = stones.coerceIn(0, maxStones)
        val pv = previewRows()
        maxProps = pv.firstOrNull { it[0] == "C" }?.getOrNull(3)?.toIntOrNull() ?: 1
        // Drop picks past what this smith and technique allow.
        while (Integer.bitCount(mask) > maxProps) mask = mask and (Integer.highestOneBit(mask)).inv()
        if (s != null && s.size >= 6) smith.set(
            "SMITHING ${s[1]}",
            "Stat ceilings, techniques; hot spot +${((ForgeAnvilView.Spec.parse(pv.firstOrNull { it[0] == "A" }?.joinToString("|"))?.smithReach ?: 1f) * 100 - 100).roundToInt()}%. " +
                "Auto: ${pv.firstOrNull { it[0] == "C" }?.getOrNull(8) ?: "0"}% flawed.",
            "LUCK ${s[3]}",
            "By hand: ${pv.firstOrNull { it[0] == "C" }?.getOrNull(5) ?: "0"}% a stat beats its range. Auto: none.")
        // The body and the forge at the anvil by hand (ForgeCraft::anvil, for the piece on it).
        val a = ForgeAnvilView.Spec.parse(pv.firstOrNull { it[0] == "A" }?.joinToString("|"))
        if (a != null) smith.body(
            "STR ${a.strength}  ·  DEX ${a.dexterity}",
            (if (blueprint >= 0 && metal >= 0) "~${a.typicalBlows} blow${if (a.typicalBlows == 1) "" else "s"}. " else "Fewer blows. ") +
                "Misses +${((a.soften - 1f) * 100).roundToInt()}% edge, ${(a.floor * 100).roundToInt()}% floor. Forge Lv ${a.forgeLevel}: reheat ${"%.1f".format(0.3f / a.heatRate)} s.")
        fillBoxes()
        if (!showingResult) buildStage()
    }

    // Two lines at most: with a forge above level 1, what it adds takes the second and the smith's title makes room.
    private fun headerText(s: List<String>): String {
        val forge = s.getOrNull(6) ?: ""
        return if (forge.isEmpty()) "${s[2]} smith  ·  Smithing ${s[1]}  ·  Luck ${s[3]}  ·  ${s[4]}\u00A0gold"
            else "Smithing ${s[1]}  ·  Luck ${s[3]}  ·  ${s[4]}\u00A0gold\n$forge"
    }

    private fun previewRows() =
        (preview(technique, blueprint.coerceAtLeast(0), metal.coerceAtLeast(0), stone, stones, mask, weight) ?: emptyArray()).map { it.split("|") }

    // --- The boxes -----------------------------------------------------------------
    private fun fillBoxes() {
        val b = row("I", blueprint); val t = row("T", technique); val m = row("M", metal); val g = row("G", stone)
        fill(itemBox, b?.let { (if (armour(it)) weights[weight] + " " else "") + it[2] }, b?.let { if (armour(it)) "armour" else "${it[3]} bars" } ?: "",
            b?.let { ItemIcons.slug(it[2]) })
        fill(techBox, t?.get(2), t?.let { "${it[6]} strikes" } ?: "", null)
        fill(metalBox, m?.get(2), m?.let { "${it[3]} bars held" } ?: "", m?.let { ItemIcons.bar(it[2]) })
        fill(stoneBox, if (stones > 0 && g != null) "$stones ${g[2]}" else null, if (stones > 0 && g != null) "${g[3]} held" else "optional, up to $maxStones",
            if (stones > 0 && g != null) ItemIcons.stone(g[2]) else null)
        val chosen = rows.filter { it[0] == "P" && mask and (1 shl it[1].toInt()) != 0 }.map { it[2] }
        fill(propBox, if (chosen.isNotEmpty()) chosen.joinToString(", ") else null, if (chosen.isNotEmpty()) "${chosen.size} of $maxProps" else "optional, up to $maxProps", null)
    }

    private fun fill(b: Box, value: String?, sub: String, icon: String?) {
        val picture = (icon ?: b.fallback)?.let { ItemIcons.get(ctx, it) }
        if (picture != null) b.icon.setImageBitmap(picture) else b.icon.setImageResource(b.plain)
        b.root.setBackgroundResource(if (value != null) R.drawable.slot_selected else R.drawable.creator_box)
        b.value.text = value ?: "Tap to choose"
        b.value.setTextColor(ContextCompat.getColor(ctx, if (value != null) R.color.rifts_gold_light else R.color.rifts_text_dim))
        b.sub.text = sub
    }

    // --- Over the anvil: what it can come out as ---------------------------------------
    private fun buildStage() {
        stageList.removeAllViews()
        stageIcon.visibility = View.GONE
        another.visibility = View.GONE
        play.visibility = View.VISIBLE; auto.visibility = View.VISIBLE
        val placed = blueprint >= 0 && metal >= 0
        stage.visibility = if (placed) View.VISIBLE else View.GONE
        hint.visibility = if (placed) View.GONE else View.VISIBLE
        hint.text = (if (blueprint < 0) "Tap WHAT TO MAKE to choose the piece." else "Now the metal to make it from.") + (if (note.isNotEmpty()) "\n$note" else "")
        var ok = false
        if (placed) {
            val pv = previewRows()
            val t = row("T", technique); val b = row("I", blueprint); val m = row("M", metal)
            stageTitle.text = (if (armour(b)) weights[weight] + " " else "") + "${m?.get(2) ?: ""} ${b?.get(2) ?: ""}"
            stageSub.text = t?.let { "${it[2]}: ${it[3]}" } ?: ""
            stageList.addView(heading("WHAT IT CAN COME OUT AS"))
            for (r in pv.filter { it[0] == "R" }) stageList.addView(rangeRow(r[1], r[2].toFloat(), r[3].toFloat(), null, false))
            val c = pv.firstOrNull { it[0] == "C" }
            if (c != null) {
                val stoneName = row("G", stone)?.get(2) ?: ""
                costLine.text = "Cost: ${c[2]} ${m?.get(2) ?: ""} bars  ·  " +
                    (if (stones > 0) "$stones $stoneName stone${if (stones > 1) "s" else ""}  ·  " else "") + "${c[1]} gold" +
                    "   (by hand, Luck has up to a ${c[5]}% chance a stat of breaking past its range)"
                ok = c.getOrNull(6) == "1"
                noteLine.text = if (!ok) c.getOrElse(7) { "" } else note
            }
        }
        for (b in listOf(play, auto)) { b.isEnabled = ok; b.alpha = if (ok) 1f else 0.4f }
    }

    // --- The forging -------------------------------------------------------------------
    private fun startStrike() {
        val t = row("T", technique)
        val spec = ForgeAnvilView.Spec.parse(previewRows().firstOrNull { it[0] == "A" }?.joinToString("|"))
        val done = { blows: FloatArray -> anvil.visibility = View.GONE; finish(blows) }
        if (spec != null) anvil.start(t?.get(2) ?: "", spec, done)
        else anvil.start(t?.get(2) ?: "", t?.getOrNull(6)?.toIntOrNull() ?: 3, t?.getOrNull(7)?.toFloatOrNull() ?: 1f, t?.getOrNull(8)?.toFloatOrNull() ?: 1.7f, done)
    }

    private fun finish(blows: FloatArray) {
        val made = row("I", blueprint)
        val out = (make(technique, blueprint, metal, stone, stones, mask, weight, blows) ?: emptyArray()).map { it.split("|") }
        val err = out.firstOrNull { it[0] == "E" }
        if (err != null) {
            note = err.getOrElse(1) { "The forge wouldn't take it." }
            refresh()
            return
        }
        showingResult = true
        stageList.removeAllViews()
        stage.visibility = View.VISIBLE; hint.visibility = View.GONE
        val n = out.firstOrNull { it[0] == "N" }
        stageTitle.text = n?.getOrNull(1) ?: ""
        val flawed = n?.getOrNull(3) == "1"
        val barsBack = n?.getOrNull(4)?.toIntOrNull() ?: 0
        val x = out.firstOrNull { it[0] == "X" }
        val acc = x?.getOrNull(2)?.toFloatOrNull() ?: -1f
        stageSub.text = if (flawed) (if (acc < 0f) "A critical fail: the steel cracked in the quench. Every stat came out under its range."
                else "A critical fail: blows that poor (average ${(acc * 100).roundToInt()}% of perfect) cracked the steel. Every stat came out under its range.")
            else if (acc < 0f) "Auto forged: steady work, in the middle of each range. No chance for Luck."
            else "Your blows: ${blows.joinToString("  ·  ") { "${(it * 100).roundToInt()}%" }}  (average ${(acc * 100).roundToInt()}% of perfect)"
        stageList.addView(heading("WHERE IT LANDED"))
        var lucky = 0
        for (r in out.filter { it[0] == "R" }) {
            val over = r.getOrNull(5) == "1"
            if (over) lucky++
            stageList.addView(rangeRow(r[1], r[2].toFloat(), r[3].toFloat(), r[4].toFloat(), over))
        }
        costLine.text = "+${x?.getOrNull(1)?.toFloatOrNull()?.roundToInt() ?: 0} Smithing XP  ·  it's in your inventory"
        noteLine.text = if (flawed) "Flawed." + (if (barsBack > 0) " Salvage gave back $barsBack bar${if (barsBack > 1) "s" else ""}." else " It will still sell.")
            else if (lucky > 0) "Luck! $lucky stat${if (lucky > 1) "s" else ""} broke past the limit." else ""

        // The finished piece comes off the anvil in a burst of light and sparks.
        val picture = made?.let { ItemIcons.get(ctx, ItemIcons.slug(it[2])) }
        stageIcon.visibility = if (picture != null) View.VISIBLE else View.GONE
        if (picture != null) {
            stageIcon.setImageBitmap(picture)
            stageIcon.scaleX = 0.2f; stageIcon.scaleY = 0.2f
            stageIcon.animate().scaleX(1f).scaleY(1f).setDuration(600).setInterpolator(android.view.animation.OvershootInterpolator(3f)).start()
        }
        stageTitle.scaleX = 1.3f; stageTitle.scaleY = 1.3f; stageTitle.pivotX = 0f
        stageTitle.animate().scaleX(1f).scaleY(1f).setDuration(600).start()
        if (flawed) { fx.crack(view.width * 0.5f, view.height * 0.66f); sound("anvil_dull"); sound("hurt") }
        else {
            fx.burst(view.width * 0.5f, view.height * 0.66f, 1f + 0.5f * lucky)
            sound("anvil"); sound(if (lucky > 0 || acc >= 0.8f) "level_up" else "quench")
        }
        play.visibility = View.GONE; auto.visibility = View.GONE; another.visibility = View.VISIBLE

        // Header (gold) and the boxes (bars and stones held) moved.
        rows = (options() ?: emptyArray()).map { it.split("|") }
        rows.firstOrNull { it[0] == "S" }?.let { s -> header.text = headerText(s) }
        fillBoxes()
    }

    // --- The pickers: what the player has to choose from ----------------------------------
    private fun pickItem() {
        openPicker("WHAT TO MAKE")
        val items = rows.filter { it[0] == "I" }
        for (group in items.map { it.getOrElse(5) { "" } }.distinct()) {
            if (group.isNotEmpty()) pickerList.addView(text(group.uppercase(), 10f, R.color.rifts_gold).apply { letterSpacing = 0.12f; setPadding(0, px(6), 0, px(3)) })
            for (b in items.filter { it.getOrElse(5) { "" } == group }) {
                val i = b[1].toInt()
                pickRow(b[2], if (armour(b)) "armour: light, medium or heavy" else "${b[3]} bars", i == blueprint, true, ItemIcons.slug(b[2])) {
                    blueprint = i
                    if (armour(b)) pickWeight() else placed()
                }
            }
        }
    }

    private fun pickWeight() {
        openPicker("HOW HEAVY")
        val about = listOf("Less Defence, more mana", "A bit of everything", "Most Defence, needs Constitution")
        val icon = row("I", blueprint)?.let { ItemIcons.slug(it[2]) }
        for ((i, w) in weights.withIndex()) pickRow(w, about[i], i == weight, true, icon) { weight = i; placed() }
    }

    private fun pickTechnique() {
        openPicker("TECHNIQUE")
        for (t in rows.filter { it[0] == "T" }) {
            val i = t[1].toInt(); val ok = t[4] == "1"
            pickRow(t[2], if (ok) "${t[6]} strikes  ·  ${t[3]}" else "Needs " + t[5].replace(" Blacksmith level ", " Lv "), i == technique, ok, null) { technique = i; placed() }
        }
    }

    private fun pickMetal() {
        openPicker("YOUR BARS")
        for (m in rows.filter { it[0] == "M" }) {
            val i = m[1].toInt(); val ok = m[4] == "1"
            // m[5]: what the smith's Blacksmith rank says of this metal (beyond them, or a risk).
            val smith = m.getOrElse(5) { "" }
            val sub = when {
                !ok && smith.isNotEmpty() && !smith.startsWith("above") -> "${m[3]} held  ·  $smith"
                !ok -> "${m[3]} held  ·  your rank is too low to work it"
                smith.isNotEmpty() -> "${m[3]} held  ·  $smith"
                else -> "${m[3]} held"
            }
            pickRow("${m[2]} bars", sub, i == metal, ok, ItemIcons.bar(m[2])) { metal = i; placed() }
        }
    }

    private fun pickStones() {
        openPicker("YOUR MANA STONES  (up to $maxStones)")
        pickRow("No stones", "Plain metal", stones == 0, true, null) { stones = 0; sound("tap"); pickStones() }
        for (g in rows.filter { it[0] == "G" }) {
            val i = g[1].toInt(); val held = g[3].toIntOrNull() ?: 0
            pickRow("${g[2]} mana stone", "$held held", stones > 0 && stone == i, held > 0, ItemIcons.stone(g[2])) {
                stone = i; if (stones == 0) stones = 1
                sound("tap"); pickStones()
            }
        }
        pickerFoot.addView(text("How many:", 12f, R.color.rifts_text))
        pickerFoot.addView(button("", R.drawable.pause_row_button) { stones = (stones - 1).coerceAtLeast(0); pickStones() }
            .apply { background = UiKit.sign(ctx, false, R.drawable.pause_row_button); contentDescription = "One stone fewer" }, LinearLayout.LayoutParams(px(46), px(38)).apply { leftMargin = px(10) })
        pickerFoot.addView(text("$stones", 15f, R.color.rifts_gold_light).apply { gravity = Gravity.CENTER }, LinearLayout.LayoutParams(px(50), -2))
        pickerFoot.addView(button("", R.drawable.pause_row_button) { stones = (stones + 1).coerceAtMost(maxStones); pickStones() }
            .apply { background = UiKit.sign(ctx, true, R.drawable.pause_row_button); contentDescription = "One stone more" }, LinearLayout.LayoutParams(px(46), px(38)))
    }

    private fun pickProps() {
        openPicker("PROPERTIES  (up to $maxProps)")
        for (p in rows.filter { it[0] == "P" }) {
            val i = p[1].toInt(); val on = mask and (1 shl i) != 0
            pickRow(p[2], if (on) "chosen" else "", on, on || Integer.bitCount(mask) < maxProps, null) {
                mask = if (on) mask and (1 shl i).inv() else mask or (1 shl i)
                sound("tap"); pickProps()
            }
        }
    }

    private fun openPicker(title: String) {
        pickerTitle.text = title
        pickerList.removeAllViews()
        pickerFoot.removeAllViews()
        shade.visibility = View.VISIBLE
        picker.visibility = View.VISIBLE
    }

    private fun closePicker() {
        picker.visibility = View.GONE; shade.visibility = View.GONE
        if (showingResult) fillBoxes() else refresh()
    }

    // A choice made: back to the anvil, and a new piece is a new job.
    private fun placed() { sound("steel_down"); showingResult = false; note = ""; closePicker() }

    private fun pickRow(title: String, sub: String, selected: Boolean, enabled: Boolean, icon: String?, click: () -> Unit) {
        val row = LinearLayout(ctx).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            setBackgroundResource(if (selected) R.drawable.slot_selected else R.drawable.creator_box)
            setPadding(px(10), px(5), px(12), px(5))
            alpha = if (enabled) 1f else 0.45f
            isClickable = true
            setOnClickListener { if (enabled) click() }
        }
        val picture = icon?.let { ItemIcons.get(ctx, it) }
        if (picture != null) row.addView(ImageView(ctx).apply { setImageBitmap(picture) }, LinearLayout.LayoutParams(px(52), px(52)).apply { rightMargin = px(10) })
        val words = LinearLayout(ctx).apply { orientation = LinearLayout.VERTICAL; minimumHeight = px(34); gravity = Gravity.CENTER_VERTICAL }
        words.addView(text(title, 13f, R.color.rifts_gold_light))
        if (sub.isNotEmpty()) words.addView(text(sub, 11f, R.color.rifts_text_dim))
        row.addView(words, LinearLayout.LayoutParams(0, -2, 1f))
        pickerList.addView(row, LinearLayout.LayoutParams(-1, -2).apply { bottomMargin = px(6) })
    }

    // A stat's range as a bar, with where it landed (value) marked.
    private fun rangeRow(name: String, lo: Float, hi: Float, value: Float?, over: Boolean): View {
        val row = LinearLayout(ctx).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_VERTICAL; setPadding(0, px(2), 0, px(2)) }
        val pct = name == "Block" || name == "Critical"
        fun show(v: Float) = if (pct) "${(v * 100).roundToInt()}%" else if (v >= 10) "${v.roundToInt()}" else String.format("%.1f", v)
        val label = if (value == null) "$name   ${show(lo)} – ${show(hi)}" else "$name   ${show(value)}   (${show(lo)} – ${show(hi)})"
        row.addView(text(label, 12f, if (over) R.color.rifts_gold else R.color.rifts_text), LinearLayout.LayoutParams(0, -2, 1f))
        row.addView(RangeBar(ctx, if (value == null) -1f else ((value - lo) / (hi - lo).coerceAtLeast(0.0001f)), over),
            LinearLayout.LayoutParams(0, px(10), 1f).apply { leftMargin = px(10) })
        return row
    }

    private class RangeBar(c: Context, val at: Float, val over: Boolean) : View(c) {
        private val p = android.graphics.Paint(android.graphics.Paint.ANTI_ALIAS_FLAG)
        override fun onDraw(canvas: android.graphics.Canvas) {
            val w = width.toFloat(); val h = height.toFloat(); val r = h / 2
            val inner = w * 0.86f   // the range; past it, Luck's overflow
            UiKit.bar(canvas, context, w, h, 0f, 0)   // the track (Luck's overflow is its last seventh)
            p.shader = android.graphics.LinearGradient(0f, h * 0.2f, 0f, h * 0.8f,
                intArrayOf(Color.argb(40, 120, 90, 30), Color.argb(110, 227, 184, 92), Color.argb(60, 90, 60, 20)), null,
                android.graphics.Shader.TileMode.CLAMP)
            canvas.drawRoundRect(inner, h * 0.2f, w - h * 0.2f, h * 0.8f, h * 0.2f, h * 0.2f, p)
            p.shader = null
            UiKit.metalLine(canvas, inner, h * 0.12f, inner, h * 0.88f, maxOf(1.5f, h * 0.16f), UiKit.Metal.GOLD, 220)
            if (at >= 0f) {
                val x = if (over) inner + (w - inner) * 0.6f else inner * at.coerceIn(0f, 1f)
                UiKit.bar(canvas, context, w, h, x.coerceAtLeast(h) / w, if (over) Color.rgb(255, 236, 150) else Color.rgb(227, 184, 92), track = false)
            }
        }
    }

    // --- Pieces ------------------------------------------------------------------
    private fun box(label: String, icon: Int, fallback: String?, click: () -> Unit): Box {
        val value = text("Tap to choose", 11f, R.color.rifts_text_dim).apply { maxLines = 1; ellipsize = android.text.TextUtils.TruncateAt.END }
        val sub = text("", 9f, R.color.rifts_text_dim).apply { maxLines = 1; ellipsize = android.text.TextUtils.TruncateAt.END }
        val root = LinearLayout(ctx).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            setBackgroundResource(R.drawable.creator_box)
            setPadding(px(7), px(4), px(6), px(4))
            isClickable = true
            setOnClickListener { click() }
        }
        val picture = ImageView(ctx).apply { setImageResource(icon) }
        root.addView(picture, LinearLayout.LayoutParams(px(38), px(38)))
        val words = LinearLayout(ctx).apply { orientation = LinearLayout.VERTICAL }
        words.addView(text(label, 8f, R.color.rifts_gold).apply { letterSpacing = 0.1f; setTypeface(typeface, Typeface.BOLD); maxLines = 1 })
        words.addView(value, LinearLayout.LayoutParams(-1, -2).apply { topMargin = px(1) })
        words.addView(sub, LinearLayout.LayoutParams(-1, -2))
        root.addView(words, LinearLayout.LayoutParams(0, -2, 1f).apply { leftMargin = px(5) })
        return Box(root, value, sub, picture, icon, fallback)
    }

    private fun heading(s: String) = text(s, 10f, R.color.rifts_gold).apply {
        letterSpacing = 0.12f; setTypeface(typeface, Typeface.BOLD); setPadding(0, px(4), 0, px(2))
    }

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
}
