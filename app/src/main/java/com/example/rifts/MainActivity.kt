package com.example.rifts

import android.os.Bundle
import android.view.DragEvent
import android.view.View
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
    private lateinit var fortressHqView: LinearLayout
    private lateinit var dialogueView: LinearLayout
    private lateinit var btnPortal: Button

    enum class UIState { HUD, INVENTORY, FORGE, DIALOGUE, FORTRESS_HQ }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        
        val root = FrameLayout(this)
        setContentView(root)

        val hud = layoutInflater.inflate(R.layout.hud_overlay, root, false)
        root.addView(hud)

        inventoryView = layoutInflater.inflate(R.layout.inventory_ui, root, false) as LinearLayout
        root.addView(inventoryView)

        forgeView = layoutInflater.inflate(R.layout.forge_ui, root, false) as FrameLayout
        root.addView(forgeView)

        fortressHqView = layoutInflater.inflate(R.layout.fortress_hq_ui, root, false) as LinearLayout
        root.addView(fortressHqView)

        dialogueView = hud.findViewById(R.id.dialogue_container)

        setupUI(hud)
        setupHQ()
        setupDragAndDrop()
        
        // Start in HUD state
        switchUI(UIState.HUD)
    }

    private fun switchUI(state: UIState) {
        runOnUiThread {
            inventoryView.visibility = if (state == UIState.INVENTORY) View.VISIBLE else View.GONE
            forgeView.visibility = if (state == UIState.FORGE) View.VISIBLE else View.GONE
            fortressHqView.visibility = if (state == UIState.FORTRESS_HQ) View.VISIBLE else View.GONE
            dialogueView.visibility = if (state == UIState.DIALOGUE) View.VISIBLE else View.GONE
        }
    }

    private fun setupHQ() {
        fortressHqView.findViewById<Button>(R.id.btn_close_hq).setOnClickListener { switchUI(UIState.HUD) }
        
        val content = fortressHqView.findViewById<TextView>(R.id.text_hq_content)
        
        fortressHqView.findViewById<Button>(R.id.btn_hq_mines).setOnClickListener {
            content.text = "--- LIBERATED MINES ---\nIron Mine: Level 1 (1/hr)\nSteel Mine: Locked\n..."
        }
        
        fortressHqView.findViewById<Button>(R.id.btn_hq_missions).setOnClickListener {
            content.text = "--- ACTIVE MISSIONS ---\nScouting Forest: 00:45:12 remaining\n"
        }

        fortressHqView.findViewById<Button>(R.id.btn_hq_guild).setOnClickListener {
            val guildName = getGuildName()
            if (guildName == "") {
                content.text = "--- GUILD HQ ---\nYou are not in a guild.\n\n[CLICK TO JOIN TEST GUILD]"
                content.setOnClickListener {
                    joinTestGuild()
                    updateHUDWrapper() // Force UI update
                }
            } else {
                val title = getGuildTitle()
                content.text = "--- GUILD HQ ---\nGuild: $guildName\nTitle: $title\n\n- Leader: +5% All Stats\n- Warrior: +3% ATK/DEF\n- Admin: +20% Passive Income\n\n[RESEARCH TECH] [GUILD RAIDS] [BATTLE ROYALE]"
                content.setOnClickListener(null)
            }
        }
    }

    private fun updateHUDWrapper() {
        // This is just to trigger the JNI update from Kotlin if needed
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
        hud.findViewById<Button>(R.id.btn_talk_npc).setOnClickListener { onNPCTalk(2) } // Talk to 3rd NPC (Quest Giver in our demo setup)

        forgeView.findViewById<Button>(R.id.btn_forge).setOnClickListener {
            onForgeClicked()
        }

        inventoryView.findViewById<Button>(R.id.btn_save).setOnClickListener {
            saveGame()
        }
    }

    private fun saveGame() {
        val data = getSerializedCharacterData()
        getSharedPreferences("rifts_save", MODE_PRIVATE).edit().putString("character", data).apply()
        Toast.makeText(this, "Game Saved!", Toast.LENGTH_SHORT).show()
    }

    private fun loadGame() {
        val data = getSharedPreferences("rifts_save", MODE_PRIVATE).getString("character", null)
        if (data != null) {
            loadSerializedCharacterData(data)
            Toast.makeText(this, "Game Loaded!", Toast.LENGTH_SHORT).show()
        }
    }

    private external fun onPortalClicked()
    private external fun onGauntletClicked()
    private external fun onChoiceClicked(choice: Int)
    private external fun onNPCTalk(index: Int)
    private external fun getGuildName(): String
    private external fun getGuildTitle(): String
    private external fun joinTestGuild()
    private external fun getSerializedCharacterData(): String
    private external fun loadSerializedCharacterData(data: String)

    private fun updateInventoryUI() {
        val items = getInventoryItems()
        val grid = inventoryView.findViewById<GridView>(R.id.inventory_grid)
        
        grid.adapter = object : ArrayAdapter<String>(this, android.R.layout.simple_list_item_1, items) {
            override fun getView(position: Int, convertView: View?, parent: android.view.ViewGroup): View {
                val view = super.getView(position, convertView, parent) as TextView
                val itemName = items[position]
                
                // Set placeholder icons based on name
                if (itemName.contains("Sword")) {
                    view.setCompoundDrawablesWithIntrinsicBounds(R.drawable.ic_sword, 0, 0, 0)
                } else if (itemName.contains("Stone")) {
                    view.setCompoundDrawablesWithIntrinsicBounds(R.drawable.ic_stone, 0, 0, 0)
                }
                
                view.textSize = 10f
                view.setTextColor(android.graphics.Color.WHITE)
                return view
            }
        }
    }

    private external fun onForgeClicked()
    private external fun getInventoryItems(): Array<String>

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

    /**
     * Called from Native C++ to update the HUD
     */
    fun updateHUD(
        level: Int,
        order: String,
        className: String,
        hpPercent: Int,
        manaPercent: Int,
        staminaPercent: Int,
        reputation: Int,
        canPortal: Boolean,
        questText: String,
        respect: Int,
        fear: Int,
        rank: String,
        title: String,
        questStatus: Int
    ) {
        runOnUiThread {
            textLevel.text = "Level: $level ($rank) [$title]"
            textOrder.text = "Order: $order (Rep: $reputation)"
            textClass.text = "Class: $className"
            textPersonality.text = "Respect: $respect | Fear: $fear"
            barHealth.progress = hpPercent
            barMana.progress = manaPercent
            barStamina.progress = staminaPercent
            btnPortal.visibility = if (canPortal) View.VISIBLE else View.GONE
            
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
        if (hasFocus) {
            hideSystemUi()
        }
    }

    private fun hideSystemUi() {
        window.insetsController?.apply {
            hide(WindowInsets.Type.systemBars())
            systemBarsBehavior = WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE
        }
    }
}
