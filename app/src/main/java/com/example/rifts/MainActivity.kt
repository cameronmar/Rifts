package com.example.rifts

import android.content.ClipData
import android.content.ClipDescription
import android.os.Bundle
import android.view.DragEvent
import android.view.MotionEvent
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

        hud.findViewById<Button>(R.id.btn_open_inventory).setOnClickListener {
            inventoryView.visibility = if (inventoryView.visibility == View.VISIBLE) View.GONE else View.VISIBLE
            forgeView.visibility = View.GONE
        }

        hud.findViewById<Button>(R.id.btn_open_forge).setOnClickListener {
            forgeView.visibility = if (forgeView.visibility == View.VISIBLE) View.GONE else View.VISIBLE
            inventoryView.visibility = View.GONE
        }

        forgeView.findViewById<Button>(R.id.btn_forge).setOnClickListener {
            onForgeClicked()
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

    private external fun onForgeClicked()

    /**
     * Called from Native C++ to update the HUD
     */
    fun updateHUD(
        level: Int,
        order: String,
        className: String,
        hpPercent: Int,
        manaPercent: Int,
        staminaPercent: Int
    ) {
        runOnUiThread {
            textLevel.text = "Level: $level"
            textOrder.text = "Order: $order"
            textClass.text = "Class: $className"
            barHealth.progress = hpPercent
            barMana.progress = manaPercent
            barStamina.progress = staminaPercent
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