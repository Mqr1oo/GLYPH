package expo.modules.glyphlive

import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.content.Context
import android.content.Intent
import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.Paint
import android.graphics.Path
import android.graphics.RectF
import android.net.Uri
import android.os.Build
import androidx.core.app.NotificationCompat
import androidx.core.graphics.drawable.IconCompat
import java.util.Locale
import kotlin.math.cos
import kotlin.math.max
import kotlin.math.roundToInt

// The ongoing notification, built from a LiveState. Like a ride app's: what
// is under way in the title, the numbers that change underneath, the track
// walked so far as the picture, and on Android 16 a Live Update with a chip
// in the status bar (distance left, or walked) and a progress bar along the
// route.
internal object LiveNotification {
  const val ID = 4207
  private const val CHANNEL = "live"
  private const val ACCENT = 0xFF0A84FF.toInt()
  private const val GREEN = 0xFF30D158.toInt()

  const val ACTION_STOP_REC = "expo.modules.glyphlive.STOP_REC"
  const val ACTION_STOP_SOS = "expo.modules.glyphlive.STOP_SOS"
  const val ACTION_DISCONNECT = "expo.modules.glyphlive.DISCONNECT"

  fun ensureChannel(ctx: Context) {
    if (Build.VERSION.SDK_INT < 26) return
    val nm = ctx.getSystemService(NotificationManager::class.java) ?: return
    if (nm.getNotificationChannel(CHANNEL) != null) return
    // Default importance, so it shows in the shade and can be promoted, but
    // silent: it changes every few seconds.
    val ch = NotificationChannel(CHANNEL, "Trip and link", NotificationManager.IMPORTANCE_DEFAULT).apply {
      description = "Recording, route progress and the link to GLYPH while the app is in the background"
      setSound(null, null)
      enableVibration(false)
      setShowBadge(false)
    }
    nm.createNotificationChannel(ch)
  }

  fun build(ctx: Context, s: LiveState): Notification {
    ensureChannel(ctx)
    val icon = smallIcon(ctx)
    val reconnecting = s.link == "reconnecting"
    val route = s.route

    val title: String
    var chip: String? = null
    when {
      s.sos -> { title = "SOS is on"; chip = "SOS" }
      route != null -> { title = "${route.name}: ${distance(route.leftM)} left"; chip = distance(route.leftM) }
      s.rec -> { title = "Recording · ${distance(s.distM ?: 0.0)}"; chip = distance(s.distM ?: 0.0) }
      reconnecting -> title = "Reconnecting to ${s.device ?: "GLYPH"}…"
      else -> title = "Connected to ${s.device ?: "GLYPH"}"
    }

    val parts = ArrayList<String>(5)
    if (reconnecting && s.ongoing) parts += "link lost, reconnecting"
    if (route != null && route.offM >= 30) parts += "${distance(route.offM)} off route"
    if (route != null && s.rec) parts += "walked ${distance(s.distM ?: 0.0)}"
    s.speedKmh?.takeIf { (s.rec || route != null) && it >= 0.5 }?.let {
      parts += String.format(Locale.US, "%.1f km/h", it)
    }
    if (!s.fix) parts += "no GPS fix" else s.sats?.let { parts += "$it satellites" }
    s.battery?.let { parts += if (s.charging) "$it% charging" else "$it%" }
    val text = parts.joinToString(" · ").replaceFirstChar { it.uppercase() }

    val b = NotificationCompat.Builder(ctx, CHANNEL)
      .setSmallIcon(icon)
      .setContentTitle(title)
      .setContentText(text)
      .setSubText(s.device)
      .setColor(ACCENT)
      .setOngoing(true)
      .setOnlyAlertOnce(true)
      .setSilent(true)
      .setLocalOnly(true)
      .setVisibility(NotificationCompat.VISIBILITY_PUBLIC)
      .setForegroundServiceBehavior(NotificationCompat.FOREGROUND_SERVICE_IMMEDIATE)
      .setCategory(
        when {
          route != null -> NotificationCompat.CATEGORY_NAVIGATION
          s.rec -> NotificationCompat.CATEGORY_WORKOUT
          else -> NotificationCompat.CATEGORY_STATUS
        },
      )
      .setContentIntent(openIntent(ctx, if (s.rec || route != null) "tab-map" else "tab-status"))

    // The recording's clock runs by itself, with no update needed each second.
    val started = s.recStartedAt
    if (s.rec && started != null && started > 0) {
      b.setWhen(started).setShowWhen(true).setUsesChronometer(true)
    } else {
      b.setShowWhen(false)
    }

    trackPicture(s)?.let { b.setLargeIcon(it) }

    if (route != null) {
      // Along the route: walked so far against its whole length.
      val total = route.totalM.roundToInt().coerceAtLeast(1)
      val done = (route.totalM - route.leftM).roundToInt().coerceIn(0, total)
      b.setStyle(
        NotificationCompat.ProgressStyle()
          .setStyledByProgress(true)
          .setProgressSegments(listOf(NotificationCompat.ProgressStyle.Segment(total).setColor(ACCENT)))
          .setProgressTrackerIcon(IconCompat.createWithResource(ctx, icon))
          .setProgress(done),
      )
    } else {
      // The last message heard, under the numbers, while it is fresh.
      val msg = s.lastMsg?.takeIf { System.currentTimeMillis() - it.at < 10 * 60_000 }
      if (msg != null) {
        b.setStyle(NotificationCompat.BigTextStyle().bigText("$text\n${msg.from}: ${msg.text}"))
      }
    }

    if (s.ongoing) {
      b.setRequestPromotedOngoing(true)
      chip?.let { b.setShortCriticalText(it) }
    }

    if (s.rec) b.addAction(0, "Stop recording", serviceIntent(ctx, ACTION_STOP_REC, 1))
    if (s.sos) b.addAction(0, "Stop SOS", serviceIntent(ctx, ACTION_STOP_SOS, 2))
    b.addAction(0, "Disconnect", serviceIntent(ctx, ACTION_DISCONNECT, 3))
    return b.build()
  }

