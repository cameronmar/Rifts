package com.example.rifts

import android.content.Context
import android.view.Gravity
import android.view.View
import android.view.animation.OvershootInterpolator
import android.widget.FrameLayout
import android.widget.ImageView
import android.widget.LinearLayout
import android.widget.TextView
import androidx.core.content.ContextCompat

// What the HUD may show (Tutorial.h's HudUnlock bits).
object HudUnlock {
    const val MAGIC = 1
    const val DODGE = 2
    const val ROLL = 4
    const val TARGET = 8
    const val QUESTS = 16
    const val MENU = 32
    const val ULTIMATE = 64
    const val DUNGEONS = 128
    const val FORGE = 256
    const val SETTLEMENT = 512
    const val COMMAND = 1024
    const val HEAL = 2048
    const val ALL = 4095
}

// The lessons' panel (docs/TUTORIAL.md): what to do now, with a gem for each lesson, between the two
// thumbs. The button it's about swells and settles until it's used. Between lessons the same panel
// introduces a control the first time the story gives it to you.
class TutorialView(context: Context, private val sound: (String) -> Unit) {
    private val dp = context.resources.displayMetrics.density
    private fun px(v: Int) = (v * dp).toInt()
    private val icon = ImageView(context)
    private val title = TextView(context)
    private val line = TextView(context)
    private val gems = List(LESSONS) { ImageView(context) }
    private val gemRow = LinearLayout(context)
    val view = LinearLayout(context)

    private var shown = -1               // the engine's word last drawn
    private var pulsing: View? = null
    private var hurtShown = false
    private val tips = ArrayDeque<Tip>()
    private var tipUntil = 0L

    private class Tip(val title: String, val line: String, val icon: Int)

    companion object {
        private const val LESSONS = 5
        private const val TIP_MS = 6000L
        private const val ATTACK = 1
        private const val PARRY = 2
        private const val WAKE = 3
        private const val MAGIC = 4
        private const val DODGE = 5
        private const val ROLL = 6
        private const val FINISH = 7
        private const val HEAL = 8          // (not a lesson: the potion's button, for the prompt about it)
    }

    init {
        view.orientation = LinearLayout.HORIZONTAL
        view.gravity = Gravity.CENTER_VERTICAL
        view.setBackgroundResource(R.drawable.ui_panel_small)
        view.setPadding(px(16), px(9), px(18), px(10))
        view.visibility = View.GONE
        view.isClickable = false          // the camera's drag passes through it

        val socket = FrameLayout(context)
        socket.setBackgroundResource(R.drawable.ui_action_button)
        socket.addView(icon, FrameLayout.LayoutParams(-1, -1).apply { setMargins(px(9), px(9), px(9), px(9)) })
        view.addView(socket, LinearLayout.LayoutParams(px(48), px(48)))

        val words = LinearLayout(context).apply { orientation = LinearLayout.VERTICAL }
        val head = LinearLayout(context).apply { gravity = Gravity.CENTER_VERTICAL }
        title.apply {
            textSize = 14f
            setTypeface(typeface, android.graphics.Typeface.BOLD)
            setTextColor(ContextCompat.getColor(context, R.color.rifts_gold_light))
            setShadowLayer(3f, 0f, 1f, android.graphics.Color.BLACK)
        }
        head.addView(title, LinearLayout.LayoutParams(0, -2, 1f))
        gemRow.orientation = LinearLayout.HORIZONTAL
        gems.forEach { gemRow.addView(it, LinearLayout.LayoutParams(px(17), px(17)).apply { leftMargin = px(2) }) }
        head.addView(gemRow)
        words.addView(head, LinearLayout.LayoutParams(-1, -2))
        line.apply {
            textSize = 12f
            maxLines = 2
            setTextColor(ContextCompat.getColor(context, R.color.rifts_text))
            setShadowLayer(3f, 0f, 1f, android.graphics.Color.BLACK)
        }
        words.addView(line, LinearLayout.LayoutParams(-1, -2).apply { topMargin = px(2) })
        view.addView(words, LinearLayout.LayoutParams(0, -2, 1f).apply { leftMargin = px(10) })
    }

