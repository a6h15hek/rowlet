package home.rowlet.app.tiles

import android.app.PendingIntent
import android.content.Intent
import android.os.Build
import android.service.quicksettings.Tile
import android.service.quicksettings.TileService
import home.rowlet.app.MainActivity
import home.rowlet.app.widget.WidgetNetwork
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch

class AcTileService : TileService() {
    override fun onStartListening() {
        super.onStartListening()
        val tile = qsTile ?: return
        tile.label = "AC"
        tile.state = Tile.STATE_INACTIVE
        tile.updateTile()
        CoroutineScope(Dispatchers.IO).launch {
            val snap = WidgetNetwork.fetchSnapshot(applicationContext)
            tile.state = when {
                snap == null || !snap.ac.known -> Tile.STATE_UNAVAILABLE
                snap.ac.on -> Tile.STATE_ACTIVE
                else -> Tile.STATE_INACTIVE
            }
            tile.subtitle = when {
                snap == null -> "Offline"
                !snap.ac.known -> "Unknown"
                snap.ac.on -> "${snap.ac.temp}° ${snap.ac.mode}"
                else -> "Off"
            }
            tile.updateTile()
        }
    }

    override fun onClick() {
        super.onClick()
        val tile = qsTile ?: return
        val turnOff = tile.state == Tile.STATE_ACTIVE
        tile.subtitle = "Waiting…"
        tile.updateTile()
        CoroutineScope(Dispatchers.IO).launch {
            val ok = WidgetNetwork.sendOneShot(applicationContext, "ac", """{"on":${!turnOff}}""")
            tile.state = if (ok) (if (turnOff) Tile.STATE_INACTIVE else Tile.STATE_ACTIVE) else Tile.STATE_UNAVAILABLE
            tile.subtitle = if (ok) (if (turnOff) "Off" else "On") else "Failed"
            tile.updateTile()
        }
    }
}

class TalkTileService : TileService() {
    override fun onClick() {
        super.onClick()
        val i = Intent(this, MainActivity::class.java).apply {
            flags = Intent.FLAG_ACTIVITY_NEW_TASK or Intent.FLAG_ACTIVITY_CLEAR_TOP
            putExtra("action", "talk")
        }
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.UPSIDE_DOWN_CAKE) {
            val pi = PendingIntent.getActivity(this, 99, i, PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE)
            startActivityAndCollapse(pi)
        } else {
            @Suppress("DEPRECATION")
            startActivityAndCollapse(i)
        }
    }
}
