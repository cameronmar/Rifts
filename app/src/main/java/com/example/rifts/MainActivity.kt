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
    private lateinit var barHealth: ProgressBar
    private lateinit var barMana: ProgressBar
    private lateinit var barStamina: ProgressBar

    private lateinit var inventoryView: LinearLayout
    private lateinit var forgeView: FrameLayout
    private lateinit var btnPortal: Button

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

        setupUI(hud)
        setupDragAndDrop()
    }

    private fun setupUI(hud: View) {
        textLevel = hud.findViewById(R.id.text_level)
        textOrder = hud.findViewById(R.id.text_order)
        textClass = hud.findViewById(R.id.text_class)
        barHealth = hud.findViewById(R.id.bar_health)
        barMana = hud.findViewById(R.id.bar_mana)
        barStamina = hud.findViewById(R.id.bar_stamina)
        btnPortal = hud.findViewById(R.id.btn_portal)

        hud.findViewById<Button>(R.id.btn_open_inventory).setOnClickListener {
            if (inventoryView.visibility == View.VISIBLE) {
                inventoryView.visibility = View.GONE
            } else {
                inventoryView.visibility = View.VISIBLE
                updateInventoryUI()
            }
            forgeView.visibility = View.GONE
        }

        hud.findViewById<Button>(R.id.btn_open_forge).setOnClickListener {
            forgeView.visibility = if (forgeView.visibility == View.VISIBLE) View.GONE else View.VISIBLE
            inventoryView.visibility = View.GONE
        }

        btnPortal.setOnClickListener {
            onPortalClicked()
        }

        hud.findViewById<Button>(R.id.btn_choice_friendly).setOnClickListener { onChoiceClicked(0) }
        hud.findViewById<Button>(R.id.btn_choice_aggressive).setOnClickListener { onChoiceClicked(1) }
        hud.findViewById<Button>(R.id.btn_choice_apathetic).setOnClickListener { onChoiceClicked(2) }

        forgeView.findViewById<Button>(R.id.btn_forge).setOnClickListener {
            onForgeClicked()
        }
    }

    private external fun onPortalClicked()
    private external fun onChoiceClicked(choice: Int)

    private fun updateInventoryUI() {
        val items = getInventoryItems()
        val grid = inventoryView.findViewById<GridView>(R.id.inventory_grid)
        grid.adapter = ArrayAdapter(this, android.R.layout.simple_list_item_1, items)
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
        questText: String
    ) {
        runOnUiThread {
            textLevel.text = "Level: $level (Rep: $reputation)"
            textOrder.text = "Order: $order"
            textClass.text = "Class: $className"
            barHealth.progress = hpPercent
            barMana.progress = manaPercent
            barStamina.progress = staminaPercent
            btnPortal.visibility = if (canPortal) View.VISIBLE else View.GONE
            findViewById<TextView>(R.id.text_dialogue).text = questText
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
