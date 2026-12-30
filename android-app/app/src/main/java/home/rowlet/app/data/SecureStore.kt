package home.rowlet.app.data

import android.content.Context
import android.content.SharedPreferences
import androidx.security.crypto.EncryptedSharedPreferences
import androidx.security.crypto.MasterKey

class SecureStore(context: Context) {
    private val prefs: SharedPreferences = run {
        val masterKey = MasterKey.Builder(context)
            .setKeyScheme(MasterKey.KeyScheme.AES256_GCM)
            .build()
        EncryptedSharedPreferences.create(
            context,
            "rowlet_secure_prefs",
            masterKey,
            EncryptedSharedPreferences.PrefKeyEncryptionScheme.AES256_SIV,
            EncryptedSharedPreferences.PrefValueEncryptionScheme.AES256_GCM,
        )
    }

    var lanHost: String
        get() = prefs.getString("lan_host", "rowlet.local:8080") ?: "rowlet.local:8080"
        set(value) = prefs.edit().putString("lan_host", value.trim()).apply()

    var cachedLanIp: String
        get() = prefs.getString("cached_lan_ip", "") ?: ""
        set(value) = prefs.edit().putString("cached_lan_ip", value.trim()).apply()

    var pairPort: Int
        get() = prefs.getInt("pair_port", 18088)
        set(value) = prefs.edit().putInt("pair_port", value).apply()

    var bridgeHost: String
        get() = prefs.getString("bridge_host", "") ?: ""
        set(value) = prefs.edit().putString("bridge_host", value.trim()).apply()

    var firebaseApiKey: String
        get() = prefs.getString("fb_api_key", "") ?: ""
        set(value) = prefs.edit().putString("fb_api_key", value.trim()).apply()

    var firebaseDbUrl: String
        get() = prefs.getString("fb_db_url", "") ?: ""
        set(value) = prefs.edit().putString("fb_db_url", value.trim().trimEnd('/')).apply()

    var deviceId: String
        get() = prefs.getString("device_id", "main") ?: "main"
        set(value) = prefs.edit().putString("device_id", value.trim()).apply()

    var hmacKey: String
        get() {
            val wrapped = prefs.getString("hmac_key_ks", "") ?: ""
            if (wrapped.isNotBlank()) return KeystoreVault.decrypt(wrapped) ?: ""
            return prefs.getString("hmac_key", "") ?: ""
        }
        set(value) {
            val v = value.trim()
            val ed = prefs.edit().remove("hmac_key")
            if (v.isEmpty()) ed.remove("hmac_key_ks") else ed.putString("hmac_key_ks", KeystoreVault.encrypt(v))
            ed.apply()
        }

    var phoneUid: String
        get() = prefs.getString("phone_uid", "") ?: ""
        set(value) = prefs.edit().putString("phone_uid", value.trim()).apply()

    var refreshToken: String
        get() = prefs.getString("fb_refresh_token", "") ?: ""
        set(value) = prefs.edit().putString("fb_refresh_token", value.trim()).apply()

    var darkTheme: Boolean
        get() = prefs.getBoolean("dark_theme", true)
        set(value) = prefs.edit().putBoolean("dark_theme", value).apply()

    var speakWhenHome: Boolean
        get() = prefs.getBoolean("speak_home", true)
        set(value) = prefs.edit().putBoolean("speak_home", value).apply()

    fun getCapability(name: String, default: Boolean): Boolean = prefs.getBoolean("cap_$name", default)
    fun setCapability(name: String, enabled: Boolean) = prefs.edit().putBoolean("cap_$name", enabled).apply()

    val isPaired: Boolean
        get() = hmacKey.length == 64 && firebaseDbUrl.startsWith("https://") && firebaseApiKey.isNotBlank()

    fun savePairing(
        deviceId: String,
        hmacKey: String,
        databaseURL: String,
        apiKey: String,
    ) {
        this.hmacKey = hmacKey
        prefs.edit()
            .putString("device_id", deviceId)
            .putString("fb_db_url", databaseURL.trimEnd('/'))
            .putString("fb_api_key", apiKey)
            .apply()
    }

    fun clearPairing() {
        prefs.edit()
            .remove("hmac_key")
            .remove("hmac_key_ks")
            .remove("fb_db_url")
            .remove("fb_api_key")
            .apply()
    }
}
