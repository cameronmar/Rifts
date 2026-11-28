package com.example.rifts

import android.content.Context
import android.view.MotionEvent
import android.view.View
import android.view.ViewGroup
import android.widget.FrameLayout

/**
 * The overlay's root (the HUD and every screen sit in it, over the game's surface).
 *
 * Android hands a gesture's later fingers to whichever view took its first one. So with a thumb on
 * the joystick (or a held button), a second finger dragging on the open screen landed in the HUD,
 * where nothing used it, and never reached the engine: no turning the close camera while moving.
 * Here such a finger (one that lands on no control) is passed straight to the engine's look
 * drag, the same one a lone finger on the surface drives. [look]: action 0 down, 1 move, 2 up, 3 cancel.
 */
class HudRoot(
    context: Context,
    private val enabled: () -> Boolean,
    private val look: (action: Int, id: Int, x: Float, y: Float) -> Unit,
) : FrameLayout(context) {
    private val passed = HashSet<Int>()

    override fun dispatchTouchEvent(ev: MotionEvent): Boolean {
        val handled = super.dispatchTouchEvent(ev)
        when (ev.actionMasked) {
            MotionEvent.ACTION_DOWN -> passed.clear()   // a lone first finger reaches the surface itself
            MotionEvent.ACTION_POINTER_DOWN -> {
                val i = ev.actionIndex
                val x = ev.getX(i); val y = ev.getY(i)
                if (enabled() && !onControl(this, x, y)) {
                    val id = ev.getPointerId(i)
                    passed.add(id)
                    look(0, id, x, y)
                }
            }
            MotionEvent.ACTION_MOVE ->
                for (i in 0 until ev.pointerCount) {
                    val id = ev.getPointerId(i)
                    if (id in passed) look(1, id, ev.getX(i), ev.getY(i))
                }
            MotionEvent.ACTION_POINTER_UP, MotionEvent.ACTION_UP -> {
                val i = ev.actionIndex
                val id = ev.getPointerId(i)
                if (passed.remove(id)) look(2, id, ev.getX(i), ev.getY(i))
                if (ev.actionMasked == MotionEvent.ACTION_UP) passed.clear()
            }
            MotionEvent.ACTION_CANCEL -> {
                for (id in passed) look(3, id, 0f, 0f)
                passed.clear()
            }
        }
        return handled
    }

    // Is (x, y) (in v's coordinates) on a visible control: anything clickable (buttons, the stick)?
    private fun onControl(v: View, x: Float, y: Float): Boolean {
        if (v !== this && (v.visibility != View.VISIBLE || x < 0 || y < 0 || x >= v.width || y >= v.height)) return false
        if (v !== this && (v.isClickable || v.isLongClickable)) return true
        if (v is ViewGroup)
            for (c in v.childCount - 1 downTo 0) {
                val child = v.getChildAt(c)
                if (onControl(child, x - child.left - child.translationX + v.scrollX, y - child.top - child.translationY + v.scrollY)) return true
            }
        return false
    }
}
