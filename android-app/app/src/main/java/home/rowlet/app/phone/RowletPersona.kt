package home.rowlet.app.phone

import home.rowlet.app.data.RowletSnapshot
import home.rowlet.app.data.TalkItem

/**
 * Shared Rowlet persona matching ../rowlet-program/components/rowlet/mind.h
 * so the phone feels like the exact same Rowlet as the room device.
 */
object RowletPersona {
    const val SYSTEM_RULES = """You are the voice of Rowlet, a small round-eyed pet robot and voice assistant. You call the owner "boss".
Speak in one or two short sentences, warm, quick, and a little playful. No lists or emojis.
You speak only English and Hindi (or a mix). Answer in the language spoken to you.
Temperatures are in Celsius and times are Indian time.
Coordinate smoothly with the room device (infrared AC and home theatre), the Mac (music, browser, tasks), and the phone (position, camera, find my phone).
Raw GPS coordinates never leave the phone: only report "home", "on the way", or "away" and distance in km."""

    fun buildContextPrompt(snapshot: RowletSnapshot, zone: ZoneReport? = null): String {
        val sb = StringBuilder()
        sb.appendLine("RIGHT NOW:")
        sb.appendLine("- Rowlet room device: ${if (snapshot.online) "online (${snapshot.rssi} dBm)" else "offline"}")
        if (snapshot.ac.known) {
            sb.appendLine("- AC: ${if (snapshot.ac.on) "on, ${snapshot.ac.temp}°C, ${snapshot.ac.mode}, fan ${snapshot.ac.fan}" else "off"}")
        }
        if (snapshot.theatre.known) {
            val volTxt = if (snapshot.theatre.viaMac && snapshot.theatre.volume > 0) ", vol ${snapshot.theatre.volume}%" else ""
            val muteTxt = if (snapshot.theatre.muted) ", muted" else ""
            val srcTxt = if (snapshot.theatre.source.isNotBlank()) ", ${snapshot.theatre.source}" else ""
            sb.appendLine("- Home theatre: ${if (snapshot.theatre.on) "on$volTxt$muteTxt$srcTxt" else "off"}")
        }
        if (snapshot.music.known) {
            sb.appendLine("- Music on Mac: ${if (snapshot.music.playing) "playing ${snapshot.music.title}" else "paused"}, vol ${snapshot.music.volume}%")
        }
        if (zone != null) {
            sb.appendLine("- Owner phone location: ${zone.zone} (${zone.distanceKm} km from home)")
        }
        if (snapshot.talks.isNotEmpty()) {
            sb.appendLine("RECENT HOUR:")
            snapshot.talks.take(8).forEach { t: TalkItem ->
                sb.appendLine("- Heard: \"${t.heard}\" -> Did: ${t.did} -> Said: \"${t.said}\"")
            }
        }
        return sb.toString()
    }
}