    // The lesson now (Renderer::tutorialShown): step, blows landed, lessons done, "well done" showing, done or moved on from.
    // `visible`: the HUD is up with no conversation over it. `button` finds the control a step is about.
    // `hurt`: badly hurt, with a healing potion and never having drunk one: it says so till they do.
    fun update(word: Int, visible: Boolean, hurt: Boolean, button: (Int) -> View?) {
        val step = word and 15
        // The Proctor's lessons (Simulation::bossLessonNow_): his blow comes in slowly, one button to press.
        val boss = (word shr 16) and 3
        if (boss != 0 && visible) {
            if (word == shown) return
            shown = word
            tipUntil = 0L
            hurtShown = false
            gemRow.visibility = View.GONE
            when (boss) {
                1 -> set("Perfect parry", "Tap guard just as it lands. A perfect parry lays him open.", iconFor(PARRY))
                2 -> set("Perfect dodge", "Tap dodge just as it lands. A kick goes through a guard.", iconFor(DODGE))
                else -> set("Perfect roll", "Tap roll just as it lands. His heavy blow goes through a guard.", iconFor(ROLL))
            }
            pulse(button(if (boss == 1) PARRY else if (boss == 2) DODGE else ROLL))
            view.visibility = View.VISIBLE
            pop(); sound("coin")
            return
        }
        if (step == 0 || step == WAKE || !visible) {
            shown = -1
            if (step != 0 || !visible) { pulse(null); hurtShown = false; view.visibility = View.GONE; return }
            if (hurt) {
                if (hurtShown) return
                hurtShown = true
                tipUntil = 0L
                gemRow.visibility = View.GONE
                set("You're hurt", "Get clear of them. Tap the potion to drink it.", R.drawable.act_potion)
                pulse(button(HEAL))
                pop(); sound("coin")
                return
            }
            hurtShown = false
            pulse(null)
            showTip()
            return
        }
        if (word == shown) return
        val fresh = shown < 0 || (shown and 15) != step
        shown = word
        tipUntil = 0L
        val hits = (word shr 4) and 15
        val done = (word shr 8) and 15
        val praise = (word shr 12) and 1 == 1
        val managed = (word shr 13) and 1 == 1
        gemRow.visibility = View.VISIBLE
        gems.forEachIndexed { i, g -> g.setImageResource(if (i < done) R.drawable.hud_ultimate else R.drawable.ui_socket_ring); g.alpha = if (i < done) 1f else 0.55f }
        when {
            praise -> set(if (managed) "Well done" else "We'll move on", if (managed) "" else "Keep trying that one as you fight.", iconFor(step - 1))
            step == ATTACK -> set("Attack", "Tap the attack button to strike him. $hits of 3", iconFor(ATTACK))
            step == PARRY -> set("Parry", "When the ring flashes, tap the guard. Then strike him.", iconFor(PARRY))
            step == MAGIC -> set("Magic", "Tap your new spell to cast it at him.", iconFor(MAGIC))
            step == DODGE -> set("Dodge", "Tap dodge as he swings, and the blow misses.", iconFor(DODGE))
            step == ROLL -> set("Roll", "Push the stick and tap roll to get clear.", iconFor(ROLL))
            step == FINISH -> set("Keep them safe", "Use everything you've learned.", iconFor(ATTACK))
        }
        pulse(if (praise || step == FINISH) null else button(step))
        if (fresh || praise) { pop(); if (praise && managed) sound("quest") }
    }

    // Controls the story has just given the player: introduced one at a time, out of a lesson.
    fun introduce(gained: Int) {
        fun tip(bit: Int, t: String, l: String, i: Int) { if (gained and bit != 0) tips.addLast(Tip(t, l, i)) }
        tip(HudUnlock.HEAL, "Healing potions", "Tap the red bottle to drink one. You carry three, and they fill again after a fight.", R.drawable.act_potion)
        tip(HudUnlock.QUESTS, "Quests", "The book is your journal. The winged boots run you to the next objective.", R.drawable.hud_quests)
        tip(HudUnlock.TARGET, "Lock on", "Tap to lock on to an enemy. Tap again for the next one. Hold to let go.", R.drawable.hud_target)
        tip(HudUnlock.MENU, "Your menu", "Tap the lion for your character, pack and skills. You have points to spend.", R.drawable.lion_icon_character)
        tip(HudUnlock.DUNGEONS, "Dungeons", "Replay a dungeon's stages from the lion menu.", R.drawable.hq_icon_dungeons)
        tip(HudUnlock.FORGE, "The forge", "Make and improve your gear. It's in the lion menu.", R.drawable.lion_icon_forge)
        tip(HudUnlock.ULTIMATE, "Ultimates", "Each kill fills the ring round the stick. When it's full, tap the lit button.", R.drawable.hud_ultimate)
        tip(HudUnlock.SETTLEMENT, "Your settlement", "There's ground above the den to build on. It's in the lion menu.", R.drawable.lion_icon_hq)
        tip(HudUnlock.COMMAND, "The war table", "Territories, research and daily contracts are on the lion menu's table.", R.drawable.hq_icon_territories)
    }

    // The first boss: what's different about him.
    fun bossTips() {
        tips.addLast(Tip("Deep red: get clear", "His heavy blows go through a guard. Roll or dodge.", R.drawable.act_roll))
        tips.addLast(Tip("Then heal", "Drink a potion once you've got clear of him.", R.drawable.act_potion))
    }

    fun clear() {
        tips.clear()
        tipUntil = 0L
        shown = -1
        pulse(null)
        view.visibility = View.GONE
    }

    private fun showTip() {
        val now = android.os.SystemClock.uptimeMillis()
        if (now < tipUntil) { view.visibility = View.VISIBLE; return }
        val t = tips.removeFirstOrNull()
        if (t == null) { view.visibility = View.GONE; return }
        gemRow.visibility = View.GONE
        set(t.title, t.line, t.icon)
        tipUntil = now + TIP_MS
        pop()
        sound("coin")
    }

    private fun iconFor(step: Int) = when (step) {
        PARRY -> R.drawable.act_parry
        WAKE, MAGIC -> R.drawable.act_magic
        DODGE -> R.drawable.act_dodge
        ROLL -> R.drawable.act_roll
        else -> R.drawable.act_attack
    }

    private fun set(t: String, l: String, i: Int) {
        title.text = t
        line.text = l
        line.visibility = if (l.isEmpty()) View.GONE else View.VISIBLE
        icon.setImageResource(i)
        view.contentDescription = "$t. $l"
        view.visibility = View.VISIBLE
    }

    private fun pop() {
        view.animate().cancel()
        view.scaleX = 0.92f; view.scaleY = 0.92f; view.alpha = 0f
        view.animate().scaleX(1f).scaleY(1f).alpha(1f).setDuration(220).setInterpolator(OvershootInterpolator(1.4f)).start()
    }

    private fun pulse(v: View?) {
        if (v === pulsing) return
        pulsing?.let { it.animate().cancel(); it.scaleX = 1f; it.scaleY = 1f }
        pulsing = v
        if (v != null) beat(v, true)
    }

    private fun beat(v: View, grow: Boolean) {
        if (v !== pulsing) return
        val s = if (grow) 1.16f else 1f
        v.animate().scaleX(s).scaleY(s).setDuration(420).withEndAction { beat(v, !grow) }.start()
    }
}
