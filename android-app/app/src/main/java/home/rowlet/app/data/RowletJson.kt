package home.rowlet.app.data

import java.util.Base64
import org.json.JSONArray
import org.json.JSONObject

object RowletJson {
    fun parseSnapshot(
        json: JSONObject,
        linkMode: LinkMode,
        previousTalks: List<TalkItem> = emptyList(),
        previousTalksKnown: Boolean = false,
        previousNotes: List<NoteItem> = emptyList(),
        previousNotesKnown: Boolean = false,
    ): RowletSnapshot {
        val last = json.optJSONObject("last")
        val acObj = json.optJSONObject("ac_state")
        val theatreObj = json.optJSONObject("theatre")
        val musicObj = json.optJSONObject("music")
        val macObj = json.optJSONObject("mac")
        val answersObj = json.optJSONObject("answers")
        val timersArr = if (json.has("timers") && !json.isNull("timers")) json.optJSONArray("timers") else null
        val talksArr = if (json.has("talks") && !json.isNull("talks")) json.optJSONArray("talks") else null

        val ac = if (acObj != null && acObj.optBoolean("known", true)) {
            AcState(
                known = true,
                on = acObj.optBoolean("on", false),
                temp = acObj.optInt("temp", 24).coerceIn(16, 30),
                mode = acObj.optString("mode", "cool").ifBlank { "cool" },
                fan = acObj.optString("fan", "auto").ifBlank { "auto" },
                sure = acObj.optString("sure", ""),
            )
        } else {
            AcState(known = false)
        }

        val theatre = if (theatreObj != null && theatreObj.optBoolean("known", true)) {
            TheatreState(
                known = true,
                on = theatreObj.optBoolean("on", false),
                volume = theatreObj.optInt("volume", 0).coerceAtLeast(0),
                steps = theatreObj.optInt("steps", 30).coerceAtLeast(1),
                muted = theatreObj.optBoolean("muted", false),
                source = theatreObj.optString("source", ""),
                viaMac = theatreObj.optBoolean("viaMac", false),
                sure = theatreObj.optString("sure", ""),
            )
        } else {
            TheatreState(known = false)
        }

        val music = if (musicObj != null && musicObj.optBoolean("known", true)) {
            MusicState(
                known = true,
                playing = musicObj.optBoolean("playing", false),
                title = musicObj.optString("title", ""),
                volume = musicObj.optInt("volume", 0).coerceIn(0, 100),
            )
        } else {
            MusicState(known = false)
        }

        val mac = if (macObj != null && macObj.optBoolean("known", true)) {
            MacState(
                known = true,
                online = macObj.optBoolean("online", false),
                busy = macObj.optBoolean("busy", false),
                worker = macObj.optString("worker", "").lowercase(),
                step = macObj.optString("step", ""),
            )
        } else {
            MacState(known = false)
        }

        val answers = if (answersObj != null) {
            val modelsArr = answersObj.optJSONArray("models")
            val parsedModels = ArrayList<AnswerModelStatus>()
            if (modelsArr != null) {
                for (i in 0 until modelsArr.length()) {
                    val m = modelsArr.optJSONObject(i)
                    val id = m?.optString("id", "")?.trim().orEmpty()
                    if (m != null && id.isNotEmpty()) {
                        parsedModels.add(
                            AnswerModelStatus(
                                id = id,
                                tag = m.optString("tag", id).ifBlank { id },
                                free = m.optBoolean("free", true),
                                untilSec = m.optLong("until", 0L),
                                today = m.optInt("today", 0).coerceAtLeast(0),
                            )
                        )
                    }
                }
            }
            AnswersState(
                known = true,
                choice = answersObj.optString("choice", "auto").ifBlank { "auto" },
                now = answersObj.optString("now", ""),
                models = parsedModels,
            )
        } else {
            AnswersState(known = false)
        }

        val timers = timersArr?.let { parseTimers(it) } ?: emptyList()
        val talks = if (talksArr != null) parseTalks(talksArr) else previousTalks
        val notesArr = if (json.has("notes") && !json.isNull("notes")) json.optJSONArray("notes") else null
        val notesObj = if (notesArr == null && json.has("notes") && !json.isNull("notes")) json.optJSONObject("notes") else null
        val notes = when {
            notesArr != null -> parseNotesArray(notesArr)
            notesObj != null -> parseNotesObject(notesObj)
            else -> previousNotes
        }
        val notesQueued = json.optInt("notes_queued", 0).coerceAtLeast(0)
        val configState = json.optJSONObject("config")?.let { parseConfig(it) }
        val updateState = json.optJSONObject("update")?.let { parseUpdate(it) }

        val rawMood = json.optString("mood", "idle")
        val mutedVal = if (json.has("muted") && !json.isNull("muted")) json.optBoolean("muted") else {
            if (rawMood.equals("muted", ignoreCase = true)) true else null
        }
        val silentVal = if (json.has("silent") && !json.isNull("silent")) json.optBoolean("silent") else null

        val glObj = json.optJSONObject("gemini_limit")
        val geminiLimit = glObj?.let { g ->
            val b5 = g.optJSONObject("five_hour")?.let {
                GeminiBucket(it.optInt("percent", 0), it.optString("reset_time", ""), it.optString("description", ""))
            }
            val bw = g.optJSONObject("weekly")?.let {
                GeminiBucket(it.optInt("percent", 0), it.optString("reset_time", ""), it.optString("description", ""))
            }
            GeminiLimit(g.optLong("updated_at", 0L), b5, bw)
        }

        val faceBytes = if (json.has("face") && !json.isNull("face")) {
            val b64 = json.optString("face", "")
            if (b64.length > 20) {
                try {
                    Base64.getDecoder().decode(b64.trim())
                } catch (_: Exception) {
                    null
                }
            } else null
        } else null

        return RowletSnapshot(
            linkMode = linkMode,
            online = json.optBoolean("online", true),
            rssi = json.optInt("rssi", 0),
            phase = json.optInt("phase", 0),
            mood = rawMood,
            model = json.optString("model", ""),
            lineOpen = json.optBoolean("line", false),
            volume = json.optInt("volume", -1),
            muted = mutedVal,
            silent = silentVal,
            lastHeard = last?.optString("heard", "") ?: "",
            lastSaid = last?.optString("said", "") ?: "",
            lastActionMs = last?.takeIf { it.has("action_ms") }?.optInt("action_ms"),
            lastFirstSoundMs = last?.takeIf { it.has("first_sound_ms") }?.optInt("first_sound_ms"),
            ramFreeBytes = if (json.has("ram") && !json.isNull("ram")) json.optInt("ram") else null,
            ramLowBytes = if (json.has("ram_low") && !json.isNull("ram_low")) json.optInt("ram_low") else null,
            uptimeSec = if (json.has("up") && !json.isNull("up")) json.optInt("up") else null,
            lostAudio = if (json.has("lost") && !json.isNull("lost")) json.optInt("lost") else null,
            lateAudio = if (json.has("late") && !json.isNull("late")) json.optInt("late") else null,
            noiseDb = if (json.has("quiet") && !json.isNull("quiet")) json.optDouble("quiet") else null,
            levelDb = if (json.has("level") && !json.isNull("level")) json.optDouble("level") else null,
            frames = if (json.has("frames") && !json.isNull("frames")) json.optInt("frames") else null,
            frameMs = if (json.has("frame_ms") && !json.isNull("frame_ms")) json.optInt("frame_ms") else null,
            buttonsCount = if (json.has("buttons") && !json.isNull("buttons")) json.optInt("buttons") else null,
            startReason = if (json.has("start") && !json.isNull("start")) json.optString("start") else null,
            ac = ac,
            theatre = theatre,
            music = music,
            mac = mac,
            answers = answers,
            timersKnown = timersArr != null,
            timers = timers,
            talksKnown = talksArr != null || previousTalksKnown,
            talks = talks,
            notesKnown = notesArr != null || notesObj != null || previousNotesKnown,
            notes = notes,
            notesQueued = notesQueued,
            config = configState,
            update = updateState,
            geminiLimit = geminiLimit,
            faceSnapshot = faceBytes,
            faceSeq = if (faceBytes != null) 1 else 0,
            ringPhoneAt = json.optLong("ring_phone_at", 0L),
            isExample = false,
            sourceTag = json.optString("source", if (linkMode == LinkMode.HOME) "lan" else "cloud"),
        )
    }

