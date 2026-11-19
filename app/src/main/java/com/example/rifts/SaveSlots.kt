package com.example.rifts

import android.content.Context
import java.text.DateFormat
import java.util.Date

// Three save slots in SharedPreferences "rifts_save". Slot 1 keeps the key
// the single save always used ("character"), so an old save is slot 1 as it
// is, with nothing to move. Each slot also stores a summary written at save
// time ("name|level|story stage", Renderer::getSaveSummary) and when it saved.
object SaveSlots {
    const val COUNT = 3

    private fun prefs(c: Context) = c.getSharedPreferences("rifts_save", Context.MODE_PRIVATE)
    private fun key(slot: Int) = if (slot == 1) "character" else "character_$slot"

    fun has(c: Context, slot: Int) = prefs(c).contains(key(slot))
    fun data(c: Context, slot: Int): String? = prefs(c).getString(key(slot), null)
    fun used(c: Context) = (1..COUNT).filter { has(c, it) }

    // The account (Account.h): one per install, shared by every slot. Empty
    // before the account/character split; the engine reads that as a new account.
    fun account(c: Context): String = prefs(c).getString("account", "") ?: ""
    fun writeAccount(c: Context, data: String) { if (data.isNotEmpty()) prefs(c).edit().putString("account", data).apply() }

    fun write(c: Context, slot: Int, data: String, summary: String) {
        prefs(c).edit()
            .putString(key(slot), data)
            .putString("summary_$slot", summary)
            .putLong("time_$slot", System.currentTimeMillis())
            .apply()
    }

    // "Slot 2 · Aria · Level 4 · The Collar · 6 Nov 2026 10:42", or "Slot 3 · Empty".
    fun describe(c: Context, slot: Int): String {
        val d = data(c, slot) ?: return "Slot $slot  ·  Empty"
        val p = prefs(c)
        // Saves from before the summary existed: name and level from the save itself.
        val parts = (p.getString("summary_$slot", null) ?: fallback(d)).split("|")
        val name = parts.getOrNull(0)?.takeIf { it.isNotBlank() } ?: "Unnamed"
        val level = parts.getOrNull(1) ?: "?"
        val stage = parts.getOrNull(2)?.takeIf { it.isNotBlank() }
        val time = p.getLong("time_$slot", 0L).takeIf { it > 0 }
            ?.let { DateFormat.getDateTimeInstance(DateFormat.MEDIUM, DateFormat.SHORT).format(Date(it)) }
        return listOfNotNull("Slot $slot", name, "Level $level", stage, time).joinToString("  ·  ")
    }

    private fun fallback(d: String): String {
        val fields = d.split("|")
        val name = fields.firstOrNull { it.startsWith("name") }?.removePrefix("name") ?: ""
        return "$name|${fields.firstOrNull() ?: "?"}|"
    }
}
