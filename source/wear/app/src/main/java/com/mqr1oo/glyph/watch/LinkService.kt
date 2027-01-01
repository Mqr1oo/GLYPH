package com.mqr1oo.glyph.watch

import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.content.Intent
import android.content.pm.ServiceInfo
import android.os.VibrationEffect
import android.os.VibratorManager
import androidx.core.app.NotificationCompat
import androidx.core.app.NotificationManagerCompat
import androidx.lifecycle.LifecycleService
import androidx.lifecycle.lifecycleScope
import androidx.wear.ongoing.OngoingActivity
import androidx.wear.ongoing.Status
import kotlinx.coroutines.flow.collectLatest
import kotlinx.coroutines.flow.distinctUntilChanged
import kotlinx.coroutines.flow.map
import kotlinx.coroutines.launch

/**
 * Keeps the link to GLYPH while the app is not on screen: messages and a
 * teammate's SOS still reach the wrist. An ongoing activity on the watch face
 * says it is running and opens the app.
 */
class LinkService : LifecycleService() {
    private var link: GlyphLink? = null
    private var ongoing: OngoingActivity? = null
    private var notifiedMessages = 0

    override fun onCreate() {
        super.onCreate()
        val nm = getSystemService(NotificationManager::class.java)
        nm.createNotificationChannel(
            NotificationChannel(CH_LINK, "Link to GLYPH", NotificationManager.IMPORTANCE_LOW).apply {
                setShowBadge(false)
            },
        )
        nm.createNotificationChannel(
            NotificationChannel(CH_MESSAGES, "Team messages", NotificationManager.IMPORTANCE_HIGH).apply {
                enableVibration(true)
                vibrationPattern = PATTERN_MESSAGE
            },
        )
        nm.createNotificationChannel(
            NotificationChannel(CH_SOS, "Teammate SOS", NotificationManager.IMPORTANCE_HIGH).apply {
                enableVibration(true)
                vibrationPattern = PATTERN_SOS
                setBypassDnd(true)
            },
        )

        val builder = linkNotification("Linking to GLYPH…")
        val activity = OngoingActivity.Builder(applicationContext, ID_LINK, builder)
            .setStaticIcon(R.drawable.ic_notify)
            .setTouchIntent(openApp(null))
            .setStatus(Status.Builder().addTemplate("GLYPH").build())
            .build()
        activity.apply(applicationContext)
        ongoing = activity
        startForeground(ID_LINK, builder.build(), ServiceInfo.FOREGROUND_SERVICE_TYPE_CONNECTED_DEVICE)

        val l = GlyphLink(applicationContext, Glyph::onLine, Glyph::onLink)
        link = l
        Glyph.link = l
        Glyph.savedAddress(this)?.let { l.start(it, Glyph.pairFirst(this)) } ?: stopSelf()

        lifecycleScope.launch {
            Glyph.state.map(::statusLine).distinctUntilChanged().collectLatest { text ->
                NotificationManagerCompat.from(this@LinkService).let { nmc ->
                    if (nmc.areNotificationsEnabled()) {
                        runCatching { nmc.notify(ID_LINK, linkNotification(text).build()) }
                    }
                }
                ongoing?.update(applicationContext, Status.Builder().addTemplate(text).build())
            }
        }
        lifecycleScope.launch {
            Glyph.events.collect { event ->
                when (event) {
                    is GlyphEvent.Incoming -> onIncoming(event.message)
                    else -> Unit
                }
            }
        }
    }

