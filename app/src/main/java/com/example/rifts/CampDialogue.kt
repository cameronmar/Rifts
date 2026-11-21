package com.example.rifts

import android.os.Handler
import android.os.Looper
import android.view.View
import android.widget.Button
import android.widget.LinearLayout
import android.widget.TextView

// The camp's talk button and dialogue (layout/camp_dialogue.xml). The engine
// says who is in talking range (Renderer::campNearbyNpc) and writes every
// reply (Renderer::campDialogue): {title, line, button labels...}, or a
// command - "@shop", "@forge", "@close". Story scenes (StoryDirector) open
// the panel by themselves; the world holds still until they're read.
class CampDialogue(
    private val root: View,
    private val nearbyNpc: () -> Int,
    private val talk: (npc: Int, option: Int) -> Array<String>,
    private val hudShowing: () -> Boolean,
    private val openShop: () -> Unit,
    private val openForge: () -> Unit,
    private val sceneWaiting: () -> Boolean,
    private val panelClosed: () -> Unit,
    private val nearbyVein: () -> Int = { -1 },
    private val mine: () -> Unit = {},
    private val nearbyPlot: () -> String = { "" },   // the player's settlement: the plot in reach, by name
    private val usePlot: () -> Unit = {},
) {
    companion object {
        const val SCENE = 99   // StoryDirector::kScene
    }

    private val talkButton: Button = root.findViewById(R.id.camp_talk)
    private val mineButton: Button = root.findViewById(R.id.camp_mine)
    private val townButton: Button = root.findViewById(R.id.camp_town)
    private val panel: View = root.findViewById(R.id.camp_panel)
    private val title: TextView = root.findViewById(R.id.camp_title)
    private val line: TextView = root.findViewById(R.id.camp_line)
    private val options: LinearLayout = root.findViewById(R.id.camp_options)
    private val handler = Handler(Looper.getMainLooper())
    private var talkingTo = -1

    init {
        talkButton.setOnClickListener { open(nearbyNpc()) }
        mineButton.setOnClickListener { mine() }
        townButton.setOnClickListener { usePlot() }
        handler.post(object : Runnable {
            override fun run() {
                poll()
                handler.postDelayed(this, 250)
            }
        })
    }

    private fun poll() {
        val near = if (hudShowing()) nearbyNpc() else -1
        // Walking away ends the conversation (a scene ends only when it's read,
        // or when a menu takes the screen - it reopens after).
        if (talkingTo >= 0 && near != talkingTo && (talkingTo != SCENE || !hudShowing())) close()
        if (talkingTo < 0 && hudShowing() && sceneWaiting()) open(SCENE)
        talkButton.visibility = if (near >= 0 && talkingTo < 0) View.VISIBLE else View.GONE
        // Above TALK, so both can show (the den's vein has people about).
        val vein = if (hudShowing() && talkingTo < 0) nearbyVein() else -1
        mineButton.visibility = if (vein >= 0) View.VISIBLE else View.GONE
        val plot = if (hudShowing() && talkingTo < 0) nearbyPlot() else ""
        if (plot.isNotEmpty() && townButton.text != plot) townButton.text = plot
        townButton.visibility = if (plot.isNotEmpty()) View.VISIBLE else View.GONE
    }

    private fun open(npc: Int) {
        if (npc < 0) return
        talkingTo = npc
        show(talk(npc, -1))
    }

    private fun show(reply: Array<String>) {
        when (reply.firstOrNull()) {
            null, "@close" -> { close(); return }
            "@shop" -> { close(); openShop(); return }
            "@forge" -> { close(); openForge(); return }
        }
        title.text = reply[0]
        line.text = reply.getOrElse(1) { "" }
        options.removeAllViews()
        val density = root.resources.displayMetrics.density
        // Two buttons a row; more wrap onto the next.
        var row: LinearLayout? = null
        for (i in 2 until reply.size) {
            val option = i - 2
            if (option % 2 == 0) {
                row = LinearLayout(root.context).apply {
                    orientation = LinearLayout.HORIZONTAL
                    gravity = android.view.Gravity.END
                }
                options.addView(row, LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT,
                    LinearLayout.LayoutParams.WRAP_CONTENT).apply { if (option > 0) topMargin = (4 * density).toInt() })
            }
            row!!.addView(Button(root.context).apply {
                text = reply[i]
                textSize = 12f
                isAllCaps = false
                setTextColor(context.getColor(R.color.rifts_gold_light))
                setBackgroundResource(if (i == 2) R.drawable.pause_row_button_primary else R.drawable.pause_row_button)
                setPadding((12 * density).toInt(), 0, (12 * density).toInt(), 0)
                setOnClickListener { show(talk(talkingTo, option)) }
            }, LinearLayout.LayoutParams(LinearLayout.LayoutParams.WRAP_CONTENT, (38 * density).toInt()).apply {
                marginStart = (6 * density).toInt()
            })
        }
        panel.visibility = View.VISIBLE
        talkButton.visibility = View.GONE
    }

    // A scene the story has moved past (test modes skip ahead) leaves its panel
    // up until Continue: take it down. One still waiting stays.
    fun isOpen() = talkingTo >= 0   // a conversation or scene is on screen
    fun closeStaleScene() { if (talkingTo == SCENE && !sceneWaiting()) close() }

    fun close() {
        talkingTo = -1
        panel.visibility = View.GONE
        panelClosed()
    }
}
