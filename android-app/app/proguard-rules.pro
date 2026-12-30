# Keep OkHttp + Tink compile-only annotations
-dontwarn okhttp3.**
-dontwarn okio.**
-dontwarn javax.annotation.**
-dontwarn org.codehaus.mojo.animal_sniffer.**
-dontwarn com.google.errorprone.annotations.**
-dontwarn com.google.crypto.tink.**

# Keep JNI native Rowlet face entry points intact in release R8 builds
-keep class home.rowlet.app.ui.face.RowletFaceNative {
    public static <methods>;
    native <methods>;
    <methods>;
}

# Keep AppWidget receivers, boot receiver, and JSON/Keystore helpers
-keep class home.rowlet.app.widget.** { *; }
-keep class home.rowlet.app.tiles.** { *; }
-keep class home.rowlet.app.data.KeystoreVault { *; }
-keep class home.rowlet.app.data.Crypto { *; }
-keep class home.rowlet.app.data.SecureStore { *; }