    // Every start after the first is the app being opened: GLYPH only
    // waited for is tried now (GlyphLink.kick).
    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        link?.kick()
        return super.onStartCommand(intent, flags, startId)
    }

    override fun onDestroy() {
        if (Glyph.link === link) Glyph.link = null
        link?.release()
        link = null
        Glyph.onLink(Link.OFF)
        super.onDestroy()
    }

    // ------------------------------------------------------------ alerts

    private fun onIncoming(m: Message) {
        val sos = m.kind == Kind.SOS
        if (sos) buzz(PATTERN_SOS)
        if (Glyph.visible) {
            if (!sos) buzz(PATTERN_MESSAGE)
            return
        }
        val nmc = NotificationManagerCompat.from(this)
        if (!nmc.areNotificationsEnabled()) return
        val title = if (sos) "${m.sender.ifBlank { "A teammate" }} needs help" else m.sender.ifBlank { "GLYPH" }
        val text = if (sos) m.body.ifBlank { "SOS" } else m.body
        val n = NotificationCompat.Builder(this, if (sos) CH_SOS else CH_MESSAGES)
            .setSmallIcon(R.drawable.ic_notify)
            .setContentTitle(title)
            .setContentText(text)
            .setStyle(NotificationCompat.BigTextStyle().bigText(text))
            .setCategory(if (sos) NotificationCompat.CATEGORY_ALARM else NotificationCompat.CATEGORY_MESSAGE)
            .setPriority(NotificationCompat.PRIORITY_HIGH)
            .setContentIntent(openApp(if (sos) "sos-alert" else "messages"))
            .setAutoCancel(true)
            .build()
        notifiedMessages++
        runCatching { nmc.notify(if (sos) ID_SOS else ID_MESSAGE_BASE + notifiedMessages % 20, n) }
    }

    private fun buzz(pattern: LongArray) {
        val vm = getSystemService(VibratorManager::class.java) ?: return
        vm.defaultVibrator.vibrate(VibrationEffect.createWaveform(pattern, -1))
    }

    // ------------------------------------------------------------ the ongoing notification

    private fun statusLine(s: GlyphState): String = when (s.link) {
        Link.ONLINE -> when {
            s.sos != 0 -> "SOS is on"
            s.mates.isEmpty() -> "Linked · no teammates heard yet"
            else -> s.nearest?.let { "${s.mates.size} teammates · ${it.name} ${formatDistance(it.distM)}" }
                ?: "${s.mates.size} teammates"
        }
        Link.PAIRING -> "Type the code shown on GLYPH"
        Link.CONNECTING -> "Linking to GLYPH…"
        Link.WAITING -> "Waiting for GLYPH"
        Link.OUTDATED -> "Update GLYPH for the watch"
        Link.FORGOTTEN -> "GLYPH forgot this watch"
        Link.PAIR_FAILED -> "Pairing failed"
        Link.OFF -> "Not linked"
    }

    private fun linkNotification(text: String): NotificationCompat.Builder =
        NotificationCompat.Builder(this, CH_LINK)
            .setSmallIcon(R.drawable.ic_notify)
            .setContentTitle("GLYPH")
            .setContentText(text)
            .setCategory(NotificationCompat.CATEGORY_STATUS)
            .setOngoing(true)
            .setSilent(true)
            .setForegroundServiceBehavior(NotificationCompat.FOREGROUND_SERVICE_IMMEDIATE)
            .setContentIntent(openApp(null))
            .setVisibility(Notification.VISIBILITY_PUBLIC)

    private fun openApp(screen: String?): PendingIntent {
        val intent = Intent(this, MainActivity::class.java)
            .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK or Intent.FLAG_ACTIVITY_SINGLE_TOP)
        if (screen != null) intent.putExtra(MainActivity.EXTRA_SCREEN, screen)
        return PendingIntent.getActivity(
            this, screen?.hashCode() ?: 0, intent,
            PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE,
        )
    }

    companion object {
        private const val CH_LINK = "link"
        private const val CH_MESSAGES = "messages"
        private const val CH_SOS = "sos"
        private const val ID_LINK = 1
        private const val ID_SOS = 2
        private const val ID_MESSAGE_BASE = 100
        val PATTERN_MESSAGE = longArrayOf(0, 120, 90, 120)
        val PATTERN_SOS = longArrayOf(0, 600, 200, 600, 200, 600, 400, 1000)
    }
}
