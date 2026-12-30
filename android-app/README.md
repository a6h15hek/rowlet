# The phone app

**The guide, with pictures:** [what it does and how to build it](../docs/10-phone-app.md)

| Folder | What is in it |
|---|---|
| `app/` | the app: Kotlin, Jetpack Compose, and the face program in C++ (`app/src/main/cpp/rowlet_face`) |
| `firebase/` | the rules of the database, and a test that tries to break them |
| `bridge/` | a stand-in for Rowlet on a computer, and the tests for signatures, copies and cut lines |
| `fake/` | a pretend Rowlet with made-up values |

```bash
gradle :app:testDebugUnitTest :app:assembleDebug        # JDK 21, Android platform 35, NDK 27.2, CMake 3.22
adb install app/build/outputs/apk/debug/app-debug.apk

PORT=18080 node fake/server.mjs                         # a pretend Rowlet
node bridge/test-crypto.mjs                             # signatures
```

The tests that go over the internet need your own Firebase project: put its web settings (`apiKey`, `databaseURL`) into `secret/firebase.json`. The folder `secret/` is never part of the repository. There you can also put `keystore.properties`, if you want to sign your own release.
