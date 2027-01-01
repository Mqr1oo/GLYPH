package expo.modules.glyphweb

import android.net.Uri
import expo.modules.kotlin.Promise
import expo.modules.kotlin.modules.Module
import expo.modules.kotlin.modules.ModuleDefinition
import expo.modules.kotlin.records.Field
import expo.modules.kotlin.records.Record

// One file of a map download (GlyphMaps.download): a big map comes in parts.
class MapPart : Record {
  @Field val url: String = ""
  @Field val bytes: Double = 0.0
}

class GlyphWebModule : Module() {
  companion object {
    // Downloads outlive a reload of the JS; their news goes to whichever
    // module the JS has now.
    @Volatile private var current: GlyphWebModule? = null

    internal fun emitMap(event: Map<String, Any?>) {
      current?.sendEvent("onMap", event)
    }

    internal fun emitFlash(event: Map<String, Any?>) {
      current?.sendEvent("onFlash", event)
    }
  }

  override fun definition() = ModuleDefinition {
    Name("GlyphWeb")
    Events("onMap", "onFlash")

    OnCreate {
      current = this@GlyphWebModule
      appContext.reactContext?.applicationContext?.let { GlyphMaps.init(it) }
    }

    OnDestroy {
      if (current === this@GlyphWebModule) current = null
    }

    // The server belongs to the process, not to this module: a reload of the
    // JS asks again and gets the same port, so the page keeps its origin.
    // packs: file:// URIs of the web app packs (App.tsx, from expo-asset);
    // empty serves the copy inside the APK.
    AsyncFunction("start") { packs: List<String> ->
      val context = requireNotNull(appContext.reactContext) { "The app is not ready yet" }
      GlyphMaps.init(context.applicationContext)
      GlyphWebServer.usePacks(packs.map { uri -> requireNotNull(Uri.parse(uri).path) { "Not a file: $uri" } })
      val port = GlyphWebServer.start(context.applicationContext.assets)
      mapOf("url" to "http://127.0.0.1:$port", "port" to port)
    }

    // Offline maps (GlyphMaps): the downloaded ones, and downloading,
    // stopping and removing one. Progress arrives as onMap events.
    Function("mapList") { GlyphMaps.list() }

    Function("mapDownload") { id: String, parts: List<MapPart>, sha256: String? ->
      GlyphMaps.download(id, parts.map { GlyphMaps.Part(it.url, it.bytes.toLong()) }, sha256) { emitMap(it) }
    }

    Function("mapCancel") { id: String -> GlyphMaps.cancel(id) }

    Function("mapDelete") { id: String -> GlyphMaps.delete(id) }

    // Firmware over a USB-C cable (GlyphFlash), from the copy in the web
    // packs. Progress arrives as onFlash events.
    Function("usbDevices") {
      val context = appContext.reactContext?.applicationContext ?: return@Function emptyList<Map<String, Any>>()
      GlyphFlash.devices(context)
    }

    AsyncFunction("usbFlash") { factoryReset: Boolean, promise: Promise ->
      val context = appContext.reactContext?.applicationContext
      if (context == null) { promise.reject("NOTREADY", "The app is not ready yet", null); return@AsyncFunction }
      val image = GlyphWebServer.file(context.assets, "flasher/firmware.bin")
      if (image == null) { promise.reject("NOFIRMWARE", "This app has no firmware inside it", null); return@AsyncFunction }
      GlyphFlash.flash(context, image, factoryReset, { emitFlash(it) }) { failure ->
        if (failure == null) promise.resolve(null) else promise.reject(failure.code, failure.message, failure)
      }
    }

    Function("usbCancel") { GlyphFlash.cancel() }
  }
}