    fun parseTimers(arr: JSONArray): List<TimerItem> {
        val out = ArrayList<TimerItem>(arr.length())
        val nowSec = System.currentTimeMillis() / 1000L
        for (i in 0 until arr.length()) {
            val o = arr.optJSONObject(i) ?: continue
            val rem = when {
                o.has("remaining_s") -> o.optInt("remaining_s", 0)
                o.has("end") -> (o.optLong("end", nowSec) - nowSec).toInt()
                else -> 0
            }.coerceAtLeast(0)
            val ringing = o.optBoolean("ringing", false) ||
                o.optString("state", "").equals("ringing", ignoreCase = true) ||
                o.optString("status", "").equals("ringing", ignoreCase = true) ||
                o.optString("kind", "").equals("ringing", ignoreCase = true)
            out.add(
                TimerItem(
                    id = o.optInt("id", i + 1),
                    label = o.optString("label", "Timer").ifBlank { "Timer" },
                    remainingSec = rem,
                    name = o.optString("name", ""),
                    kind = o.optString("kind", ""),
                    device = o.optString("device", ""),
                    goal = o.optString("goal", ""),
                    endSec = o.optLong("end", 0L),
                    words = o.optString("words", ""),
                    why = o.optString("why", ""),
                    ringing = ringing,
                )
            )
        }
        return out.sortedWith(compareByDescending<TimerItem> { it.ringing }.thenBy { it.remainingSec })
    }

