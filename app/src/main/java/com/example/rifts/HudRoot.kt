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
 *
 * And no control ever hears of it (29 Nov 2026). Android gave it to the control already held as well: the
 * stick had both fingers, and when the thumb lifted, the camera's finger became its first, so turning the
 * camera walked the character. The views below get the gesture rebuilt without the camera's fingers.
 */
class HudRoot(
    context: Context,
    private val enabled: () -> Boolean,
    private val look: (action: Int, id: Int, x: Float, y: Float) -> Unit,
) : FrameLayout(context) {
    private val passed = HashSet<Int>()   // the camera's fingers, by id

    override fun dispatchTouchEvent(ev: MotionEvent): Boolean {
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
        }
        val handled = toControls(ev)
        when (ev.actionMasked) {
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

    // The gesture without the camera's fingers: what the views below are told.
    private fun toControls(ev: MotionEvent): Boolean {
        if (passed.isEmpty()) return super.dispatchTouchEvent(ev)
        val kept = (0 until ev.pointerCount).filter { ev.getPointerId(it) !in passed }
        if (kept.isEmpty()) return true
        var action = ev.actionMasked
        when (action) {
            MotionEvent.ACTION_DOWN, MotionEvent.ACTION_UP, MotionEvent.ACTION_POINTER_DOWN, MotionEvent.ACTION_POINTER_UP -> {
                val k = kept.indexOf(ev.actionIndex)
                if (k < 0) return true   // one of the camera's fingers came or went: nothing to the controls
                val down = action == MotionEvent.ACTION_DOWN || action == MotionEvent.ACTION_POINTER_DOWN
                action = when {
                    kept.size == 1 -> if (down) MotionEvent.ACTION_DOWN else MotionEvent.ACTION_UP   // their first on, or last off
                    down -> MotionEvent.ACTION_POINTER_DOWN or (k shl MotionEvent.ACTION_POINTER_INDEX_SHIFT)
                    else -> MotionEvent.ACTION_POINTER_UP or (k shl MotionEvent.ACTION_POINTER_INDEX_SHIFT)
                }
            }
        }
        val props = Array(kept.size) { n -> MotionEvent.PointerProperties().also { ev.getPointerProperties(kept[n], it) } }
        val coords = Array(kept.size) { n -> MotionEvent.PointerCoords().also { ev.getPointerCoords(kept[n], it) } }
        val only = MotionEvent.obtain(ev.downTime, ev.eventTime, action, kept.size, props, coords, ev.metaState, ev.buttonState,
            ev.xPrecision, ev.yPrecision, ev.deviceId, ev.edgeFlags, ev.source, ev.flags)
        val handled = super.dispatchTouchEvent(only)
        only.recycle()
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
