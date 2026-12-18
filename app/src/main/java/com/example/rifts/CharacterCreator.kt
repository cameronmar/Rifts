package com.example.rifts

import android.annotation.SuppressLint
import android.content.Context
import android.graphics.Color
import android.graphics.drawable.GradientDrawable
import android.text.InputFilter
import android.view.Gravity
import android.view.MotionEvent
import android.view.View
import android.view.inputmethod.EditorInfo
import android.view.inputmethod.InputMethodManager
import android.widget.Button
import android.widget.EditText
import android.widget.LinearLayout
import android.widget.SeekBar
import android.widget.TextView

// The character creator screen (layout/character_creator.xml). The engine
// draws the character behind it; every change is sent straight on through
// `preview` so the model updates as the player picks. Indices match the
// native enums: Order (0 Sentinel, 1 Warden, 2 Templar), Origin, StartingKit
// and Attribute in GameEnums.h.
class CharacterCreator(
    private val root: View,
    private val preview: (order: Int, kit: Int, gender: Int, skin: Int, hair: Int, eyes: Int,
                          face: Int, hairStyle: Int, height: Float, build: Float, muscle: Float, bareBody: Boolean,
                          armed: Boolean) -> Unit,
    private val rotate: (degrees: Float) -> Unit,
    private val closeUp: (Boolean) -> Unit,
    private val begin: (name: String, origin: Int, attributes: IntArray, skillNames: Array<String>, skillLevels: IntArray, skipLessons: Boolean) -> Unit,
    private val back: () -> Unit,
) {
    private class Choice(val title: String, val desc: String)

    // What each order stands for; the last line hints at what it trains
    // into its recruits (the bonuses themselves show on Stats and Skills).
    private val orders = listOf(
        Choice("Sentinels", "The watch on the rifts. Sentinels hunt whatever crosses into the realm and end it before it can take root, and in their hands spell and blade are one weapon.\n\"Let us strike first, and strike true.\""),
        Choice("Wardens", "Keepers of the roads and the people on them. Wardens go wherever they are needed and learn whatever the work asks - scout, healer, soldier, smith.\n\"Let us be ready for anything.\""),
        Choice("Templars", "The shield of the realm. Templars hold the line so that others may live, warding the weak with steel and spell alike.\n\"Let our strength stand strong against the tides.\""),
    )
    // Order attribute leans, by Attribute (mirrors Character::applyCreation).
    private val orderAttributes = listOf(
        intArrayOf(10, 0, 0, 10, 10, 0),   // Sentinels: strength (Attack), dexterity, intelligence
        intArrayOf(3, 3, 3, 3, 3, 3),      // Wardens: a little of everything
        intArrayOf(10, 0, 10, 10, 0, 0),   // Templars: strength (Attack), constitution, dexterity
    )
    // Order skill points (Character::kOrderSkillPoints, orderSkillAllowed):
    // Sentinels on attack skills, Templars on the elements' wards; Wardens'
    // just add to the free pool.
    private val orderSkillPoints = 5
    private val orderSkillNames = listOf(
        setOf("Recruit Swordsman", "Recruit Berserker", "Recruit Marksman", "Ember Spark", "Water Jet", "Gust Slash", "Stone Fling"),
        emptySet(),
        setOf("Warmth Ward", "Aqueous Veil", "Zephyr Guard", "Rocky Hide"),
    )
    private val orderSkillPoolName = listOf("Sentinel attack points", "", "Templar ward points")
    private val origins = listOf(
        Choice("Soldier", "Drilled with sword and shield.\nSword skill +3, Strength +1, Constitution +1."),
        Choice("Hedge Mage", "Taught yourself the elements.\nEach element's first spell +1, Intelligence +2."),
        Choice("Smith's Apprentice", "Raised at the anvil.\nSmithing +3, Strength +1, Constitution +1, extra iron and steel."),
        Choice("Hunter", "Lived off the wilds with a bow.\nMarksman +3, Dexterity +2."),
        Choice("Wanderer", "Walked every road there is.\nAthletics +3, Luck +1, Dexterity +1, 150 gold."),
        Choice("Acolyte", "Served at a sanctuary.\nSupport magic +3, Defense +1, Intelligence +1."),
    )
    private val kits = listOf(
        // One line each where it can be, so all five fit the panel without scrolling (the staff was off the bottom).
        Choice("Sword", "One hand; spells from the other."),
        Choice("Greatsword", "Two hands: slow, heavy, wide swings."),
        Choice("Longbow", "Shoot from range; spells from the off hand."),
        Choice("Unarmed", "Fists, kicks and spells. +2 attribute points."),
        Choice("Mage's staff", "Casting only: tap to cast, hold to charge. Fists until your magic wakes."),
    )
    private val attributeNames = listOf("Strength", "Defense", "Constitution", "Dexterity", "Intelligence", "Luck")
    private val attributeHints = listOf(
        "Damage, reach, swing speed", "Damage taken", "Health; heavy armour needs it",
        "Swing speed, damage, reach, criticals", "Spell power and mana", "Drops and criticals",
    )
    // Origin attribute leans, by Attribute (mirrors Character::applyCreation).
    private val originAttributes = listOf(
        intArrayOf(1, 0, 1, 0, 0, 0), intArrayOf(0, 0, 0, 0, 2, 0), intArrayOf(1, 0, 1, 0, 0, 0),
        intArrayOf(0, 0, 0, 2, 0, 0), intArrayOf(0, 0, 0, 1, 0, 1), intArrayOf(0, 1, 0, 0, 1, 0),
    )
    // The first skill of every tree (SkillTreeData.h); later tiers open in
    // game once these reach level 5.
    private class SkillChoice(val name: String, val label: String)
    private val skillGroups = listOf(
        "Weapons" to listOf(
            SkillChoice("Recruit Swordsman", "One-handed"), SkillChoice("Recruit Berserker", "Two-handed"),
            SkillChoice("Recruit Marksman", "Bow"), SkillChoice("Recruit Defender", "Shield"),
        ),
        "Fire" to listOf(SkillChoice("Ember Spark", "Attack"), SkillChoice("Warmth Ward", "Defence"), SkillChoice("Kindled Heart", "Passive")),
        "Water" to listOf(SkillChoice("Water Jet", "Attack"), SkillChoice("Aqueous Veil", "Defence"), SkillChoice("Flowing Vigor", "Passive")),
        "Wind" to listOf(SkillChoice("Gust Slash", "Attack"), SkillChoice("Zephyr Guard", "Defence"), SkillChoice("Light Step", "Passive")),
        "Earth" to listOf(SkillChoice("Stone Fling", "Attack"), SkillChoice("Rocky Hide", "Defence"), SkillChoice("Sturdy Stance", "Passive")),
        "Crafts and arts" to listOf(
            SkillChoice("Novice Blacksmith", "Smithing"), SkillChoice("Novice Enchanter", "Enchanting"),
            SkillChoice("Novice Warden", "Support magic"), SkillChoice("Novice Conjurer", "Summoning"),
            SkillChoice("Novice Alterist", "Alteration"), SkillChoice("Novice Shaper", "Transfiguration"),
            SkillChoice("Novice Athlete", "Athletics"), SkillChoice("Novice Shadow", "Sneak"),
            SkillChoice("Novice Locksmith", "Lockpicking"), SkillChoice("Novice Appraiser", "Appraisal"),
            SkillChoice("Novice Cartographer", "Cartography"),
        ),
    )
    private val skillList = skillGroups.flatMap { it.second }
    // Origin skill leans (mirrors Character::applyCreation).
    private val originSkills = listOf(
        mapOf("Recruit Swordsman" to 3),
        mapOf("Ember Spark" to 1, "Water Jet" to 1, "Gust Slash" to 1, "Stone Fling" to 1),
        mapOf("Novice Blacksmith" to 3),
        mapOf("Recruit Marksman" to 3),
        mapOf("Novice Athlete" to 3),
        mapOf("Novice Warden" to 3),
    )
    // Colours: 0 keeps the body texture's own.
    private val skinTones = intArrayOf(0, 0xF6D5C3, 0xE3B08F, 0xC98B62, 0xA2683F, 0x7B4A2B, 0x55321D, 0x3A2215)
    private val hairColors = intArrayOf(0, 0x17110E, 0x3A2719, 0x7A4A22, 0x8E3B1C, 0xD8B56A, 0xA9A6A1, 0xEDEBE4)
    private val eyeColors = intArrayOf(0, 0x3B2414, 0x7A5A2A, 0x4E7A3A, 0x3D6FA8, 0x7C8A96, 0xB8862A, 0x5B4A8A)
    // Body types (Cameron, 18 Dec 2026: four whole people per gender; claude/body-types.md, placeholder names).
    // Sent in the preview call's face slot; the tattoo in its hairStyle slot (main.cpp creatorUpdate).
    private val bodyNames = listOf(
        listOf("Lean", "Athletic", "Broad", "Heavy"),
        listOf("Lean", "Athletic", "Strong", "Sturdy"),
    )
    // Tattoos [placeholder designs], inked on the arms and shoulders.
    private val tattooNames = listOf("None", "Banded arms", "Rune sleeve", "Shoulder mark")
    private val randomNames = listOf(
        "Aren", "Kaela", "Doran", "Mira", "Tamsin", "Corvin", "Ysolde", "Bran",
        "Liora", "Edric", "Senna", "Halric", "Rowan", "Isra", "Caden", "Elowen",
    )

    private val creationPoints = 30   // Character::kCreationAttributePoints
    private val creationSkillPoints = 10   // Character::kCreationSkillPoints
    private var order = 1
    private var origin = 0
    private var kit = 0
    private var gender = 0   // Gender: 0 male, 1 female
    private var skin = 0
    private var hair = 0
    private var eyes = 0
    private var body = 1   // Appearance::bodyType
    private var tattoo = 0
    private var height = 1.0f
    private var build = 1.0f
    private var muscle = 0.0f   // -0.5 lean .. 1 heavily muscled
    private val attributes = IntArray(6)
    private val skills = IntArray(skillList.size)
    private var tab = 0
    // Last picked on the Look tab was a face, hair, skin or eye choice: the
    // camera moves in on the face (body, height and build pull back out).
    private var faceFocus = false

    private val context: Context = root.context
    private val density = context.resources.displayMetrics.density
    private val tabs: LinearLayout = root.findViewById(R.id.creator_tabs)
    private val content: LinearLayout = root.findViewById(R.id.creator_panel_content)
    private val title: TextView = root.findViewById(R.id.creator_panel_title)
    private val hint: TextView = root.findViewById(R.id.creator_panel_hint)
    private val summary: TextView = root.findViewById(R.id.creator_summary)
    private val nameField: EditText = root.findViewById(R.id.creator_name)
    private val tabNames = listOf("Order", "Origin", "Look", "Kit", "Stats", "Skills")

    init {
        tabNames.forEachIndexed { i, label ->
            val b = Button(context).apply {
                text = label
                textSize = 11f
                maxLines = 1
                setOnClickListener { showTab(i) }
            }
            tabs.addView(b, LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, dp(42)).apply { topMargin = dp(4) })
        }
        nameField.filters = arrayOf(InputFilter.LengthFilter(20), InputFilter { src, start, end, _, _, _ ->
            val kept = src.subSequence(start, end).filter { it.isLetterOrDigit() || it == ' ' || it == '\'' || it == '-' }
            if (kept.length == end - start) null else kept
        })
        nameField.setOnEditorActionListener { v, actionId, _ ->
            if (actionId == EditorInfo.IME_ACTION_DONE) { hideKeyboard(v); v.clearFocus() }
            false
        }
        root.findViewById<Button>(R.id.creator_random_name).setOnClickListener { nameField.setText(randomNames.random()) }
        root.findViewById<Button>(R.id.creator_back).setOnClickListener { hideKeyboard(nameField); back() }
        root.findViewById<Button>(R.id.creator_begin).setOnClickListener { onBegin() }
        root.findViewById<Button>(R.id.creator_lessons).setOnClickListener { skipLessons = !skipLessons; showLessons() }
        setupDrag(root.findViewById(R.id.creator_drag_area))
    }

    // The first fight's lessons (Tutorial.h): on for a new player; skipping leaves only the magic's waking.
    private var skipLessons = false
    private fun showLessons() {
        root.findViewById<Button>(R.id.creator_lessons).text = if (skipLessons) "Lessons: skip (I know how to fight)" else "Lessons: on"
    }

    // Fresh choices each time the screen opens.
    fun open() {
        skipLessons = false
        showLessons()
        faceFocus = false
        order = 1; origin = 0; kit = 0; gender = 0; skin = 0; hair = 0; eyes = 0; body = 1; tattoo = 0; height = 1.0f; build = 1.0f; muscle = 0.0f
        attributes.fill(0)
        skills.fill(0)
        nameField.setText(randomNames.random())
        showTab(0)
    }

    private fun onBegin() {
        val name = nameField.text.toString().trim()
        if (name.isEmpty()) {
            UiKit.toast(context, "Give your character a name")
            return
        }
        if (order != 1 && orderSkillUsed() < orderSkillPoints) {
            UiKit.toast(context, "Spend your ${orderSkillPoolName[order]} on the Skills tab first")
            showTab(5)
            return
        }
        hideKeyboard(nameField)
        val picked = skillList.indices.filter { skills[it] > 0 }
        begin(name, origin, attributes.copyOf(),
              picked.map { skillList[it].name }.toTypedArray(), IntArray(picked.size) { skills[picked[it]] }, skipLessons)
    }

    @SuppressLint("ClickableViewAccessibility")
    private fun setupDrag(area: View) {
        var lastX = 0f
        area.setOnTouchListener { _, e ->
            when (e.actionMasked) {
                MotionEvent.ACTION_DOWN -> lastX = e.x
                MotionEvent.ACTION_MOVE -> {
                    rotate((e.x - lastX) / density * 0.9f)
                    lastX = e.x
                }
            }
            true
        }
    }

    private fun sendPreview() {
        // The Look tab shows the bare body so skin, hair and shape read clearly;
        // the weapon comes out from the Kit tab on.
        preview(order, kit, gender, skin, hair, eyes, body, tattoo, height, build, muscle, tab == 2, tab >= 3)
        summary.text = "${orders[order].title}  ·  ${origins[origin].title}\n${kits[kit].title}"
        closeUp(tab == 2 && faceFocus)
    }

    private fun showTab(index: Int) {
        if (index != tab) faceFocus = false
        tab = index
        for (i in 0 until tabs.childCount) {
            val selected = i == index
            tabs.getChildAt(i).setBackgroundResource(if (selected) R.drawable.pause_row_button_primary else R.drawable.pause_row_button)
            (tabs.getChildAt(i) as Button).setTextColor(context.getColor(if (selected) R.color.rifts_gold_light else R.color.rifts_text_dim))
        }
        content.removeAllViews()
        when (index) {
            0 -> choiceList("Choose your order", "Your order sets your quests, ranks and first armour. Your skills decide what you become.",
                            orders, { order }) { if (order != it) skills.fill(0); order = it }   // pools differ by order
            1 -> choiceList("Origin", "Where you came from before your order found you.", origins, { origin }) { origin = it }
            2 -> lookPanel()
            3 -> choiceList("Starting weapon", "Every weapon can be learned later; this is the one in your hand.", kits, { kit }) { kit = it }
            4 -> attributePanel()
            5 -> skillPanel()
        }
        sendPreview()
    }

    private fun choiceList(heading: String, sub: String, choices: List<Choice>, current: () -> Int, pick: (Int) -> Unit) {
        title.text = heading.uppercase()
        hint.text = sub
        choices.forEachIndexed { i, c ->
            val card = LinearLayout(context).apply {
                orientation = LinearLayout.VERTICAL
                setPadding(dp(10), dp(6), dp(10), dp(7))
                background = cardBackground(i == current())
                setOnClickListener {
                    pick(i)
                    showTab(tab)
                }
            }
            card.addView(TextView(context).apply {
                text = c.title
                textSize = 13f
                setTextColor(context.getColor(R.color.rifts_gold))
                paint.isFakeBoldText = true
            })
            card.addView(TextView(context).apply {
                text = c.desc
                textSize = 10.5f
                setTextColor(context.getColor(R.color.rifts_text))
            })
            content.addView(card, LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT,
                LinearLayout.LayoutParams.WRAP_CONTENT).apply { topMargin = dp(5) })
        }
    }

    private fun lookPanel() {
        title.text = "APPEARANCE"
        hint.text = "Armour is set aside while you choose."
        sectionLabel("Body")
        optionRows(listOf("Male", "Female"), gender) { gender = it; faceFocus = false }
        sectionLabel("Body type")
        optionRows(bodyNames[gender], body) { body = it; faceFocus = false }
        sectionLabel("Skin")
        swatchRow(skinTones, { skin }) { skin = it; faceFocus = true }
        sectionLabel("Hair colour")
        swatchRow(hairColors, { hair }) { hair = it; faceFocus = true }
        sectionLabel("Tattoos")
        optionRows(tattooNames, tattoo) { tattoo = it; faceFocus = false }
    }

    // Toggle cards, two per row.
    private fun optionRows(labels: List<String>, current: Int, pick: (Int) -> Unit) {
        labels.chunked(2).forEachIndexed { r, pair ->
            val row = LinearLayout(context).apply { orientation = LinearLayout.HORIZONTAL }
            pair.forEachIndexed { c, label ->
                val i = r * 2 + c
                row.addView(TextView(context).apply {
                    text = label
                    textSize = 12f
                    gravity = Gravity.CENTER
                    setTextColor(context.getColor(if (i == current) R.color.rifts_gold_light else R.color.rifts_text))
                    background = cardBackground(i == current)
                    setOnClickListener { pick(i); showTab(tab) }
                }, LinearLayout.LayoutParams(0, dp(32), 1f).apply { if (c == 0) marginEnd = dp(6) })
            }
            content.addView(row, LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT,
                LinearLayout.LayoutParams.WRAP_CONTENT).apply { if (r > 0) topMargin = dp(5) })
        }
    }

    private fun sectionLabel(text: String) {
        content.addView(TextView(context).apply {
            this.text = text
            textSize = 11f
            setTextColor(context.getColor(R.color.rifts_gold))
            paint.isFakeBoldText = true
            setPadding(0, dp(6), 0, dp(3))
        })
    }

    private fun swatchRow(palette: IntArray, current: () -> Int, pick: (Int) -> Unit) {
        val row = LinearLayout(context).apply { orientation = LinearLayout.HORIZONTAL }
        palette.forEach { c ->
            val selected = c == current()
            val swatch = View(context).apply {
                // The colour in a steel-and-gold socket ring, lit when it's the chosen one.
                background = UiKit.swatch(context, GradientDrawable().apply {
                    if (c == 0) {
                        // "As made": the texture's own colour.
                        colors = intArrayOf(Color.parseColor("#E6BBA6"), Color.parseColor("#6B5236"))
                        gradientType = GradientDrawable.LINEAR_GRADIENT
                    } else setColor(Color.rgb(c shr 16 and 0xFF, c shr 8 and 0xFF, c and 0xFF))
                }, selected, dp(5))
                contentDescription = if (c == 0) "Natural" else String.format("#%06X", c)
                setOnClickListener {
                    pick(c)
                    showTab(tab)
                }
            }
            row.addView(swatch, LinearLayout.LayoutParams(dp(26), dp(26)).apply { marginEnd = dp(5) })
        }
        content.addView(row)
    }

    private fun slider(label: String, value: Float, min: Float, max: Float, set: (Float) -> Unit) {
        sectionLabel(label)
        val bar = SeekBar(context).apply {
            this.max = 100
            progress = ((value - min) / (max - min) * 100f).toInt()
            // A recessed steel track and a lit ring for the thumb, not the theme's flat line and dot.
            progressDrawable = context.getDrawable(R.drawable.slider_track)
            thumb = context.getDrawable(R.drawable.slider_thumb)
            minimumHeight = (12 * resources.displayMetrics.density).toInt()
            maxHeight = (12 * resources.displayMetrics.density).toInt()
            setOnSeekBarChangeListener(object : SeekBar.OnSeekBarChangeListener {
                override fun onProgressChanged(sb: SeekBar, p: Int, fromUser: Boolean) {
                    if (!fromUser) return
                    set(min + (max - min) * p / 100f)
                    sendPreview()
                }
                override fun onStartTrackingTouch(sb: SeekBar) {}
                override fun onStopTrackingTouch(sb: SeekBar) {}
            })
        }
        content.addView(bar)
    }

    private fun attributePanel() {
        val left = creationPoints - attributes.sum()
        title.text = "ATTRIBUTES"
        hint.text = "$left of $creationPoints points left. Hold + or - for 5. Unspent points keep."
        attributeNames.forEachIndexed { i, name ->
            val row = LinearLayout(context).apply {
                orientation = LinearLayout.HORIZONTAL
                gravity = Gravity.CENTER_VERTICAL
                setPadding(dp(8), dp(3), dp(4), dp(3))
                background = cardBackground(attributes[i] > 0)
            }
            val labels = LinearLayout(context).apply { orientation = LinearLayout.VERTICAL }
            labels.addView(TextView(context).apply {
                text = name
                textSize = 12f
                setTextColor(context.getColor(R.color.rifts_gold))
            })
            val fromOrigin = originAttributes[origin][i]
            val fromOrder = orderAttributes[order][i]
            // Where the starting value comes from, under the hint (the
            // number column stays narrow).
            val sources = listOfNotNull(if (fromOrder > 0) "+$fromOrder order" else null,
                                        if (fromOrigin > 0) "+$fromOrigin origin" else null)
            labels.addView(TextView(context).apply {
                text = if (sources.isEmpty()) attributeHints[i] else attributeHints[i] + "  ·  " + sources.joinToString(", ")
                textSize = 9.5f
                setTextColor(context.getColor(R.color.rifts_text_dim))
            })
            row.addView(labels, LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f))
            row.addView(TextView(context).apply {
                text = (attributes[i] + fromOrigin + fromOrder).toString()
                textSize = 13f
                setTextColor(context.getColor(R.color.rifts_text))
            })
            row.addView(stepButton("-", attributes[i] > 0) { step -> attributes[i] -= minOf(step, attributes[i]); showTab(tab) })
            row.addView(stepButton("+", left > 0) { step -> attributes[i] += minOf(step, left); showTab(tab) })
            content.addView(row, LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT,
                LinearLayout.LayoutParams.WRAP_CONTENT).apply { topMargin = dp(4) })
        }
    }

    // How the skill points split: the order's own pool fills first from the
    // skills it allows (as Character::applyCreation spends them).
    private fun freeSkillCap() = creationSkillPoints + if (order == 1) orderSkillPoints else 0
    private fun orderSkillUsed() =
        if (order == 1) 0 else minOf(orderSkillPoints, skillList.indices.filter { skillList[it].name in orderSkillNames[order] }.sumOf { skills[it] })
    private fun freeSkillUsed() = skills.sum() - orderSkillUsed()

    private fun skillPanel() {
        val freeLeft = freeSkillCap() - freeSkillUsed()
        val orderLeft = if (order == 1) 0 else orderSkillPoints - orderSkillUsed()
        title.text = "SKILLS"
        hint.text = buildString {
            append("$freeLeft of ${freeSkillCap()} free points left")
            if (order != 1) append("  ·  $orderLeft of $orderSkillPoints ${orderSkillPoolName[order]} (marked)")
            append(". A skill at 5 opens the next in its tree.")
        }
        val bonuses = originSkills[origin]
        var index = 0
        skillGroups.forEach { (group, choices) ->
            sectionLabel(group)
            choices.forEach { choice ->
                val i = index++
                val row = LinearLayout(context).apply {
                    orientation = LinearLayout.HORIZONTAL
                    gravity = Gravity.CENTER_VERTICAL
                    setPadding(dp(8), dp(2), dp(4), dp(2))
                    background = cardBackground(skills[i] > 0)
                }
                val labels = LinearLayout(context).apply { orientation = LinearLayout.VERTICAL }
                val orderSkill = choice.name in orderSkillNames[order]
                labels.addView(TextView(context).apply {
                    text = if (orderSkill) choice.label + "  \u2726" else choice.label
                    textSize = 12f
                    setTextColor(context.getColor(R.color.rifts_gold))
                })
                labels.addView(TextView(context).apply {
                    text = choice.name
                    textSize = 9.5f
                    setTextColor(context.getColor(R.color.rifts_text_dim))
                })
                row.addView(labels, LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f))
                val bonus = bonuses[choice.name] ?: 0
                row.addView(TextView(context).apply {
                    text = buildString {
                        append(skills[i] + bonus)
                        if (bonus > 0) append("  (+$bonus origin)")
                    }
                    textSize = 11f
                    setTextColor(context.getColor(R.color.rifts_text))
                })
                row.addView(stepButton("-", skills[i] > 0) { step -> skills[i] -= minOf(step, skills[i]); showTab(tab) })
                val canAdd = freeLeft + (if (orderSkill) orderLeft else 0)
                row.addView(stepButton("+", canAdd > 0) { step -> skills[i] += minOf(step, canAdd); showTab(tab) })
                content.addView(row, LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT,
                    LinearLayout.LayoutParams.WRAP_CONTENT).apply { topMargin = dp(3) })
            }
        }
    }

    // Tap steps by one, long-press by five.
    private fun stepButton(label: String, enabled: Boolean, onStep: (Int) -> Unit): Button = Button(context).apply {
        // The gold sign on the kit's small box, not a typed "+" or "-".
        text = ""
        contentDescription = if (label == "-") "Less" else "More"
        setPadding(0, 0, 0, 0)
        background = UiKit.sign(context, label != "-", R.drawable.ui_box, 14)
        stateListAnimator = null
        isEnabled = enabled
        alpha = if (enabled) 1f else 0.35f
        setOnClickListener { onStep(1) }
        setOnLongClickListener { onStep(5); true }
        layoutParams = LinearLayout.LayoutParams(dp(34), dp(32)).apply { marginStart = dp(4) }
    }

    private fun cardBackground(selected: Boolean) = UiKit.box(context, if (selected) UiKit.Box.LIT else UiKit.Box.PLAIN)

    private fun hideKeyboard(v: View) {
        (context.getSystemService(Context.INPUT_METHOD_SERVICE) as InputMethodManager).hideSoftInputFromWindow(v.windowToken, 0)
    }

    private fun dp(v: Int) = (v * density).toInt()
}
