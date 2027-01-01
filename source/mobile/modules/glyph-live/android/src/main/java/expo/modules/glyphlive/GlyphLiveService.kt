package expo.modules.glyphlive

import android.Manifest
import android.app.Service
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.content.pm.ServiceInfo
import android.os.Build
import android.os.IBinder
import android.util.Log
import androidx.core.app.NotificationManagerCompat
import androidx.core.app.ServiceCompat
import androidx.core.content.ContextCompat

// A foreground service of type connectedDevice: while GLYPH is linked, it
// keeps the app's process (and with it the Bluetooth link and the JS that
// reads it) from being frozen in the background, and its notification is the
// live one LiveNotification draws.
class GlyphLiveService : Service() {
  companion object {
    private const val TAG = "GlyphLive"

    @Volatile private var state = LiveState()
    @Volatile private var foreground = false

    /** Shows [s] in the notification, starting the service the first time. */
    @Synchronized
    internal fun update(ctx: Context, s: LiveState) {
      state = s
      if (s.link == "off") return stop(ctx)
      if (foreground) return post(ctx, s)
      // startForeground() would throw without it on Android 14+, and a
      // service started for the foreground that never gets there crashes
      // the app, so it is checked before anything starts.
      if (!mayRunForeground(ctx)) return post(ctx, s)
      try {
        ContextCompat.startForegroundService(ctx, Intent(ctx, GlyphLiveService::class.java))
      } catch (e: Exception) {
        // Android 12+ refuses to start one from the background (a link that
        // came back while the app was away): a plain notification instead.
        Log.w(TAG, "Foreground service not allowed now", e)
        post(ctx, s)
      }
    }

    @Synchronized
    internal fun stop(ctx: Context) {
      state = LiveState()
      ctx.stopService(Intent(ctx, GlyphLiveService::class.java))
      NotificationManagerCompat.from(ctx).cancel(LiveNotification.ID)
    }

    private fun post(ctx: Context, s: LiveState) {
      try {
        NotificationManagerCompat.from(ctx).notify(LiveNotification.ID, LiveNotification.build(ctx, s))
      } catch (e: SecurityException) {
        // Notifications are off for the app: nothing to show.
      }
    }

    private fun mayRunForeground(ctx: Context): Boolean =
      Build.VERSION.SDK_INT < 31 ||
        ContextCompat.checkSelfPermission(ctx, Manifest.permission.BLUETOOTH_CONNECT) ==
        PackageManager.PERMISSION_GRANTED
  }

  override fun onBind(intent: Intent?): IBinder? = null

  override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
    when (intent?.action) {
      LiveNotification.ACTION_STOP_REC -> GlyphLiveModule.emitAction("stop-rec")
      LiveNotification.ACTION_STOP_SOS -> GlyphLiveModule.emitAction("stop-sos")
      LiveNotification.ACTION_DISCONNECT -> GlyphLiveModule.emitAction("disconnect")
      else -> {
        goForeground()
        return START_NOT_STICKY
      }
    }
    // A button on the plain notification (the service was not running):
    // the action is passed on, and nothing needs to stay.
    if (!foreground) stopSelf(startId)
    return START_NOT_STICKY
  }

  private fun goForeground() {
    val s = state
    if (s.link == "off") { stopSelf(); return }
    val type = if (Build.VERSION.SDK_INT >= 29) ServiceInfo.FOREGROUND_SERVICE_TYPE_CONNECTED_DEVICE else 0
    try {
      ServiceCompat.startForeground(this, LiveNotification.ID, LiveNotification.build(this, s), type)
      foreground = true
    } catch (e: Exception) {
      Log.w(TAG, "startForeground failed", e)
      foreground = false
      post(this, s)
      stopSelf()
    }
  }

  override fun onDestroy() {
    foreground = false
    super.onDestroy()
  }

  // Swiping the app away from recents ends the link with it.
  override fun onTaskRemoved(rootIntent: Intent?) {
    stop(this)
    super.onTaskRemoved(rootIntent)
  }
}
