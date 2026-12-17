package com.example.rifts

import android.os.Handler
import android.os.Looper
import android.view.View
import android.widget.Button
import android.widget.LinearLayout
import android.widget.TextView

// The dialogue panel (layout/camp_dialogue.xml). The HUD's one action button
// (ActionButton.kt) opens a conversation with whoever it targets; the engine
// says who is still in talking range (Renderer::campNearbyNpc) and writes every
// reply (Renderer::campDialogue): {title, line, button labels...}, or a
// command - "@shop", "@forge", "@close". Story scenes (StoryDirector) open
// the panel by themselves; the world holds still until they're read.
//
// Standing (docs/story/DIALOGUE_AND_STANDING.md): fields after a \u001f in the
// title ("band=G", "irq=M:3.0:label", "ok=Haska approves:G") and in each label
// ("t=M" blue Mercy, "t=I" red Iron, "lock=Mercy 10", "tag=Farmer"). Responses
// are a vertical list; locked blue/red ones show greyed with a lock.
class CampDialogue(
    private val root: View,
    private val nearbyNpc: () -> Int,
    private val inRange: (npc: Int) -> Boolean,   // still close enough to talk to (Renderer::npcInRange)
    private val talk: (npc: Int, option: Int) -> Array<String>,
    private val hudShowing: () -> Boolean,
    private val openShop: () -> Unit,
    private val openForge: () -> Unit,
    private val sceneWaiting: () -> Boolean,
    private val panelClosed: () -> Unit,
    private val onLine: () -> Unit = {},   // a soft blip as each line comes up
    private val sound: (String) -> Unit = {},   // approval chimes, the interrupt's prompt
) {
    companion object {
        const val SCENE = 99   // StoryDirector::kScene
        const val INTERRUPT = 1000   // StoryDirector::kInterrupt
        private const val SEP = '\u001f'
    }

    private val panel: View = root.findViewById(R.id.camp_panel)
    private val title: TextView = root.findViewById(R.id.camp_title)
    private val line: TextView = root.findViewById(R.id.camp_line)
    private val options: LinearLayout = root.findViewById(R.id.camp_options)
    private val approvals: TextView = root.findViewById(R.id.camp_approvals)
    private val approvalsFloat: TextView = root.findViewById(R.id.camp_approvals_float)
    private val interrupt: Button = root.findViewById(R.id.camp_interrupt)
    private val hideFloat = Runnable { approvalsFloat.visibility = View.GONE }
    private val hideInterrupt = Runnable { interrupt.visibility = View.GONE }
    private val handler = Handler(Looper.getMainLooper())
    private var talkingTo = -1

    init {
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
        val stillThere = talkingTo >= 0 && talkingTo != SCENE && hudShowing() && inRange(talkingTo)
        if (talkingTo >= 0 && !stillThere && (talkingTo != SCENE || !hudShowing())) close()
        if (talkingTo < 0 && hudShowing() && sceneWaiting()) open(SCENE)
    }

    // The action button's TALK: the person it targets (still in range, so the poll keeps it open).
    fun openNpc(npc: Int) { if (talkingTo < 0 && npc >= 0 && inRange(npc)) open(npc) }

    private fun open(npc: Int) {
        if (npc < 0) return
        talkingTo = npc
        show(talk(npc, -1))
    }

    // A text and its fields: "Haska\u001fband=G\u001fok=..." -> ("Haska", [band=G, ok=...]).
    private fun split(s: String): Pair<String, List<Pair<String, String>>> {
        val parts = s.split(SEP)
        val fields = parts.drop(1).map { val eq = it.indexOf('='); if (eq < 0) it to "" else it.substring(0, eq) to it.substring(eq + 1) }
        return parts[0] to fields
    }

    private fun bandColour(letter: String) = root.context.getColor(when (letter) {
        "G" -> R.color.band_green
        "A" -> R.color.band_amber
        "R" -> R.color.band_red
        "I" -> R.color.tone_iron
        "M" -> R.color.tone_mercy
        else -> R.color.band_white
    })

    // "Haska approves:G" lines, each in its band colour.
    private fun approvalText(lines: List<String>): CharSequence {
        val sb = android.text.SpannableStringBuilder()
        for (l in lines) {
            val colon = l.lastIndexOf(':')
            val text = if (colon > 0) l.substring(0, colon) else l
            val band = if (colon > 0) l.substring(colon + 1) else "W"
            if (sb.isNotEmpty()) sb.append("\n")
            val at = sb.length
            sb.append(text)
            sb.setSpan(android.text.style.ForegroundColorSpan(bandColour(band)), at, sb.length, 0)
        }
        return sb
    }

    // A chime for the approval lines: up if anyone approved, down if all disapproved.
    private fun chime(lines: List<String>) {
        if (lines.isEmpty()) return
        sound(if (lines.any { it.contains(" disapproves") } && lines.none { it.contains(" approves") }) "disapprove" else "approve")
    }

    private fun showFloatingApprovals(lines: List<String>) {
        if (lines.isEmpty()) return
        chime(lines)
        approvalsFloat.text = approvalText(lines)
        approvalsFloat.visibility = View.VISIBLE
        handler.removeCallbacks(hideFloat)
        handler.postDelayed(hideFloat, 3000)
    }

    private fun show(reply: Array<String>) {
        // Approval lines can ride on any reply, a closing one too.
        val oks = reply.flatMap { r -> split(r).second.filter { it.first == "ok" }.map { it.second } }
        when (reply.firstOrNull()) {
            null, "@close" -> { close(); showFloatingApprovals(oks); return }
            "@shop" -> { close(); openShop(); return }
            "@forge" -> { close(); openForge(); return }
        }
        onLine()
        val (name, fields) = split(reply[0])
        title.text = name
        val band = fields.firstOrNull { it.first == "band" }?.second
        title.setTextColor(if (band != null) bandColour(band) else root.context.getColor(R.color.rifts_gold))
        line.text = reply.getOrElse(1) { "" }
        chime(oks)
        approvals.text = approvalText(oks)
        approvals.visibility = if (oks.isEmpty()) View.GONE else View.VISIBLE
        showInterrupt(fields.firstOrNull { it.first == "irq" }?.second)
        fields.firstOrNull { it.first == "sfx" }?.let { sound(it.second) }
        options.removeAllViews()
        val density = root.resources.displayMetrics.density
        val labels = (2 until reply.size).map { split(reply[it]) }
        // A single Continue / Close sits on the right, as before; responses are a vertical list.
        val isList = labels.size > 1 || labels.any { it.second.isNotEmpty() }
        if (!isList) {
            val row = LinearLayout(root.context).apply { orientation = LinearLayout.HORIZONTAL; gravity = android.view.Gravity.END }
            options.addView(row)
            labels.firstOrNull()?.let { (text, _) ->
                row.addView(Button(root.context).apply {
                    this.text = text
                    textSize = 12f
                    isAllCaps = false
                    setTextColor(context.getColor(R.color.rifts_gold_light))
                    setBackgroundResource(R.drawable.pause_row_button_primary)
                    setPadding((12 * density).toInt(), 0, (12 * density).toInt(), 0)
                    setOnClickListener { show(talk(talkingTo, 0)) }
                }, LinearLayout.LayoutParams(LinearLayout.LayoutParams.WRAP_CONTENT, (38 * density).toInt()))
            }
        } else {
            labels.forEachIndexed { option, (text, f) ->
                val tone = f.firstOrNull { it.first == "t" }?.second
                val lock = f.firstOrNull { it.first == "lock" }?.second
                val tag = f.firstOrNull { it.first == "tag" }?.second
                val colour = col(when {
                    lock != null -> R.color.tone_locked
                    tone == "M" -> R.color.tone_mercy
                    tone == "I" -> R.color.tone_iron
                    else -> R.color.rifts_text
                })
                val sb = android.text.SpannableStringBuilder()
                if (tag != null) {
                    sb.append("[").append(tag).append("] ")
                    sb.setSpan(android.text.style.ForegroundColorSpan(col(if (lock != null) R.color.tone_locked else R.color.tag_gold)), 0, sb.length, 0)
                }
                val at = sb.length
                sb.append(text)
                sb.setSpan(android.text.style.ForegroundColorSpan(colour), at, sb.length, 0)
                if (lock != null) {
                    val la = sb.length
                    sb.append("   ").append(lock)
                    sb.setSpan(android.text.style.RelativeSizeSpan(0.85f), la, sb.length, 0)
                    sb.setSpan(android.text.style.ForegroundColorSpan(colour), la, sb.length, 0)
                }
                options.addView(Button(root.context).apply {
                    this.text = sb
                    textSize = 13f
                    isAllCaps = false
                    gravity = android.view.Gravity.START or android.view.Gravity.CENTER_VERTICAL
                    setBackgroundResource(if (option == 0 && lock == null) R.drawable.pause_row_button_primary else R.drawable.pause_row_button)
                    setPadding((30 * density).toInt(), 0, (30 * density).toInt(), 0)   // clear of the frame's end caps
                    if (lock != null) {
                        alpha = 0.75f
                        val icon = context.getDrawable(R.drawable.act_locked)?.mutate()   // the steel padlock
                        icon?.setBounds(0, 0, (20 * density).toInt(), (20 * density).toInt())
                        setCompoundDrawables(icon, null, null, null)
                        compoundDrawablePadding = (8 * density).toInt()
                        // A locked response does nothing: it shows what a stronger Mercy or Iron would open.
                    } else setOnClickListener { show(talk(talkingTo, option)) }
                }, LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, (36 * density).toInt()).apply {
                    if (option > 0) topMargin = (4 * density).toInt()
                })
            }
        }
        panel.visibility = View.VISIBLE
    }

    private fun col(colourRes: Int) = root.context.getColor(colourRes)

    // "M:3.0:Pull Hale back" -> a blue prompt on the left for three seconds (red on the right).
    private fun showInterrupt(spec: String?) {
        handler.removeCallbacks(hideInterrupt)
        if (spec == null) { interrupt.visibility = View.GONE; return }
        val parts = spec.split(':', limit = 3)
        val iron = parts.getOrNull(0) == "I"
        val secs = parts.getOrNull(1)?.toFloatOrNull() ?: 3f
        interrupt.text = parts.getOrNull(2) ?: ""
        // The gold button with its trim turned Iron red or Mercy blue (tools/ui/kit_sheets.py tones): a flat
        // colour tint over the 9-patch used to flatten its bevel.
        interrupt.kitBackground(interrupt.context.getDrawable(if (iron) R.drawable.ui_button_iron else R.drawable.ui_button_mercy)!!)
        (interrupt.layoutParams as android.widget.FrameLayout.LayoutParams).gravity =
            android.view.Gravity.CENTER_VERTICAL or (if (iron) android.view.Gravity.END else android.view.Gravity.START)
        interrupt.requestLayout()
        interrupt.setOnClickListener {
            interrupt.visibility = View.GONE
            handler.removeCallbacks(hideInterrupt)
            show(talk(talkingTo, INTERRUPT))
        }
        interrupt.visibility = View.VISIBLE
        sound("interrupt")
        handler.postDelayed(hideInterrupt, (secs * 1000).toLong())
    }

    // A scene the story has moved past (test modes skip ahead) leaves its panel
    // up until Continue: take it down. One still waiting stays.
    fun isOpen() = talkingTo >= 0   // a conversation or scene is on screen
    fun closeStaleScene() { if (talkingTo == SCENE && !sceneWaiting()) close() }

    fun close() {
        talkingTo = -1
        panel.visibility = View.GONE
        handler.removeCallbacks(hideInterrupt)
        interrupt.visibility = View.GONE
        panelClosed()
    }
}
