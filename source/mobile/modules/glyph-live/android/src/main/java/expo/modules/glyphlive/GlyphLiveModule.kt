package expo.modules.glyphlive

import android.app.NotificationManager
import android.bluetooth.BluetoothDevice
import android.bluetooth.BluetoothManager
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.os.Build
import android.provider.Settings
import androidx.core.content.ContextCompat
import androidx.core.content.IntentCompat
import expo.modules.kotlin.modules.Module
import expo.modules.kotlin.modules.ModuleDefinition

// The ongoing notification (GlyphLiveService) and the Bluetooth bond with
// GLYPH, for App.tsx. Pairing goes through createBond() so that Android asks
// for the code GLYPH shows in a dialog over the app, not in a notification.
class GlyphLiveModule : Module() {
  companion object {
    @Volatile private var current: GlyphLiveModule? = null

    /** A button on the notification, passed to JS (stop-rec, stop-sos, disconnect). */
    internal fun emitAction(action: String) {
      current?.sendEvent("onAction", mapOf("action" to action))
    }

    private fun bondName(state: Int?) = when (state) {
      BluetoothDevice.BOND_BONDED -> "bonded"
      BluetoothDevice.BOND_BONDING -> "bonding"
      BluetoothDevice.BOND_NONE -> "none"
      else -> "unknown"
    }
  }

  private var bondReceiver: BroadcastReceiver? = null

  private val context: Context
    get() = requireNotNull(appContext.reactContext?.applicationContext) { "The app is not ready yet" }

  private fun device(address: String): BluetoothDevice? = try {
    context.getSystemService(BluetoothManager::class.java)?.adapter?.getRemoteDevice(address.uppercase())
  } catch (e: IllegalArgumentException) {
    null   // not a Bluetooth address
  }

  override fun definition() = ModuleDefinition {
    Name("GlyphLive")
    Events("onAction", "onBond")

    OnCreate {
      current = this@GlyphLiveModule
      val ctx = appContext.reactContext?.applicationContext ?: return@OnCreate
      val receiver = object : BroadcastReceiver() {
        override fun onReceive(c: Context, i: Intent) {
          val dev = IntentCompat.getParcelableExtra(i, BluetoothDevice.EXTRA_DEVICE, BluetoothDevice::class.java)
            ?: return
          sendEvent(
            "onBond",
            mapOf(
              "address" to dev.address,
              "state" to bondName(i.getIntExtra(BluetoothDevice.EXTRA_BOND_STATE, BluetoothDevice.ERROR)),
              "prev" to bondName(i.getIntExtra(BluetoothDevice.EXTRA_PREVIOUS_BOND_STATE, BluetoothDevice.ERROR)),
            ),
          )
        }
      }
      // Sent by the Bluetooth process, not by the system itself, so a
      // not-exported receiver may never hear it. It is a protected broadcast:
      // no other app can send it, so exporting the receiver is safe.
      ContextCompat.registerReceiver(
        ctx, receiver, IntentFilter(BluetoothDevice.ACTION_BOND_STATE_CHANGED),
        ContextCompat.RECEIVER_EXPORTED,
      )
      bondReceiver = receiver
    }

    OnDestroy {
      bondReceiver?.let { r -> try { appContext.reactContext?.applicationContext?.unregisterReceiver(r) } catch (e: Exception) {} }
      bondReceiver = null
      if (current === this@GlyphLiveModule) current = null
    }

    // Fire and forget, at most about once a second (App.tsx paces it).
    Function("update") { state: Map<String, Any?> ->
      GlyphLiveService.update(context, LiveState.from(state))
    }

    Function("stop") {
      GlyphLiveService.stop(context)
    }

    Function("bondState") { address: String ->
      try {
        bondName(device(address)?.bondState)
      } catch (e: SecurityException) {
        "unknown"   // no Nearby devices permission
      }
    }

    // True when Android started pairing (it then asks for the code).
    Function("createBond") { address: String ->
      try {
        device(address)?.createBond() ?: false
      } catch (e: SecurityException) {
        false
      }
    }

    Function("openBluetoothSettings") {
      val i = Intent(Settings.ACTION_BLUETOOTH_SETTINGS).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
      appContext.currentActivity?.startActivity(i) ?: context.startActivity(i)
    }

    // Android 16: whether the user lets the app show Live Updates; null before.
    Function("promotionAllowed") {
      if (Build.VERSION.SDK_INT >= 36) {
        context.getSystemService(NotificationManager::class.java)?.canPostPromotedNotifications()
      } else {
        null
      }
    }
  }
}