    fun parseConfig(o: JSONObject): RowletConfigState = RowletConfigState(
        version = o.optInt("version", 0),
        normal = o.optBoolean("normal", o.optInt("version", 0) == 0),
        trial = o.optBoolean("trial", false),
        badTalks = o.optInt("bad_talks", 0),
        rolledBack = o.optInt("rolled_back", 0),
        ear1 = if (o.has("ear1") && !o.isNull("ear1")) o.optDouble("ear1") else null,
        ear2 = if (o.has("ear2") && !o.isNull("ear2")) o.optDouble("ear2") else null,
        weak = if (o.has("weak") && !o.isNull("weak")) o.optDouble("weak") else null,
        weakPerHour = if (o.has("weak_per_hour") && !o.isNull("weak_per_hour")) o.optInt("weak_per_hour") else null,
        weakGapS = if (o.has("weak_gap_s") && !o.isNull("weak_gap_s")) o.optInt("weak_gap_s") else null,
        lastError = o.optString("last_error", ""),
    )

    fun parseUpdate(o: JSONObject): RowletUpdateState = RowletUpdateState(
        running = o.optInt("running", 0),
        available = o.optBoolean("available", false),
        version = o.optInt("version", 0),
        note = o.optString("note", ""),
        sizeBytes = o.optLong("size", 0L),
        state = o.optString("state", "idle").ifBlank { "idle" },
        progress = o.optInt("progress", 0).coerceIn(0, 100),
        piecesDone = o.optInt("pieces_done", 0).coerceAtLeast(0),
        piecesTotal = o.optInt("pieces_total", 0).coerceAtLeast(0),
        rollbackPending = o.optBoolean("rollback_pending", false),
        blocked = o.optInt("blocked", 0),
        lastError = o.optString("last_error", ""),
    )

    fun parseNotesArray(arr: JSONArray): List<NoteItem> {
        val cutoff = (System.currentTimeMillis() / 1000L) - 3600L
        val out = ArrayList<NoteItem>(arr.length())
        for (i in 0 until arr.length()) {
            val o = arr.optJSONObject(i) ?: continue
            val at = o.optLong("at", 0L)
            if (at >= cutoff) {
                out.add(
                    NoteItem(
                        id = o.optString("id", "n${at}_$i"),
                        atSec = at,
                        kind = o.optString("kind", "ear"),
                        text = o.optString("text", ""),
                        ms = if (o.has("ms") && !o.isNull("ms")) o.optInt("ms") else null,
                    )
                )
            }
        }
        return out.sortedByDescending { it.atSec }
    }

    fun parseNotesObject(obj: JSONObject?): List<NoteItem> {
        if (obj == null) return emptyList()
        val cutoff = (System.currentTimeMillis() / 1000L) - 3600L
        val out = ArrayList<NoteItem>()
        val keys = obj.keys()
        while (keys.hasNext()) {
            val k = keys.next()
            val o = obj.optJSONObject(k) ?: continue
            val at = o.optLong("at", 0L)
            if (at >= cutoff) {
                out.add(
                    NoteItem(
                        id = k,
                        atSec = at,
                        kind = o.optString("kind", "ear"),
                        text = o.optString("text", ""),
                        ms = if (o.has("ms") && !o.isNull("ms")) o.optInt("ms") else null,
                    )
                )
            }
        }
        return out.sortedByDescending { it.atSec }
    }

    fun parseTalks(arr: JSONArray): List<TalkItem> {
        val cutoff = (System.currentTimeMillis() / 1000L) - 3600L
        val out = ArrayList<TalkItem>(arr.length())
        for (i in 0 until arr.length()) {
            val o = arr.optJSONObject(i) ?: continue
            val at = o.optLong("at", 0L)
            if (at >= cutoff) {
                out.add(
                    TalkItem(
                        atSec = at,
                        heard = o.optString("heard", ""),
                        did = o.optString("did", ""),
                        said = o.optString("said", ""),
                    )
                )
            }
        }
        return out.sortedByDescending { it.atSec }
    }

    fun parseTalksObject(obj: JSONObject?): List<TalkItem> {
        if (obj == null) return emptyList()
        val cutoff = (System.currentTimeMillis() / 1000L) - 3600L
        val out = ArrayList<TalkItem>()
        val keys = obj.keys()
        while (keys.hasNext()) {
            val k = keys.next()
            val o = obj.optJSONObject(k) ?: continue
            val at = o.optLong("at", 0L)
            if (at >= cutoff) {
                out.add(
                    TalkItem(
                        atSec = at,
                        heard = o.optString("heard", ""),
                        did = o.optString("did", ""),
                        said = o.optString("said", ""),
                    )
                )
            }
        }
        return out.sortedByDescending { it.atSec }
    }
}
