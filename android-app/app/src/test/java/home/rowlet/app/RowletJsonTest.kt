package home.rowlet.app

import home.rowlet.app.data.LinkMode
import home.rowlet.app.data.RowletJson
import org.json.JSONObject
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

class RowletJsonTest {
    @Test
    fun realRowletStateNeverInventsMissingFields() {
        val raw = """
            {"rowlet":1,"up":1131,"key":53,"online":true,"rssi":-34,"phase":0,"mood":"hum","model":"3.8-LIVE",
             "line":false,"volume":100,"quiet":71.7,"lost":0,"ram":110487,"ram_low":39988,"buttons":17,
             "last":{"heard":"Alexa, turn off the AC.","said":"Done boss, the AC is turned off."}}
        """.trimIndent()
        val snap = RowletJson.parseSnapshot(JSONObject(raw), LinkMode.HOME)
        assertTrue(snap.online)
        assertEquals("hum", snap.mood)
        assertEquals(-34, snap.rssi)
        assertEquals(100, snap.volume)
        assertFalse(snap.ac.known)
        assertFalse(snap.theatre.known)
        assertFalse(snap.music.known)
        assertFalse(snap.timersKnown)
        assertFalse(snap.talksKnown)
        assertNull(snap.geminiLimit)
    }

    @Test
    fun parsesExtendedStateGeminiLimitAndPrunesOldTalks() {
        val now = System.currentTimeMillis() / 1000L
        val raw = """
            {"rowlet":1,"online":true,"rssi":-44,"mood":"idle","model":"3.8-LIVE","volume":70,
             "ac_state":{"known":true,"on":true,"temp":24,"mode":"cool","fan":"auto"},
             "theatre":{"known":true,"on":true,"muted":false,"source":"TV","viaMac":true},
             "music":{"known":true,"playing":true,"title":"Midnight City","volume":55},
             "timers":[{"id":1,"label":"Tea","remaining_s":240}],
             "talks":[
               {"at":${now - 4000},"heard":"old","did":"x","said":"dropped"},
               {"at":${now - 120},"heard":"fresh","did":"y","said":"kept"}
             ],
             "gemini_limit":{"updated_at":$now,"five_hour":{"percent":74,"reset_time":"2026-12-29T23:23:36Z"},"weekly":{"percent":91,"reset_time":"2027-01-05T12:46:58Z"}}}
        """.trimIndent()
        val snap = RowletJson.parseSnapshot(JSONObject(raw), LinkMode.INTERNET)
        assertTrue(snap.ac.known && snap.ac.on)
        assertEquals(24, snap.ac.temp)
        assertTrue(snap.music.known && snap.music.playing)
        assertEquals("Midnight City", snap.music.title)
        assertEquals(1, snap.timers.size)
        assertEquals(1, snap.talks.size)
        assertEquals("fresh", snap.talks[0].heard)
        assertEquals(74, snap.geminiLimit?.fiveHour?.percent)
        assertEquals(91, snap.geminiLimit?.weekly?.percent)
    }
}