  fun distance(m: Double): String = when {
    m < 1000 -> "${(m / 10).roundToInt() * 10} m"
    m < 100_000 -> String.format(Locale.US, "%.1f km", m / 1000)
    else -> "${(m / 1000).roundToInt()} km"
  }

  private fun smallIcon(ctx: Context): Int {
    // expo-notifications writes the app's notification icon under this name.
    val id = ctx.resources.getIdentifier("notification_icon", "drawable", ctx.packageName)
    return if (id != 0) id else ctx.applicationInfo.icon
  }

  // A tap opens the app on the map (or the status tab): a glyph:// link, so
  // the page learns which tab, without a trampoline through a service.
  private fun openIntent(ctx: Context, tab: String): PendingIntent {
    val view = Intent(Intent.ACTION_VIEW, Uri.parse("glyph://open?tab=$tab"))
      .setPackage(ctx.packageName)
      .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK or Intent.FLAG_ACTIVITY_SINGLE_TOP)
    val intent = if (view.resolveActivity(ctx.packageManager) != null) view
    else ctx.packageManager.getLaunchIntentForPackage(ctx.packageName) ?: view
    return PendingIntent.getActivity(
      ctx, 0, intent, PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_UPDATE_CURRENT,
    )
  }

  private fun serviceIntent(ctx: Context, action: String, code: Int): PendingIntent =
    PendingIntent.getService(
      ctx, code, Intent(ctx, GlyphLiveService::class.java).setAction(action),
      PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_UPDATE_CURRENT,
    )

  // The track walked so far, drawn small: a dark rounded square, the line in
  // the app's blue, a green dot where it began and a white one where GLYPH is.
  private fun trackPicture(s: LiveState): Bitmap? {
    val pts = ArrayList<DoubleArray>(s.track.size + 1)
    pts.addAll(s.track)
    s.pos?.let { p -> if (pts.isEmpty() || !same(pts.last(), p)) pts += p }
    if (pts.size < 2) return null

    val size = 192
    val pad = 30f
    // Longitude shrinks with latitude; without this a walk due east would
    // look stretched.
    val k = cos(Math.toRadians(pts.sumOf { it[0] } / pts.size))
    var minX = Double.MAX_VALUE; var maxX = -Double.MAX_VALUE
    var minY = Double.MAX_VALUE; var maxY = -Double.MAX_VALUE
    for (p in pts) {
      val x = p[1] * k; val y = -p[0]
      if (x < minX) minX = x; if (x > maxX) maxX = x
      if (y < minY) minY = y; if (y > maxY) maxY = y
    }
    val span = max(max(maxX - minX, maxY - minY), 1e-5)   // ~1 m: a standstill stays a dot
    val scale = (size - 2 * pad) / span
    val ox = pad + ((size - 2 * pad) - (maxX - minX) * scale) / 2
    val oy = pad + ((size - 2 * pad) - (maxY - minY) * scale) / 2
    fun px(p: DoubleArray) = (ox + (p[1] * k - minX) * scale).toFloat()
    fun py(p: DoubleArray) = (oy + (-p[0] - minY) * scale).toFloat()

    val bmp = Bitmap.createBitmap(size, size, Bitmap.Config.ARGB_8888)
    val c = Canvas(bmp)
    val paint = Paint(Paint.ANTI_ALIAS_FLAG)
    paint.color = 0xFF1C1C1E.toInt()
    c.drawRoundRect(RectF(0f, 0f, size.toFloat(), size.toFloat()), 40f, 40f, paint)

    val path = Path()
    pts.forEachIndexed { i, p -> if (i == 0) path.moveTo(px(p), py(p)) else path.lineTo(px(p), py(p)) }
    paint.style = Paint.Style.STROKE
    paint.strokeWidth = 9f
    paint.strokeCap = Paint.Cap.ROUND
    paint.strokeJoin = Paint.Join.ROUND
    paint.color = ACCENT
    c.drawPath(path, paint)

    paint.style = Paint.Style.FILL
    paint.color = GREEN
    c.drawCircle(px(pts.first()), py(pts.first()), 9f, paint)
    paint.color = ACCENT
    c.drawCircle(px(pts.last()), py(pts.last()), 14f, paint)
    paint.color = 0xFFFFFFFF.toInt()
    c.drawCircle(px(pts.last()), py(pts.last()), 8f, paint)
    return bmp
  }

  private fun same(a: DoubleArray, b: DoubleArray) = a[0] == b[0] && a[1] == b[1]
}
