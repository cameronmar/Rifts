package com.example.rifts

import android.os.Bundle
import android.view.DragEvent
import android.view.MotionEvent
import android.view.View
import android.view.ViewGroup
import android.view.WindowInsets
import android.view.WindowInsetsController
import android.widget.*
import com.google.androidgamesdk.GameActivity

class MainActivity : GameActivity() {
    companion object {
        init {
            System.loadLibrary("rifts")
        }
    }

    private lateinit var textLevel: TextView
    private lateinit var textOrder: TextView
    private lateinit var textClass: TextView
    private lateinit var textPersonality: TextView
    private lateinit var barHealth: ProgressBar
    private lateinit var barMana: ProgressBar
    private lateinit var barStamina: ProgressBar

    private lateinit var inventoryView: LinearLayout
    private lateinit var forgeView: FrameLayout
    private lateinit var shopView: LinearLayout
    private lateinit var fortressHqView: LinearLayout
    private lateinit var skillTreeView: LinearLayout
    private lateinit var dialogueView: LinearLayout
    private lateinit var btnPortal: Button
    
    private lateinit var minimapView: ImageView
    private var isMapFullscreen = false
    private val mapUpdateHandler = android.os.Handler(android.os.Looper.getMainLooper())
    
    private lateinit var startScreenView: FrameLayout
    private lateinit var orderSelectView: LinearLayout
    private lateinit var charSelectView: LinearLayout
    
    private var chosenOrder = 0 // 0: SENTINEL, 1: WARDEN, 2: TEMPLAR
    private var chosenGender = 0 // 0: MALE, 1: FEMALE

    private var attackPressStartTime: Long = 0

