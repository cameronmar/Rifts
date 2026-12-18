package com.example.rifts

import android.content.Context
import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.LinearGradient
import android.graphics.Paint
import android.graphics.Path
import android.graphics.Shader
import android.graphics.Typeface
import android.view.Gravity
import android.view.View
import android.widget.Button
import android.widget.FrameLayout
import android.widget.GridLayout
import android.widget.HorizontalScrollView
import android.widget.ImageView
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import androidx.core.content.ContextCompat
import androidx.core.content.res.ResourcesCompat
import kotlin.math.abs
import kotlin.math.roundToInt

// The inventory, laid out the Diablo way: the character's paper doll on the
// left with every one of our equipment slots where it's worn (25: head and
// ears, neck, shoulders, cloak, chest, bracers, both hands, belt, legs,
// shins, feet, three rings on each hand), the pack as a grid of small icon
// squares in the middle, and the picked item's card on the right - with
// what it would change against what's worn in its slot, and EQUIP / TAKE OFF.
// An item goes only in its own slot (Item::getSlot), as our equipment rules
// have it.
//
// Rows: Renderer::gearRows ("E|slot|..." worn, "I|pack index|slot|..." carried).
class InventoryScreen(
    context: Context,
    private val gear: () -> Array<String>?,
    private val equip: (Int) -> Boolean,
    private val unequip: (Int) -> Boolean,
    private val icon: (String) -> Bitmap?,
    private val spellIcon: (String) -> Bitmap?,
    private val knownSpells: () -> Array<String>?,
    private val equippedSpells: () -> Array<String>?,
    private val toggleSpell: (String) -> Unit,
    private val spellSlotsFull: (String) -> Boolean,
    private val isWard: (String) -> Boolean = { false },          // a ward can go on the block (Simulation::setBlockWard)
    private val blockWard: () -> String = { "" },
    private val setBlockWard: (String) -> Unit = {},
    private val header: () -> String,
    private val fresh: () -> BooleanArray?,      // by pack index: not looked at yet
    private val seen: (Int) -> Unit,
    private val sortSaved: () -> Int,
    private val saveSort: (Int) -> Unit,
    private val save: () -> Unit,
    private val close: () -> Unit,
) {
    data class Gear(
        val worn: Boolean, val index: Int, val slot: Int, val name: String, val rank: Int, val armour: Int, val weapon: Int,
        val damage: Float, val defence: Float, val attack: Float, val intel: Float, val con: Float, val block: Float,
        val durability: Float, val maxDurability: Float, val socketsUsed: Int, val sockets: Int, val traits: List<String>
    )

    companion object {
        val slotNames = arrayOf("Head", "Necklace", "Left earring", "Right earring", "Left shoulder", "Right shoulder", "Chest",
            "Left bracer", "Right bracer", "Off hand", "Main hand", "Left ring", "Left ring", "Left ring", "Right ring", "Right ring",
            "Right ring", "Belt", "Left leg", "Right leg", "Left shin", "Right shin", "Left foot", "Right foot", "Cloak")
        // What an empty slot shows on the doll.
        val slotShort = arrayOf("Head", "Neck", "Ear", "Ear", "Shoul", "Shoul", "Chest", "Bracer", "Bracer", "Off", "Main",
            "Ring", "Ring", "Ring", "Ring", "Ring", "Ring", "Belt", "Leg", "Leg", "Shin", "Shin", "Foot", "Foot", "Cloak")
        val rankNames = arrayOf("Standard", "Good", "Fine", "Epic", "Unique", "Legendary", "Mythical")
        val rankColours = intArrayOf(Color.rgb(0x92, 0x95, 0x9B), Color.rgb(0x62, 0xD2, 0x6F), Color.rgb(0x5A, 0xA2, 0xFF),   // grey, green, blue,
            Color.rgb(0xBE, 0x7B, 0xFF), Color.rgb(0xFF, 0xE2, 0x4A), Color.rgb(0xFF, 0x8F, 0x2A), Color.rgb(0xFF, 0x4B, 0x40))   // purple, yellow, orange, red
        private val sorts = arrayOf("Newest", "Rank", "Slot", "Name")
        val armourNames = arrayOf("", "Light", "Medium", "Heavy")
        val weaponNames = arrayOf("", "One-handed", "Two-handed", "Ranged")
        // Where each slot sits on the doll (fractions of its box), and big (1) or small (0).
        private val dollAt = arrayOf(
            floatArrayOf(0.50f, 0.07f, 1f),  // head
            floatArrayOf(0.50f, 0.215f, 0f), // necklace
            floatArrayOf(0.335f, 0.075f, 0f), floatArrayOf(0.665f, 0.075f, 0f),  // earrings
            floatArrayOf(0.27f, 0.21f, 1f), floatArrayOf(0.73f, 0.21f, 1f),      // shoulders
            floatArrayOf(0.50f, 0.37f, 1f),  // chest
            floatArrayOf(0.12f, 0.35f, 1f), floatArrayOf(0.88f, 0.35f, 1f),      // bracers
            floatArrayOf(0.12f, 0.53f, 1f), floatArrayOf(0.88f, 0.53f, 1f),      // off hand, main hand
            floatArrayOf(0.045f, 0.70f, 0f), floatArrayOf(0.045f, 0.80f, 0f), floatArrayOf(0.045f, 0.90f, 0f),  // left rings
            floatArrayOf(0.955f, 0.70f, 0f), floatArrayOf(0.955f, 0.80f, 0f), floatArrayOf(0.955f, 0.90f, 0f),  // right rings
            floatArrayOf(0.50f, 0.525f, 0f), // belt
            floatArrayOf(0.38f, 0.66f, 1f), floatArrayOf(0.62f, 0.66f, 1f),      // legs
            floatArrayOf(0.35f, 0.80f, 0f), floatArrayOf(0.65f, 0.80f, 0f),      // shins
            floatArrayOf(0.33f, 0.93f, 1f), floatArrayOf(0.67f, 0.93f, 1f),      // feet
            floatArrayOf(0.88f, 0.08f, 1f),  // cloak
        )
    }

    private val ctx = context
    private val dp = context.resources.displayMetrics.density
    private var items: List<Gear> = emptyList()
    private var picked: Gear? = null
    private var pickedSpell: String? = null
    private var filter = "ALL"
    private var sort = 0
    private var isNew = BooleanArray(0)
    private val sortRow = LinearLayout(context).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_VERTICAL }

    private val headerText = text("", 11f, R.color.rifts_gold_light)
    private val doll = FrameLayout(context)
    private val grid = GridLayout(context).apply { columnCount = 6 }
    private val card = LinearLayout(context).apply { orientation = LinearLayout.VERTICAL; setPadding(px(10), px(8), px(10), px(8)) }
    private val cardActions = LinearLayout(context).apply { orientation = LinearLayout.HORIZONTAL; setPadding(px(8), 0, px(8), px(8)) }
    private val tabs = LinearLayout(context).apply { orientation = LinearLayout.HORIZONTAL }

    val view = FrameLayout(context).apply {
        setBackgroundResource(R.drawable.screen_backdrop_ornate)
        isClickable = true
        visibility = View.GONE
        val page = LinearLayout(context).apply { orientation = LinearLayout.VERTICAL; setPadding(px(18), px(6), px(18), px(6)) }
        val top = LinearLayout(context).apply {
            orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_VERTICAL
            setBackgroundResource(R.drawable.tab_active); setPadding(px(16), px(2), px(6), px(2))
        }
        top.addView(text("INVENTORY", 14f, R.color.rifts_gold).apply { typeface = cinzel() })
        top.addView(headerText, LinearLayout.LayoutParams(0, -2, 1f).apply { leftMargin = px(14) })
        top.addView(button("SAVE", R.drawable.pause_row_button, 10f) { save() }, LinearLayout.LayoutParams(px(70), px(32)).apply { rightMargin = px(4) })
        top.addView(button("CLOSE", R.drawable.btn_fantasy, 10f) { close() }, LinearLayout.LayoutParams(px(80), px(32)))
        page.addView(top)

        val body = LinearLayout(context).apply { orientation = LinearLayout.HORIZONTAL }
        // The doll.
        body.addView(LinearLayout(context).apply {
            setBackgroundResource(R.drawable.panel_card)
            setPadding(px(14), px(14), px(14), px(14))
            addView(FrameLayout(context).apply {
                addView(Silhouette(context), FrameLayout.LayoutParams(-1, -1))
                addView(doll, FrameLayout.LayoutParams(-1, -1))
            }, LinearLayout.LayoutParams(-1, -1))
        }, LinearLayout.LayoutParams(0, -1, 1.15f))
        // The pack.
        body.addView(LinearLayout(context).apply {
            orientation = LinearLayout.VERTICAL
            setBackgroundResource(R.drawable.panel_card)
            setPadding(px(12), px(12), px(12), px(12))
            addView(tabs, LinearLayout.LayoutParams(-1, -2))
            addView(sortRow, LinearLayout.LayoutParams(-1, px(26)))
            addView(ScrollView(context).apply { addView(grid) }, LinearLayout.LayoutParams(-1, 0, 1f).apply { topMargin = px(4) })
        }, LinearLayout.LayoutParams(0, -1, 1.15f).apply { leftMargin = px(8) })
        // The card.
        body.addView(LinearLayout(context).apply {
            orientation = LinearLayout.VERTICAL
            setBackgroundResource(R.drawable.panel_card)
            addView(ScrollView(context).apply { addView(card) }, LinearLayout.LayoutParams(-1, 0, 1f))
            addView(cardActions, LinearLayout.LayoutParams(-1, -2))
        }, LinearLayout.LayoutParams(0, -1, 1f).apply { leftMargin = px(8) })
        page.addView(body, LinearLayout.LayoutParams(-1, 0, 1f).apply { topMargin = px(6) })
        addView(page, FrameLayout.LayoutParams(-1, -1))
        doll.addOnLayoutChangeListener { _, l, t, r, b, ol, ot, or, ob -> if (r - l != or - ol || b - t != ob - ot) doll.post { buildDoll(); buildGrid() } }
    }

    fun show() {
        picked = null; pickedSpell = null
        sort = sortSaved().coerceIn(0, 3)
        refresh()
    }

    private fun parse(): List<Gear> = (gear() ?: emptyArray()).mapNotNull { r ->
        val f = r.split("|")
        if (f[0] != "E" && f[0] != "I") return@mapNotNull null
        val worn = f[0] == "E"
        val o = if (worn) 1 else 2   // where the shared fields start
        if (f.size < o + 16) return@mapNotNull null
        fun fl(i: Int) = f[o + i].toFloatOrNull() ?: 0f
        Gear(worn, if (worn) -1 else f[1].toInt(), f[o].toInt(), f[o + 1], f[o + 2].toInt(), f[o + 3].toInt(), f[o + 4].toInt(),
            fl(5), fl(6), fl(7), fl(8), fl(9), fl(10), fl(11), fl(12), f[o + 13].toIntOrNull() ?: 0, f[o + 14].toIntOrNull() ?: 0,
            f.getOrElse(o + 15) { "" }.split(";").filter { it.isNotEmpty() })
    }

    private fun refresh() {
        items = parse()
        isNew = fresh() ?: BooleanArray(0)
        headerText.text = header()
        // Keep the pick across a refresh (it may have moved between worn and carried).
        picked = picked?.let { p -> items.firstOrNull { it.name == p.name && it.slot == p.slot && it.worn == p.worn } }
        buildDoll()
        buildTabs()
        buildGrid()
        buildCard()
    }

    // --- The doll ----------------------------------------------------------------
    private fun buildDoll() {
        doll.removeAllViews()
        val w = doll.width; val h = doll.height
        if (w <= 0 || h <= 0) return
        val big = minOf(px(42), (h / 7.2f).toInt()); val small = (big * 0.72f).toInt()
        for (slot in dollAt.indices) {
            val at = dollAt[slot]
            val size = if (at[2] > 0.5f) big else small
            val g = items.firstOrNull { it.worn && it.slot == slot }
            val tile = tile(g?.let { icon(it.name) } ?: slotPicture(slot), g?.rank ?: -1, g != null && picked == g, "", dim = g == null)
            if (g == null) tile.contentDescription = "Empty: ${slotShort[slot]}"
            tile.setOnClickListener { picked = g ?: Gear(true, -1, slot, "", -1, 0, 3, 0f, 0f, 0f, 0f, 0f, 0f, 0f, 0f, 0, 0, emptyList()); pickedSpell = null; buildDoll(); buildGrid(); buildCard() }
            val lp = FrameLayout.LayoutParams(size, size)
            lp.leftMargin = (at[0] * w - size / 2f).roundToInt().coerceIn(0, w - size)
            lp.topMargin = (at[1] * h - size / 2f).roundToInt().coerceIn(0, h - size)
            doll.addView(tile, lp)
        }
    }

    // An empty doll slot shows what goes there, dimmed (assets/ui/icons, and tools/ui/kit_sheets.py's slot_*).
    private val slotPictures = HashMap<Int, Bitmap?>()
    private fun slotPicture(slot: Int): Bitmap? = slotPictures.getOrPut(slot) {
        val asset = when (slot) { 0 -> "helm"; 6 -> "cuirass"; 7, 8 -> "bracers"; 9 -> "shield"; 10 -> "sword"; 18, 19, 20, 21 -> "greaves"; 22, 23 -> "boots"; else -> null }
        val res = when (slot) { 1 -> R.drawable.slot_neck; 2, 3 -> R.drawable.slot_ear; 4, 5 -> R.drawable.slot_shoulder
            in 11..16 -> R.drawable.slot_ring; 17 -> R.drawable.slot_belt; 24 -> R.drawable.slot_cloak; else -> 0 }
        if (asset != null) try { ctx.assets.open("ui/icons/$asset.png").use { BitmapFactory.decodeStream(it) } } catch (e: Exception) { null }
        else if (res != 0) UiKit.sprite(ctx, res) else null
    }

    // A faint figure behind the slots: a plate of gold pressed into the panel, lit from above.
    private class Silhouette(c: Context) : View(c) {
        private val p = Paint(Paint.ANTI_ALIAS_FLAG)
        override fun onDraw(canvas: Canvas) {
            val w = width.toFloat(); val h = height.toFloat()
            val cx = w / 2
            p.shader = LinearGradient(0f, 0f, 0f, h, Color.argb(34, 240, 205, 120), Color.argb(10, 150, 110, 40), Shader.TileMode.CLAMP)
            canvas.drawCircle(cx, h * 0.08f, h * 0.06f, p)
            val body = Path().apply {
                moveTo(cx - w * 0.17f, h * 0.17f); lineTo(cx + w * 0.17f, h * 0.17f)
                lineTo(cx + w * 0.32f, h * 0.48f); lineTo(cx + w * 0.26f, h * 0.50f); lineTo(cx + w * 0.15f, h * 0.33f)
                lineTo(cx + w * 0.13f, h * 0.55f); lineTo(cx + w * 0.17f, h * 0.97f); lineTo(cx + w * 0.05f, h * 0.97f)
                lineTo(cx, h * 0.62f); lineTo(cx - w * 0.05f, h * 0.97f); lineTo(cx - w * 0.17f, h * 0.97f)
                lineTo(cx - w * 0.13f, h * 0.55f); lineTo(cx - w * 0.15f, h * 0.33f); lineTo(cx - w * 0.26f, h * 0.50f)
                lineTo(cx - w * 0.32f, h * 0.48f); close()
            }
            canvas.drawPath(body, p)
            // Its pressed edge: a fine raised rim of gold, faint.
            body.addCircle(cx, h * 0.08f, h * 0.06f, Path.Direction.CW)
            UiKit.metalPath(canvas, body, 1.6f * resources.displayMetrics.density, UiKit.Metal.GOLD, 60)
        }
    }

    // --- The pack ------------------------------------------------------------------
    private val filters = listOf("ALL", "WEAPONS", "ARMOUR", "JEWELLERY", "SPELLS")
    private fun inFilter(g: Gear) = when (filter) {
        "WEAPONS" -> g.slot == 9 || g.slot == 10
        "ARMOUR" -> g.armour > 0 || g.slot in listOf(0, 4, 5, 6, 7, 8, 17, 18, 19, 20, 21, 22, 23, 24)
        "JEWELLERY" -> g.slot in listOf(1, 2, 3, 11, 12, 13, 14, 15, 16)
        else -> true
    }

    private fun buildTabs() {
        tabs.removeAllViews()
        val short = mapOf("ALL" to "ALL", "WEAPONS" to "ARMS", "ARMOUR" to "ARMOUR", "JEWELLERY" to "RINGS", "SPELLS" to "SPELLS")
        for (f in filters) tabs.addView(button(short[f] ?: f, if (f == filter) R.drawable.tab_active else R.drawable.tab_inactive, 8f) {
            filter = f; buildTabs(); buildGrid()
        }.apply { setPadding(0, 0, 0, 0) }, LinearLayout.LayoutParams(0, px(28), 1f).apply { rightMargin = px(2) })
    }

    private fun sorted(list: List<Gear>) = when (sort) {
        1 -> list.sortedWith(compareByDescending<Gear> { it.rank }.thenBy { it.name })
        2 -> list.sortedWith(compareBy<Gear> { it.slot }.thenByDescending { it.rank })
        3 -> list.sortedBy { it.name }
        else -> list.sortedByDescending { it.index }   // the pack adds at its end
    }

    private fun buildSorts() {
        sortRow.removeAllViews()
        sortRow.visibility = if (filter == "SPELLS") View.GONE else View.VISIBLE
        sortRow.addView(text("Sort", 10f, R.color.rifts_text_dim).apply { setPadding(px(4), 0, px(6), 0) })
        for ((i, s) in sorts.withIndex()) sortRow.addView(TextView(ctx).apply {
            text = s; textSize = 11f; gravity = Gravity.CENTER
            setTextColor(ContextCompat.getColor(ctx, if (i == sort) R.color.rifts_gold_light else R.color.rifts_text_dim))
            if (i == sort) paintFlags = paintFlags or Paint.UNDERLINE_TEXT_FLAG
            setOnClickListener { sort = i; saveSort(i); buildGrid() }
        }, LinearLayout.LayoutParams(0, -1, 1f))
    }

    private fun buildGrid() {
        buildSorts()
        grid.removeAllViews()
        val cols = 5
        val cell = ((grid.parent as? View)?.width?.takeIf { it > 0 }?.let { (it - px(4) * cols) / cols } ?: px(44)).coerceAtMost(px(52))
        grid.columnCount = cols
        var n = 0
        fun add(v: View) {
            grid.addView(v, GridLayout.LayoutParams().apply { width = cell; height = cell; setMargins(px(2), px(2), px(2), px(2)) })
            n++
        }
        if (filter == "SPELLS") {
            val on = equippedSpells() ?: emptyArray()
            for (s in knownSpells() ?: emptyArray()) {
                val t = tile(spellIcon(s) ?: UiKit.sprite(ctx, R.drawable.act_magic), if (s in on) 4 else -1, pickedSpell == s, "")
                t.contentDescription = s
                t.setOnClickListener { pickedSpell = s; picked = null; buildGrid(); buildCard() }
                add(t)
            }
        } else {
            for (g in sorted(items.filter { !it.worn && inFilter(it) })) {
                val unseen = isNew.getOrElse(g.index) { false }
                val t = tile(icon(g.name), g.rank, picked == g, "", unseen = unseen)
                t.contentDescription = g.name + if (unseen) ", new" else ""
                t.setOnClickListener { if (unseen) { seen(g.index); isNew[g.index] = false }; picked = g; pickedSpell = null; buildDoll(); buildGrid(); buildCard() }
                add(t)
            }
        }
        // Empty squares fill out the pack, Diablo-style.
        val rows = maxOf(5, (n + cols - 1) / cols)
        while (n < rows * cols) add(tile(null, -1, false, ""))
    }

    // An icon square framed in its rank's colour.
    private fun tile(bmp: Bitmap?, rank: Int, selected: Boolean, label: String, dim: Boolean = false, unseen: Boolean = false): View = FrameLayout(ctx).apply {
        setBackgroundResource(if (selected) R.drawable.slot_selected else if (rank >= 0) R.drawable.slot_filled else R.drawable.slot_empty)
        isClickable = true
        if (bmp != null) addView(ImageView(ctx).apply { setImageBitmap(bmp); scaleType = ImageView.ScaleType.FIT_CENTER; if (dim) alpha = 0.28f },
            FrameLayout.LayoutParams(-1, -1).apply { setMargins(px(4), px(4), px(4), px(4)) })
        else if (label.isNotEmpty()) addView(TextView(ctx).apply {
            text = label; textSize = 7f; gravity = Gravity.CENTER; isSingleLine = true; includeFontPadding = false
            setTextColor(Color.argb(140, 0xED, 0xE6, 0xD6))
        }, FrameLayout.LayoutParams(-1, -1))
        if (rank >= 0 && !dim) addView(RankStrip(ctx, rankColours[rank.coerceIn(0, 6)]),
            FrameLayout.LayoutParams(-1, px(6), Gravity.BOTTOM).apply { setMargins(px(5), 0, px(5), px(3)) })
        if (unseen) addView(TextView(ctx).apply {
            text = "NEW"; textSize = 5.5f; includeFontPadding = false; setTypeface(typeface, Typeface.BOLD)
            setTextColor(Color.rgb(0x2A, 0x1A, 0x08)); setBackgroundColor(Color.rgb(0xF2, 0xC2, 0x4E)); setPadding(px(2), px(1), px(2), px(1))
        }, FrameLayout.LayoutParams(-2, -2, Gravity.TOP or Gravity.START).apply { setMargins(px(2), px(2), 0, 0) })
    }

    // The rank's colour along a tile's foot: enamel laid in a short gold bar.
    private class RankStrip(c: Context, private val colour: Int) : View(c) {
        override fun onDraw(canvas: Canvas) {
            val h = height.toFloat(); val w = h * 0.55f
            val p = Path().apply { moveTo(w, h / 2f); lineTo(width - w, h / 2f) }
            UiKit.metalPath(canvas, p, w * 1.6f)
            UiKit.enamel(canvas, p, colour, w * 0.8f, 255)
        }
    }

    // --- The card ------------------------------------------------------------------
    private fun buildCard() {
        card.removeAllViews(); cardActions.removeAllViews()
        pickedSpell?.let { s ->
            card.addView(text(s, 14f, R.color.rifts_gold_light).apply { typeface = cinzel() })
            val on = (equippedSpells() ?: emptyArray()).contains(s)
            card.addView(text(if (on) "On your spell bar" else "Known spell", 11f, R.color.rifts_text_dim))
            val ward = isWard(s); val onBlock = ward && blockWard() == s
            if (onBlock) card.addView(text("On your block: it comes up whenever you guard, and drains mana while held.", 11f, R.color.rifts_text_dim))
            cardActions.addView(button(if (on) "REMOVE FROM BAR" else "PUT ON SPELL BAR", R.drawable.ui_button_gold_small, 10f) {
                if (on || !spellSlotsFull(s)) { toggleSpell(s); buildGrid(); buildCard() }
                else card.addView(text("Its slots are full (four for skills, two for ultimates).", 11f, R.color.rifts_gold))
            }, if (ward) LinearLayout.LayoutParams(0, px(38), 1f) else LinearLayout.LayoutParams(-1, px(38)))
            if (ward) cardActions.addView(button(if (onBlock) "TAKE OFF BLOCK" else "PUT ON BLOCK", R.drawable.pause_row_button, 10f) {
                setBlockWard(if (onBlock) "" else s); buildCard()
            }, LinearLayout.LayoutParams(0, px(38), 1f).apply { leftMargin = px(6) })
            return
        }
        val g = picked
        if (g == null) { buildTotals(); return }
        if (g.name.isEmpty()) {   // an empty slot
            card.addView(text(slotNames[g.slot], 14f, R.color.rifts_gold_light).apply { typeface = cinzel() })
            card.addView(text("Nothing worn here.", 11f, R.color.rifts_text_dim))
            val fits = items.filter { !it.worn && it.slot == g.slot }
            card.addView(text(if (fits.isEmpty()) "Nothing in your pack goes here." else "In your pack for this slot: " + fits.joinToString(", ") { it.name }, 11f, R.color.rifts_text).apply { setPadding(0, px(6), 0, 0) })
            return
        }
        card.addView(TextView(ctx).apply {
            text = g.name; textSize = 14f; typeface = cinzel(); setTextColor(rankColours[g.rank.coerceIn(0, 6)])
        })
        val kind = listOfNotNull(rankNames.getOrNull(g.rank), slotNames.getOrNull(g.slot),
            armourNames.getOrNull(g.armour)?.takeIf { it.isNotEmpty() }?.let { "$it armour" },
            weaponNames.getOrNull(g.weapon)?.takeIf { it.isNotEmpty() && (g.slot == 10 || g.slot == 9) }).joinToString("  ·  ")
        card.addView(text(kind, 10f, R.color.rifts_text_dim))
        val other = if (g.worn) null else items.firstOrNull { it.worn && it.slot == g.slot }
        if (!g.worn) card.addView(text(if (other != null) "Compared with your ${other.name}" else "Nothing worn in this slot", 10f, R.color.rifts_text_dim).apply { setPadding(0, px(2), 0, px(4)) })
        fun stat(label: String, v: Float, was: Float?, pct: Boolean = false) {
            if (abs(v) < 0.001f && (was == null || abs(was) < 0.001f)) return
            fun show(x: Float) = if (pct) "${(x * 100).roundToInt()}%" else if (abs(x) >= 10) "${x.roundToInt()}" else String.format("%.1f", x)
            val row = LinearLayout(ctx).apply { orientation = LinearLayout.HORIZONTAL }
            row.addView(text(label, 12f, R.color.rifts_text), LinearLayout.LayoutParams(0, -2, 1f))
            row.addView(text(show(v), 12f, R.color.rifts_gold_light))
            if (was != null) {
                val d = v - was
                if (abs(d) > 0.0005f) row.addView(TextView(ctx).apply {
                    text = "  ${if (d > 0) "+" else "−"}${show(abs(d))}"; textSize = 11f
                    setTextColor(if (d > 0) Color.rgb(120, 210, 110) else Color.rgb(220, 100, 90))
                })
            }
            card.addView(row)
        }
        val o = other
        val cmp = !g.worn
        stat("Damage", g.damage, if (cmp) o?.damage ?: 0f else null)
        stat("Defence", g.defence, if (cmp) o?.defence ?: 0f else null)
        stat("Attack", g.attack, if (cmp) o?.attack ?: 0f else null)
        stat("Intelligence", g.intel, if (cmp) o?.intel ?: 0f else null)
        stat("Constitution", g.con, if (cmp) o?.con ?: 0f else null)
        stat("Block", g.block, if (cmp) o?.block ?: 0f else null, pct = true)
        card.addView(text("Durability ${g.durability.roundToInt()} / ${g.maxDurability.roundToInt()}   ·   Sockets ${g.socketsUsed} / ${g.sockets}", 10f, R.color.rifts_text_dim).apply { setPadding(0, px(6), 0, 0) })
        for (t in g.traits) card.addView(text(t, 11f, R.color.rifts_gold))
        if (g.worn) cardActions.addView(button("TAKE OFF", R.drawable.pause_row_button, 10f) {
            if (unequip(g.slot)) { picked = null; refresh() }
        }, LinearLayout.LayoutParams(0, px(38), 1f))
        else cardActions.addView(button(if (o != null) "EQUIP (SWAP)" else "EQUIP", R.drawable.ui_button_gold_small, 10f) {
            if (equip(g.index)) { picked = null; refresh() }
        }, LinearLayout.LayoutParams(0, px(38), 1f))
        cardActions.addView(button("TOTALS", R.drawable.pause_row_button, 10f) { showTotals() },
            LinearLayout.LayoutParams(px(70), px(38)).apply { leftMargin = px(4) })
    }

    private fun showTotals() { picked = null; pickedSpell = null; buildDoll(); buildGrid(); buildCard() }

    // Nothing picked: what everything worn adds up to, and the effects in play.
    private fun buildTotals() {
        val rows = (gear() ?: emptyArray()).map { it.split("|") }
        card.addView(text("WHAT YOU WEAR", 12f, R.color.rifts_gold).apply { typeface = cinzel() })
        for (t in rows.filter { it[0] == "T" && it.size >= 3 }) {
            val row = LinearLayout(ctx).apply { orientation = LinearLayout.HORIZONTAL; setPadding(0, px(1), 0, px(1)) }
            row.addView(text(t[1], 11f, R.color.rifts_text), LinearLayout.LayoutParams(0, -2, 1f))
            row.addView(text(t[2], 11f, R.color.rifts_gold_light))
            card.addView(row)
        }
        val fx = rows.filter { it[0] == "F" && it.size >= 2 }
        card.addView(text("ACTIVE EFFECTS", 12f, R.color.rifts_gold).apply { typeface = cinzel(); setPadding(0, px(10), 0, px(2)) })
        if (fx.isEmpty()) card.addView(text("None yet.", 10f, R.color.rifts_text_dim))
        for (e in fx) {
            val s = e.drop(1).joinToString("|")
            val warn = s.startsWith("!")
            card.addView(TextView(ctx).apply {
                text = "•  " + s.removePrefix("!"); textSize = 10f; setPadding(0, px(2), 0, px(2))
                setTextColor(if (warn) Color.rgb(220, 110, 90) else ContextCompat.getColor(ctx, R.color.rifts_text))
            })
        }
        card.addView(text("Tap an item or a slot to see it on its own. A rank's colour runs under each icon: " +
            rankNames.indices.joinToString(", ") { rankNames[it] } + ".", 9f, R.color.rifts_text_dim).apply { setPadding(0, px(10), 0, 0) })
    }

    // --- Pieces ------------------------------------------------------------------------
    private fun button(s: String, bg: Int, size: Float, click: () -> Unit) = Button(ctx).apply {
        text = s; textSize = size
        setBackgroundResource(bg)
        setTextColor(ContextCompat.getColor(ctx, R.color.rifts_text))
        setPadding(px(10), 0, px(10), 0)
        minWidth = 0; minimumWidth = 0; minHeight = 0; minimumHeight = 0
        setOnClickListener { click() }
    }
    private fun cinzel() = ResourcesCompat.getFont(ctx, R.font.cinzel) ?: Typeface.DEFAULT_BOLD
    private fun px(v: Int) = (v * dp).toInt()
    private fun text(s: String, size: Float, color: Int) = TextView(ctx).apply {
        text = s; textSize = size; setTextColor(ContextCompat.getColor(ctx, color))
    }
}
