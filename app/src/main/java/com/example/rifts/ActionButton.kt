package com.example.rifts

import android.graphics.drawable.LayerDrawable
import android.os.Handler
import android.os.Looper
import android.view.Gravity
import android.view.MotionEvent
import android.widget.Button

// The one action button (docs/PROLOGUE_LAYOUT.md section 3): Attack, unless
// something is in reach in front of you and no enemy is close - then a tap
// talks, opens, mines, harvests, uses or builds. The engine picks the target
// (Renderer::updateInteract, Interact.h); this shows it every 100 ms and runs it.
class ActionButton(
    private val button: Button,
    private val target: () -> String,          // "kind|source|id|name" (Renderer::interactTarget)
    private val enabled: () -> Boolean,        // the HUD is up and no conversation is open
    private val attackDown: () -> Unit,
    private val attackUp: (durationMs: Long) -> Unit,
    private val attackCancel: () -> Unit,
    private val interact: (kind: Int, source: Int, id: Int) -> Unit,
    private val quickSpell: () -> String,                        // a spell on the quick attack ("": the weapon)
    private val spellIcon: (String) -> android.graphics.Bitmap?,
) {
    // Interact::Kind order.
    companion object {
        val ICONS = intArrayOf(R.drawable.act_attack, R.drawable.act_talk, R.drawable.act_open, R.drawable.act_mine,
            R.drawable.act_harvest, R.drawable.act_use, R.drawable.act_build, R.drawable.act_search, R.drawable.act_read,
            R.drawable.act_pickup)   // (LOOT: without its own icon it fell back to Attack, and nothing could be looted)
        val LABELS = arrayOf("", "TALK", "OPEN", "MINE", "HARVEST", "USE", "BUILD", "SEARCH", "READ", "LOOT")
    }

    private val handler = Handler(Looper.getMainLooper())
    private var kind = -1
    private var quick = ""         // the spell the button shows (and casts on a tap)
    private var source = 0
    private var id = -1
    private var pressKind = 0      // what this press does (fixed on touch-down)
    private var pressSource = 0
    private var pressId = -1
    private var pressStart = 0L

    init {
        button.gravity = Gravity.BOTTOM or Gravity.CENTER_HORIZONTAL
        button.setPadding(0, 0, 0, (6 * button.resources.displayMetrics.density).toInt())
        show(0)
        button.setOnTouchListener { _, e ->
            when (e.action) {
                MotionEvent.ACTION_DOWN -> {
                    refresh()   // the freshest target, not the last poll's
                    pressKind = kind; pressSource = source; pressId = id
                    pressStart = System.currentTimeMillis()
                    if (pressKind == 0) attackDown()
                    button.isPressed = true
                }
                MotionEvent.ACTION_UP -> {
                    button.isPressed = false
                    if (pressKind == 0) attackUp(System.currentTimeMillis() - pressStart)
                    else interact(pressKind, pressSource, pressId)
                }
                MotionEvent.ACTION_CANCEL -> {
                    button.isPressed = false
                    if (pressKind == 0) attackCancel()
                }
            }
            true
        }
        handler.post(object : Runnable {
            override fun run() {
                refresh()
                handler.postDelayed(this, 100)
            }
        })
    }

    private fun refresh() {
        var k = 0; var s = 0; var i = -1
        if (enabled()) {
            val p = target().split("|")
            k = p.getOrNull(0)?.toIntOrNull() ?: 0
            s = p.getOrNull(1)?.toIntOrNull() ?: 0
            i = p.getOrNull(2)?.toIntOrNull() ?: -1
            if (k !in ICONS.indices) k = 0
        }
        source = s; id = i
        val q = quickSpell()
        if (k != kind || q != quick) { quick = q; show(k) }
    }

    private fun show(k: Int) {
        kind = k
        val res = button.resources
        val ring = res.getDrawable(R.drawable.circle_button, button.context.theme)
        // With a spell on the quick attack, its picture takes the swords' place.
        val spell = if (k == 0 && quick.isNotEmpty()) spellIcon(quick) else null
        val icon = if (spell != null) androidx.core.graphics.drawable.RoundedBitmapDrawableFactory.create(res, spell).apply { isCircular = true }
                   else res.getDrawable(ICONS[k], button.context.theme)
        val d = res.displayMetrics.density
        // The attack icon fills the ring; an action's icon sits higher, its word under it.
        val inset = (13 * d).toInt()
        button.background = LayerDrawable(arrayOf(ring, icon)).apply {
            if (k == 0) setLayerInset(1, inset, inset, inset, inset)
            else setLayerInset(1, (17 * d).toInt(), (11 * d).toInt(), (17 * d).toInt(), (23 * d).toInt())
        }
        button.text = LABELS[k]
        button.textSize = 10f
        button.setShadowLayer(3f, 0f, 1f, 0xFF000000.toInt())
    }
}