    enum class UIState { HUD, INVENTORY, FORGE, DIALOGUE, FORTRESS_HQ, SHOP, SKILLS, START_SCREEN, ORDER_SELECT, CHAR_SELECT }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        
        val root = FrameLayout(this)
        addContentView(
            root,
            ViewGroup.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT)
        )

        val hud = layoutInflater.inflate(R.layout.hud_overlay, root, false)
        root.addView(hud)

        inventoryView = layoutInflater.inflate(R.layout.inventory_ui, root, false) as LinearLayout
        root.addView(inventoryView)

        forgeView = layoutInflater.inflate(R.layout.forge_ui, root, false) as FrameLayout
        root.addView(forgeView)

        shopView = layoutInflater.inflate(R.layout.shop_ui, root, false) as LinearLayout
        root.addView(shopView)

        fortressHqView = layoutInflater.inflate(R.layout.fortress_hq_ui, root, false) as LinearLayout
        root.addView(fortressHqView)

        skillTreeView = layoutInflater.inflate(R.layout.skill_tree_ui, root, false) as LinearLayout
        root.addView(skillTreeView)

        startScreenView = layoutInflater.inflate(R.layout.start_screen, root, false) as FrameLayout
        root.addView(startScreenView)

        orderSelectView = layoutInflater.inflate(R.layout.order_selection, root, false) as LinearLayout
        root.addView(orderSelectView)

        charSelectView = layoutInflater.inflate(R.layout.character_selection, root, false) as LinearLayout
        root.addView(charSelectView)

        dialogueView = hud.findViewById(R.id.dialogue_container)

        setupUI(hud)
        setupHQ()
        setupShop()
        setupSkillTree()
        setupStartFlow()
        setupDragAndDrop()
        
        // Start in Start Screen state
        switchUI(UIState.START_SCREEN)
    }

    private fun switchUI(state: UIState) {
        runOnUiThread {
            inventoryView.visibility = if (state == UIState.INVENTORY) View.VISIBLE else View.GONE
            forgeView.visibility = if (state == UIState.FORGE) View.VISIBLE else View.GONE
            shopView.visibility = if (state == UIState.SHOP) View.VISIBLE else View.GONE
            fortressHqView.visibility = if (state == UIState.FORTRESS_HQ) View.VISIBLE else View.GONE
            skillTreeView.visibility = if (state == UIState.SKILLS) View.VISIBLE else View.GONE
            dialogueView.visibility = if (state == UIState.DIALOGUE) View.VISIBLE else View.GONE
            startScreenView.visibility = if (state == UIState.START_SCREEN) View.VISIBLE else View.GONE
            orderSelectView.visibility = if (state == UIState.ORDER_SELECT) View.VISIBLE else View.GONE
            charSelectView.visibility = if (state == UIState.CHAR_SELECT) View.VISIBLE else View.GONE
        }
    }

    private fun setupHQ() {
        fortressHqView.findViewById<Button>(R.id.btn_close_hq).setOnClickListener { switchUI(UIState.HUD) }

        val content = fortressHqView.findViewById<TextView>(R.id.text_hq_content)
        val tabMines = fortressHqView.findViewById<Button>(R.id.btn_hq_mines)
        val tabMissions = fortressHqView.findViewById<Button>(R.id.btn_hq_missions)
        val tabHorde = fortressHqView.findViewById<Button>(R.id.btn_hq_horde)
        val tabRank = fortressHqView.findViewById<Button>(R.id.btn_hq_rank)
        val tabGuild = fortressHqView.findViewById<Button>(R.id.btn_hq_guild)
        val tabSquad = fortressHqView.findViewById<Button>(R.id.btn_hq_squad)
        val infoTabs = listOf(tabMines, tabMissions, tabRank, tabGuild, tabSquad)

        fun activateTab(tab: Button) {
            for (t in infoTabs) {
                t.setBackgroundResource(if (t == tab) R.drawable.tab_active else R.drawable.tab_inactive)
                t.setTextColor(if (t == tab) android.graphics.Color.parseColor("#1A1A1A") else android.graphics.Color.parseColor("#F5F0E6"))
            }
        }

        tabMines.setOnClickListener {
            activateTab(tabMines)
            content.text = getMinesInfoText()
            content.setOnClickListener {
                hireIronMiner()
                content.text = getMinesInfoText()
            }
        }

        tabMissions.setOnClickListener {
            activateTab(tabMissions)
            content.text = getMissionsInfoText()
            content.setOnClickListener {
                dispatchFirstMission()
                content.text = getMissionsInfoText()
            }
        }

        // Not an info tab - jumps straight into horde combat, same as the HUD's gauntlet button.
        tabHorde.setOnClickListener {
            onGauntletClicked()
            switchUI(UIState.HUD)
        }

        tabRank.setOnClickListener {
            activateTab(tabRank)
            content.text = getRankInfoText()
            content.setOnClickListener(null)
        }

        tabGuild.setOnClickListener {
            activateTab(tabGuild)
            val guildName = getGuildName()
            if (guildName == "") {
                content.text = "--- GUILD HQ ---\nYou are not in a guild.\n\n[TAP TO JOIN TEST GUILD]"
                content.setOnClickListener {
                    joinTestGuild()
                    tabGuild.performClick()
                }
            } else {
                val title = getGuildTitle()
                content.text = "--- GUILD HQ ---\nGuild: $guildName\nTitle: $title\n\n- Leader: +5% All Stats\n- Warrior: +3% ATK/DEF\n- Admin: +20% Passive Income\n\n[RESEARCH TECH] [GUILD RAIDS] [BATTLE ROYALE]"
                content.setOnClickListener(null)
            }
        }

        tabSquad.setOnClickListener {
            activateTab(tabSquad)
            content.text = getSquadInfoText()
            content.setOnClickListener {
                recruitTestSquadMember()
                content.text = getSquadInfoText()
            }
        }

        activateTab(tabMines)
    }

    private fun setupShop() {
        shopView.findViewById<Button>(R.id.btn_close_shop).setOnClickListener { switchUI(UIState.HUD) }

        val list = shopView.findViewById<ListView>(R.id.shop_item_list)
        val details = shopView.findViewById<TextView>(R.id.shop_item_details)

        list.setOnItemClickListener { _, _, position, _ ->
            val items = getShopItems() ?: emptyArray()
            if (position < items.size) details.text = items[position]
        }

        shopView.findViewById<Button>(R.id.btn_buy_item).setOnClickListener {
            val selected = list.checkedItemPosition
            if (selected >= 0) {
                if (buyShopItem(selected)) {
                    Toast.makeText(this, "Item Purchased!", Toast.LENGTH_SHORT).show()
                    refreshShopUI()
                    details.text = "Select an item to see details"
                } else {
                    Toast.makeText(this, "Not enough gold!", Toast.LENGTH_SHORT).show()
                }
            }
        }

        refreshShopUI()
    }

    private fun refreshShopUI() {
        val items = getShopItems() ?: emptyArray()
        val list = shopView.findViewById<ListView>(R.id.shop_item_list)
        // single_choice (not simple_list_item_1) so the tapped row actually highlights -
        // otherwise CHOICE_MODE_SINGLE tracks a selection with no visible indicator.
        list.adapter = ArrayAdapter(this, android.R.layout.simple_list_item_single_choice, items)
        list.choiceMode = ListView.CHOICE_MODE_SINGLE

        shopView.findViewById<TextView>(R.id.text_shop_gold).text = "Gold: ${getPlayerGold()}"
    }

    private fun setupSkillTree() {
        skillTreeView.findViewById<Button>(R.id.btn_close_skills).setOnClickListener { switchUI(UIState.HUD) }
        refreshSkillTree()
    }

    private fun refreshSkillTree() {
        skillTreeView.findViewById<TextView>(R.id.text_skill_header).text = getSkillTreeHeaderText()

        val skillsRaw = getSkillsInfo() ?: emptyArray()
        val list = skillTreeView.findViewById<ListView>(R.id.skill_list)
        list.adapter = object : ArrayAdapter<String>(this, android.R.layout.simple_list_item_1, skillsRaw) {
            override fun getView(position: Int, convertView: View?, parent: android.view.ViewGroup): View {
                val view = convertView ?: layoutInflater.inflate(R.layout.skill_row, parent, false)
                val parts = skillsRaw[position].split("|")
                val name = parts.getOrElse(0) { "" }
                val points = parts.getOrElse(1) { "0" }
                val limit = parts.getOrElse(2) { "0" }

                view.findViewById<TextView>(R.id.skill_row_name).text = name
                view.findViewById<TextView>(R.id.skill_row_points).text = "$points/$limit"
                view.findViewById<Button>(R.id.skill_row_invest).setOnClickListener {
                    investSkillPoint(name)
                    refreshSkillTree()
                }

                return view
            }
        }
    }

    private fun setupStartFlow() {
        startScreenView.findViewById<Button>(R.id.btn_start_game).setOnClickListener {
            switchUI(UIState.ORDER_SELECT)
        }

        orderSelectView.findViewById<Button>(R.id.btn_select_sentinel).setOnClickListener {
            chosenOrder = 0
            switchUI(UIState.CHAR_SELECT)
        }
        orderSelectView.findViewById<Button>(R.id.btn_select_warden).setOnClickListener {
            chosenOrder = 1
            switchUI(UIState.CHAR_SELECT)
        }
        orderSelectView.findViewById<Button>(R.id.btn_select_templar).setOnClickListener {
            chosenOrder = 2
            switchUI(UIState.CHAR_SELECT)
        }

        charSelectView.findViewById<Button>(R.id.btn_select_male).setOnClickListener {
            chosenGender = 0
            finalizeStart()
        }
        charSelectView.findViewById<Button>(R.id.btn_select_female).setOnClickListener {
            chosenGender = 1
            finalizeStart()
        }
    }

    private fun finalizeStart() {
        onInitializeCharacter(chosenOrder, chosenGender)

        val savedData = getSharedPreferences("rifts_save", MODE_PRIVATE).getString("character", null)
        if (savedData != null) {
            loadSerializedCharacterData(savedData)
            Toast.makeText(this, "Welcome back, Adventurer!", Toast.LENGTH_LONG).show()
        } else {
            Toast.makeText(this, "Welcome, Adventurer!", Toast.LENGTH_LONG).show()
        }

        switchUI(UIState.HUD)
    }

    private fun setupUI(hud: View) {
        textLevel = hud.findViewById(R.id.text_level)
        textOrder = hud.findViewById(R.id.text_order)
        textClass = hud.findViewById(R.id.text_class)
        textPersonality = hud.findViewById(R.id.text_personality)
        barHealth = hud.findViewById(R.id.bar_health)
        barMana = hud.findViewById(R.id.bar_mana)
        barStamina = hud.findViewById(R.id.bar_stamina)
        btnPortal = hud.findViewById(R.id.btn_portal)
        minimapView = hud.findViewById(R.id.minimap_view)

        minimapView.setOnClickListener {
            toggleFullscreenMap()
        }

        startMapUpdates()

        setupJoystick(hud.findViewById(R.id.joystick_zone))
        setupAttackButton(hud.findViewById(R.id.btn_main_attack))
        
        hud.findViewById<Button>(R.id.btn_spell_1).setOnClickListener { onSpellSlotClicked(0) }
        hud.findViewById<Button>(R.id.btn_spell_2).setOnClickListener { onSpellSlotClicked(1) }
        hud.findViewById<Button>(R.id.btn_spell_3).setOnClickListener { onSpellSlotClicked(2) }
        hud.findViewById<Button>(R.id.btn_spell_4).setOnClickListener { onSpellSlotClicked(3) }

        hud.findViewById<Button>(R.id.btn_dodge).setOnClickListener { onDodgeClicked() }
        hud.findViewById<Button>(R.id.btn_roll).setOnClickListener { onRollClicked() }

        hud.findViewById<ImageButton>(R.id.btn_open_hq).setOnClickListener {
            switchUI(UIState.FORTRESS_HQ)
        }

        hud.findViewById<Button>(R.id.btn_open_inventory).setOnClickListener {
            if (inventoryView.visibility == View.VISIBLE) switchUI(UIState.HUD) 
            else {
                updateInventoryUI()
                switchUI(UIState.INVENTORY)
            }
        }

        hud.findViewById<Button>(R.id.btn_open_forge).setOnClickListener {
            if (forgeView.visibility == View.VISIBLE) switchUI(UIState.HUD)
            else switchUI(UIState.FORGE)
        }

        hud.findViewById<Button>(R.id.btn_open_skills).setOnClickListener {
            if (skillTreeView.visibility == View.VISIBLE) switchUI(UIState.HUD)
            else {
                refreshSkillTree()
                switchUI(UIState.SKILLS)
            }
        }

        btnPortal.setOnClickListener {
            onPortalClicked()
            switchUI(UIState.HUD)
        }

        hud.findViewById<Button>(R.id.btn_gauntlet).setOnClickListener {
            onGauntletClicked()
            switchUI(UIState.HUD)
        }

        hud.findViewById<Button>(R.id.btn_choice_friendly).setOnClickListener { onChoiceClicked(0) }
        hud.findViewById<Button>(R.id.btn_choice_aggressive).setOnClickListener { onChoiceClicked(1) }
        hud.findViewById<Button>(R.id.btn_choice_apathetic).setOnClickListener { onChoiceClicked(2) }
        hud.findViewById<Button>(R.id.btn_talk_npc).setOnClickListener { onNPCTalk(2) } 

        forgeView.findViewById<Button>(R.id.btn_forge).setOnClickListener {
            if (onForgeClicked()) {
                Toast.makeText(this, "Steel Sword forged and equipped!", Toast.LENGTH_SHORT).show()
            } else {
                Toast.makeText(this, "Cannot forge in combat!", Toast.LENGTH_SHORT).show()
            }
        }

        forgeView.findViewById<Button>(R.id.btn_close_forge).setOnClickListener {
            switchUI(UIState.HUD)
        }

        inventoryView.findViewById<Button>(R.id.btn_save).setOnClickListener {
            saveGame()
        }
    }

    private fun setupJoystick(zone: View) {
        zone.setOnTouchListener { v, event ->
            when (event.action) {
                MotionEvent.ACTION_MOVE, MotionEvent.ACTION_DOWN -> {
                    val centerX = v.width / 2f
                    val centerY = v.height / 2f
                    val dx = (event.x - centerX) / centerX
                    val dy = (event.y - centerY) / centerY
                    onMove(dx.coerceIn(-1f, 1f), dy.coerceIn(-1f, 1f))
                }
                MotionEvent.ACTION_UP -> onMove(0f, 0f)
            }
            true
        }
    }

    private fun setupAttackButton(btn: Button) {
        btn.setOnTouchListener { _, event ->
            when (event.action) {
                MotionEvent.ACTION_DOWN -> {
                    attackPressStartTime = System.currentTimeMillis()
                }
                MotionEvent.ACTION_UP -> {
                    val duration = System.currentTimeMillis() - attackPressStartTime
                    val isHeavy = duration > 500
                    onAttack(isHeavy, duration)
                }
            }
            true
        }
    }

    private fun onSpellSlotClicked(index: Int) {
        val equipped = getEquippedSpells() ?: emptyArray()
        if (index < equipped.size) {
            onSpellClicked(index)
        } else {
            updateInventoryUI()
            switchUI(UIState.INVENTORY)
            Toast.makeText(this, "Select a skill to equip!", Toast.LENGTH_SHORT).show()
        }
    }

    private fun toggleFullscreenMap() {
        if (!::minimapView.isInitialized) return
        isMapFullscreen = !isMapFullscreen
        val container = findViewById<View>(R.id.minimap_container)
        val params = container.layoutParams as RelativeLayout.LayoutParams
        if (isMapFullscreen) {
            params.width = RelativeLayout.LayoutParams.MATCH_PARENT
            params.height = RelativeLayout.LayoutParams.MATCH_PARENT
            params.setMargins(0, 0, 0, 0)
        } else {
            val density = resources.displayMetrics.density
            params.width = (90 * density).toInt()
            params.height = (90 * density).toInt()
            params.setMargins(0, (16 * density).toInt(), (16 * density).toInt(), 0)
        }
        container.layoutParams = params
    }

    private fun startMapUpdates() {
        mapUpdateHandler.post(object : Runnable {
            override fun run() {
                updateMinimap()
                mapUpdateHandler.postDelayed(this, 500)
            }
        })
    }

    private fun updateMinimap() {
        val fog: BooleanArray = getFogOfWar() ?: return
        val entities: Array<String> = getMapEntities() ?: emptyArray()
        
        val size = 50
        val bitmap = android.graphics.Bitmap.createBitmap(size, size, android.graphics.Bitmap.Config.ARGB_8888)
        
        for (x in 0 until size) {
            for (z in 0 until size) {
                val color = if (fog[x * size + z]) android.graphics.Color.DKGRAY else android.graphics.Color.BLACK
                bitmap.setPixel(x, z, color)
            }
        }
        
        val canvas = android.graphics.Canvas(bitmap)
        val paint = android.graphics.Paint()
        
        for (e in entities) {
            val parts = e.split("|")
            if (parts.size < 3) continue
            val type = parts[0]
            val ex = (parts[1].toFloat() + 25).toInt().coerceIn(0, 49)
            val ez = (parts[2].toFloat() + 25).toInt().coerceIn(0, 49)
            
            if (fog[ex * size + ez]) {
                paint.color = when(type) {
                    "PLAYER" -> android.graphics.Color.WHITE
                    "ENEMY" -> android.graphics.Color.RED
                    "SECRET" -> android.graphics.Color.YELLOW
                    else -> android.graphics.Color.BLUE
                }
                canvas.drawPoint(ex.toFloat(), ez.toFloat(), paint)
            }
        }
        
        if (::minimapView.isInitialized) {
            minimapView.setImageBitmap(android.graphics.Bitmap.createScaledBitmap(bitmap, 400, 400, false))
        }
    }

    private fun saveGame() {
        val data = getSerializedCharacterData()
        getSharedPreferences("rifts_save", MODE_PRIVATE).edit().putString("character", data).apply()
        Toast.makeText(this, "Game Saved!", Toast.LENGTH_SHORT).show()
    }

    fun openShopUI() {
        runOnUiThread {
            refreshShopUI()
            switchUI(UIState.SHOP)
        }
    }

    fun openForgeUI() {
        runOnUiThread { switchUI(UIState.FORGE) }
    }

    private external fun onMove(dx: Float, dy: Float)
    private external fun onAttack(isHeavy: Boolean, durationMs: Long)
    private external fun onSpellClicked(index: Int)
    private external fun onDodgeClicked()
    private external fun onRollClicked()
    private external fun toggleSpellEquip(skillName: String)
    private external fun getEquippedSpells(): Array<String>?
    private external fun areSpellSlotsFull(): Boolean
    private external fun onInitializeCharacter(order: Int, gender: Int)
    private external fun onPortalClicked()
    private external fun onGauntletClicked()
    private external fun onChoiceClicked(choice: Int)
    private external fun onNPCTalk(index: Int)
    private external fun getGuildName(): String
    private external fun getGuildTitle(): String
    private external fun joinTestGuild()
    private external fun getSerializedCharacterData(): String
    private external fun loadSerializedCharacterData(data: String)
    private external fun onForgeClicked(): Boolean
    private external fun getInventoryItems(): Array<String>?
    private external fun onBuyMapClicked()
    private external fun getFogOfWar(): BooleanArray?
    private external fun getMapEntities(): Array<String>?
    private external fun getKnownSpells(): Array<String>?
    private external fun getShopItems(): Array<String>?
    private external fun buyShopItem(index: Int): Boolean
    private external fun getMinesInfoText(): String
    private external fun getMissionsInfoText(): String
    private external fun hireIronMiner()
    private external fun dispatchFirstMission()
    private external fun getPlayerGold(): Int
    private external fun getRankInfoText(): String
    private external fun getSquadInfoText(): String
    private external fun recruitTestSquadMember()
    private external fun getSkillTreeHeaderText(): String
    private external fun getSkillsInfo(): Array<String>?
    private external fun investSkillPoint(skillName: String)

    private fun updateInventoryUI() {
        val lootItems = getInventoryItems() ?: emptyArray()
        val knownSpells = getKnownSpells() ?: emptyArray()
        val items = lootItems + knownSpells.map { "[Spell] $it" }
        val grid = inventoryView.findViewById<GridView>(R.id.inventory_grid)

        grid.adapter = object : ArrayAdapter<String>(this, android.R.layout.simple_list_item_1, items) {
            override fun getView(position: Int, convertView: View?, parent: android.view.ViewGroup): View {
                val view = super.getView(position, convertView, parent) as TextView
                val displayName = items[position]
                // Entries beyond lootItems.size are known spells (equippable); loot is informational only.
                val spellName = if (position >= lootItems.size) knownSpells[position - lootItems.size] else null

                if (displayName.contains("Sword")) {
                    view.setCompoundDrawablesWithIntrinsicBounds(R.drawable.ic_sword, 0, 0, 0)
                } else if (displayName.contains("Stone")) {
                    view.setCompoundDrawablesWithIntrinsicBounds(R.drawable.ic_stone, 0, 0, 0)
                }

                val equipped = getEquippedSpells() ?: emptyArray()
                if (spellName != null && equipped.contains(spellName)) {
                    view.setBackgroundColor(android.graphics.Color.parseColor("#80FFD700"))
                } else {
                    view.setBackgroundColor(android.graphics.Color.TRANSPARENT)
                }

                view.setOnClickListener {
                    if (spellName == null) return@setOnClickListener
                    if (equipped.contains(spellName)) {
                        toggleSpellEquip(spellName)
                        updateInventoryUI()
                    } else if (!areSpellSlotsFull()) {
                        toggleSpellEquip(spellName)
                        updateInventoryUI()
                    } else {
                        Toast.makeText(this@MainActivity, "Spell slots full!", Toast.LENGTH_SHORT).show()
                    }
                }

                view.textSize = 10f
                view.setTextColor(android.graphics.Color.WHITE)
                return view
            }
        }
    }

    private fun setupDragAndDrop() {
        val dropListener = View.OnDragListener { v, event ->
            when (event.action) {
                DragEvent.ACTION_DROP -> {
                    val item = event.clipData.getItemAt(0).text
                    Toast.makeText(this, "Dropped $item into Forge!", Toast.LENGTH_SHORT).show()
                    true
                }
                else -> true
            }
        }
        forgeView.findViewById<View>(R.id.slot_material).setOnDragListener(dropListener)
        forgeView.findViewById<View>(R.id.slot_component).setOnDragListener(dropListener)
        forgeView.findViewById<View>(R.id.slot_stones).setOnDragListener(dropListener)
    }

    fun updateHUD(
        level: Int, order: String, className: String,
        hpPercent: Int, manaPercent: Int, staminaPercent: Int,
        reputation: Int, canPortal: Boolean, questText: String,
        respect: Int, fear: Int, rank: String, title: String, questStatus: Int
    ) {
        runOnUiThread {
            textLevel.text = "LV. $level ($rank)"
            textOrder.text = "Order: $order (Rep: $reputation)"
            textClass.text = "Class: $className"
            textPersonality.text = "Respect: $respect | Fear: $fear"
            barHealth.progress = hpPercent
            barMana.progress = manaPercent
            barStamina.progress = staminaPercent
            btnPortal.visibility = if (canPortal) View.VISIBLE else View.GONE
            
            val equipped = getEquippedSpells() ?: emptyArray()
            val s1 = findViewById<Button>(R.id.btn_spell_1)
            val s2 = findViewById<Button>(R.id.btn_spell_2)
            val s3 = findViewById<Button>(R.id.btn_spell_3)
            val s4 = findViewById<Button>(R.id.btn_spell_4)
            
            s1.text = if (equipped.size > 0) equipped[0].take(3) else "S1"
            s2.text = if (equipped.size > 1) equipped[1].take(3) else "S2"
            s3.text = if (equipped.size > 2) equipped[2].take(3) else "S3"
            s4.text = if (equipped.size > 3) equipped[3].take(3) else "S4"

            val dialogue = findViewById<TextView>(R.id.text_dialogue)
            val prefix = when(questStatus) {
                1 -> "(!) "
                2 -> "(?) "
                else -> ""
            }
            dialogue.text = prefix + questText
        }
    }

    override fun onWindowFocusChanged(hasFocus: Boolean) {
        super.onWindowFocusChanged(hasFocus)
        if (hasFocus) hideSystemUi()
    }

    private fun hideSystemUi() {
        window.insetsController?.apply {
            hide(WindowInsets.Type.systemBars())
            systemBarsBehavior = WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE
        }
    }
}
