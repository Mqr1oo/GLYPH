package com.mqr1oo.glyph.watch

import android.annotation.SuppressLint
import android.bluetooth.BluetoothDevice
import android.bluetooth.BluetoothGatt
import android.bluetooth.BluetoothGattCallback
import android.bluetooth.BluetoothGattCharacteristic
import android.bluetooth.BluetoothGattDescriptor
import android.bluetooth.BluetoothManager
import android.bluetooth.BluetoothProfile
import android.bluetooth.BluetoothStatusCodes
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.os.Handler
import android.os.Looper
import androidx.core.content.ContextCompat
import java.util.UUID

/**
 * The Bluetooth link to one GLYPH, on its watch characteristics (a service of
 * their own, next to the phone's: Arduino/ble_phone.ino). Pairs with the
 * 6-digit code GLYPH shows, keeps the link, and comes back by itself when
 * GLYPH wakes or walks back into range. Every callback is moved to the main
 * thread, so nothing here needs locking.
 *
 * It never needs the app closed and opened again: a link that hangs while it
 * is set up is started over, opening the app tries at once instead of
 * waiting, and a pairing GLYPH lost is dropped here too and made again.
 */
@SuppressLint("MissingPermission")   // LinkService starts only once the permissions are granted
class GlyphLink(
    private val context: Context,
    private val onLine: (String) -> Unit,
    private val onLink: (Link) -> Unit,
) {
    companion object {
        val SERVICE: UUID = UUID.fromString("6E400010-B5A3-F393-E0A9-E50E24DCCA9E")
        val RX: UUID = UUID.fromString("6E400011-B5A3-F393-E0A9-E50E24DCCA9E")
        val TX: UUID = UUID.fromString("6E400012-B5A3-F393-E0A9-E50E24DCCA9E")
        val CCCD: UUID = UUID.fromString("00002902-0000-1000-8000-00805f9b34fb")

        // Refusals that mean "pair first" (or "the pairing is gone").
        private val AUTH_ERRORS = setOf(5, 8, 15, 137)

        // From "connected" to "talking to GLYPH" takes a second or two; a
        // link still not there after this is stuck and is started over.
        private const val SETUP_TIMEOUT_MS = 20_000L
        // Long enough to read the code off GLYPH and type it.
        private const val PAIR_TIMEOUT_MS = 120_000L
    }

    private val adapter = context.getSystemService(BluetoothManager::class.java)?.adapter
    private val main = Handler(Looper.getMainLooper())
    private var device: BluetoothDevice? = null
    private var gatt: BluetoothGatt? = null
    private var rx: BluetoothGattCharacteristic? = null
    private val queue = ArrayDeque<ByteArray>()
    private var writing = false
    private var wanted = false
    private var pairing = false
    private var repairing = false        // our half of a pairing GLYPH lost is being removed
    private var repairs = 0              // since the last good link: one try, not a loop
    private var cacheRefreshed = false   // this link already asked for GLYPH's services afresh
    private var state = Link.OFF

    private val setupTimeout = Runnable {
        if (wanted && state == Link.CONNECTING) {
            // Linked by radio but GLYPH never answered: start over, patiently.
            closeGatt()
            open(autoConnect = true)
        }
    }

    private val pairTimeout = Runnable {
        val dev = device
        if (state == Link.PAIRING && dev != null && dev.bondState != BluetoothDevice.BOND_BONDING) {
            pairing = false
            set(Link.PAIR_FAILED)
        }
    }

    private val bondReceiver = object : BroadcastReceiver() {
        override fun onReceive(c: Context, intent: Intent) {
            val dev = intent.getParcelableExtra(BluetoothDevice.EXTRA_DEVICE, BluetoothDevice::class.java) ?: return
            if (dev.address != device?.address) return
            val bond = intent.getIntExtra(BluetoothDevice.EXTRA_BOND_STATE, BluetoothDevice.BOND_NONE)
            val before = intent.getIntExtra(BluetoothDevice.EXTRA_PREVIOUS_BOND_STATE, BluetoothDevice.BOND_NONE)
            when {
                bond == BluetoothDevice.BOND_NONE && repairing -> {
                    // Our old half is gone: pair afresh, GLYPH shows a new code.
                    repairing = false
                    main.postDelayed({ if (wanted) pair() }, 600)
                }
                bond == BluetoothDevice.BOND_BONDED && pairing -> {
                    pairing = false
                    main.removeCallbacks(pairTimeout)
                    // Paired: carry on where the refusal stopped us.
                    val g = gatt
                    if (g != null) {
                        set(Link.CONNECTING)
                        armSetupTimeout()
                        subscribe(g)
                    } else open(autoConnect = false)
                }
                bond == BluetoothDevice.BOND_NONE && before == BluetoothDevice.BOND_BONDING && pairing -> {
                    pairing = false
                    main.removeCallbacks(pairTimeout)
                    set(Link.PAIR_FAILED)
                }
            }
        }
    }

    init {
        ContextCompat.registerReceiver(
            context, bondReceiver, IntentFilter(BluetoothDevice.ACTION_BOND_STATE_CHANGED),
            ContextCompat.RECEIVER_NOT_EXPORTED,
        )
    }

    /** Link to GLYPH at [address]; [pairFirst] when it asks for a code (its advertisement says). */
    fun start(address: String, pairFirst: Boolean) {
        val dev = runCatching { adapter?.getRemoteDevice(address) }.getOrNull() ?: run {
            set(Link.OFF)   // no Bluetooth on this watch, or a bad address
            return
        }
        wanted = true
        device = dev
        if (pairFirst && dev.bondState == BluetoothDevice.BOND_NONE) pair() else open(autoConnect = false)
    }

    fun stop() {
        wanted = false
        pairing = false
        repairing = false
        main.removeCallbacksAndMessages(null)
        closeGatt()
        set(Link.OFF)
    }

    fun release() {
        stop()
        runCatching { context.unregisterReceiver(bondReceiver) }
    }

    /** Start over from nothing: what closing and opening the app used to do. */
    fun retry() {
        val dev = device ?: return
        main.removeCallbacksAndMessages(null)
        pairing = false
        repairing = false
        repairs = 0
        closeGatt()
        state = Link.OFF
        start(dev.address, dev.bondState == BluetoothDevice.BOND_NONE)
    }

    /**
     * The app was opened. GLYPH only waited for is tried now; a pairing
     * removed in the watch's settings meanwhile is made again.
     */
    fun kick() {
        val dev = device ?: return
        when (state) {
            Link.WAITING, Link.OFF -> if (wanted) open(autoConnect = false)
            Link.FORGOTTEN -> if (dev.bondState == BluetoothDevice.BOND_NONE) {
                wanted = true
                repairs = 0
                pair()
            }
            else -> Unit
        }
    }

    fun send(line: String): Boolean {
        if (state != Link.ONLINE) return false
        queue.addLast(line.toByteArray(Charsets.UTF_8))
        pump()
        return true
    }

    private fun set(s: Link) {
        if (s == state) return
        state = s
        if (s != Link.CONNECTING) main.removeCallbacks(setupTimeout)
        onLink(s)
    }

    // A link that is open stays open: the pairing runs over it, and the
    // subscription it refused carries on once it is done.
    private fun pair() {
        val dev = device ?: return
        pairing = true
        set(Link.PAIRING)
        main.removeCallbacks(pairTimeout)
        main.postDelayed(pairTimeout, PAIR_TIMEOUT_MS)
        if (dev.bondState == BluetoothDevice.BOND_BONDED) {
            pairing = false
            open(autoConnect = false)
        } else if (dev.bondState != BluetoothDevice.BOND_BONDING && !dev.createBond()) {
            pairing = false
            set(Link.PAIR_FAILED)
        }
    }

    // The first link is direct; after a loss the system waits for GLYPH and
    // links as soon as it advertises again (autoConnect), at almost no cost.
    private fun open(autoConnect: Boolean) {
        val dev = device ?: return
        closeGatt()
        if (!wanted) return
        set(if (autoConnect) Link.WAITING else Link.CONNECTING)
        cacheRefreshed = false
        gatt = dev.connectGatt(context, autoConnect, callback, BluetoothDevice.TRANSPORT_LE)
        if (!autoConnect) armSetupTimeout()
    }

    private fun armSetupTimeout() {
        main.removeCallbacks(setupTimeout)
        main.postDelayed(setupTimeout, SETUP_TIMEOUT_MS)
    }

    private fun closeGatt() {
        gatt?.let { g ->
            runCatching { g.disconnect() }
            runCatching { g.close() }
        }
        gatt = null
        rx = null
        queue.clear()
        writing = false
    }

    private fun subscribe(g: BluetoothGatt) {
        val svc = g.getService(SERVICE)
        if (svc == null && !cacheRefreshed) {
            // Android keeps a paired device's list of services, and GLYPH
            // updated over Wi-Fi does not tell it the list changed: the old
            // list, without the watch's service, came back. Read it afresh once.
            cacheRefreshed = true
            if (refreshCache(g)) {
                main.postDelayed({ if (g == gatt) g.discoverServices() }, 600)
                return
            }
        }
        if (svc == null) {
            // A GLYPH whose firmware predates the watch: it has only the phone's service.
            wanted = false
            closeGatt()
            set(Link.OUTDATED)
            return
        }
        val tx = svc.getCharacteristic(TX)
        rx = svc.getCharacteristic(RX)
        val cccd = tx?.getDescriptor(CCCD)
        if (tx == null || rx == null || cccd == null) { g.disconnect(); return }
        g.setCharacteristicNotification(tx, true)
        g.writeDescriptor(cccd, BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE)
    }

    // BluetoothGatt.refresh() is not public, but every Android since 4.3 has it.
    private fun refreshCache(g: BluetoothGatt): Boolean = runCatching {
        g.javaClass.getMethod("refresh").invoke(g) as? Boolean ?: false
    }.getOrDefault(false)

    // BluetoothDevice.removeBond() is not public either; where the watch
    // refuses it, the user removes GLYPH in the Bluetooth settings instead.
    private fun unpair(dev: BluetoothDevice): Boolean = runCatching {
        dev.javaClass.getMethod("removeBond").invoke(dev) as? Boolean ?: false
    }.getOrDefault(false)

    /** GLYPH no longer knows this watch's pairing: drop ours too and pair again. */
    private fun lostPairing(dev: BluetoothDevice) {
        closeGatt()
        if (repairs < 1 && unpair(dev)) {
            repairs++
            repairing = true
            pairing = false
            set(Link.PAIRING)
            main.removeCallbacks(pairTimeout)
            main.postDelayed(pairTimeout, PAIR_TIMEOUT_MS)
        } else {
            wanted = false
            set(Link.FORGOTTEN)
        }
    }

    private fun online(g: BluetoothGatt) {
        repairs = 0
        g.requestConnectionPriority(BluetoothGatt.CONNECTION_PRIORITY_LOW_POWER)
        set(Link.ONLINE)
    }

    private fun pump() {
        if (writing) return
        val g = gatt ?: return
        val c = rx ?: return
        val next = queue.removeFirstOrNull() ?: return
        val rc = g.writeCharacteristic(c, next, BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT)
        if (rc == BluetoothStatusCodes.SUCCESS) {
            writing = true
        } else {
            queue.addFirst(next)
            main.postDelayed({ pump() }, 150)
        }
    }

    private val callback = object : BluetoothGattCallback() {
        override fun onConnectionStateChange(g: BluetoothGatt, status: Int, newState: Int) {
            main.post {
                if (g != gatt) return@post
                when (newState) {
                    BluetoothProfile.STATE_CONNECTED -> {
                        set(Link.CONNECTING)
                        armSetupTimeout()
                        // Room for a whole line in one notification.
                        if (!g.requestMtu(247)) g.discoverServices()
                    }
                    BluetoothProfile.STATE_DISCONNECTED -> {
                        if (!wanted || state == Link.OUTDATED || state == Link.FORGOTTEN || pairing || repairing) {
                            closeGatt()
                            return@post
                        }
                        // Back as soon as GLYPH is: a few seconds for a quick
                        // drop, then the patient system wait.
                        closeGatt()
                        set(Link.WAITING)
                        main.postDelayed({ if (wanted && gatt == null && state == Link.WAITING) open(autoConnect = true) }, 1500)
                    }
                }
            }
        }

        override fun onMtuChanged(g: BluetoothGatt, mtu: Int, status: Int) {
            main.post { if (g == gatt) g.discoverServices() }
        }

        override fun onServicesDiscovered(g: BluetoothGatt, status: Int) {
            main.post {
                if (g != gatt) return@post
                if (status != BluetoothGatt.GATT_SUCCESS) { g.disconnect(); return@post }
                subscribe(g)
            }
        }

        override fun onDescriptorWrite(g: BluetoothGatt, d: BluetoothGattDescriptor, status: Int) {
            main.post {
                if (g != gatt) return@post
                val dev = device
                when {
                    status == BluetoothGatt.GATT_SUCCESS -> online(g)
                    status in AUTH_ERRORS && dev != null ->
                        // We have a pairing, GLYPH does not: it was told to forget.
                        if (dev.bondState == BluetoothDevice.BOND_BONDED) lostPairing(dev) else pair()
                    else -> g.disconnect()
                }
            }
        }

        override fun onCharacteristicWrite(g: BluetoothGatt, c: BluetoothGattCharacteristic, status: Int) {
            main.post {
                if (g != gatt) return@post
                writing = false
                pump()
            }
        }

        override fun onCharacteristicChanged(g: BluetoothGatt, c: BluetoothGattCharacteristic, value: ByteArray) {
            val line = String(value, Charsets.UTF_8)
            main.post { if (g == gatt) onLine(line) }
        }
    }
}
