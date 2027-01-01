package com.mqr1oo.glyph.watch

import android.annotation.SuppressLint
import android.bluetooth.BluetoothManager
import android.bluetooth.le.ScanCallback
import android.bluetooth.le.ScanFilter
import android.bluetooth.le.ScanResult
import android.bluetooth.le.ScanSettings
import android.content.Context

/** A GLYPH nearby, from its advertisement. */
data class Found(val address: String, val rssi: Int, val pairing: Boolean, val paired: Boolean)

/**
 * Looks for GLYPHs: they advertise Espressif's company id with "GL" and two
 * flags (Arduino/ble_phone.ino, updateAdvertising): bit 0 pairing is on,
 * bit 1 a phone or watch is already paired.
 */
@SuppressLint("MissingPermission")
class Scanner(context: Context) {
    private val scanner = context.getSystemService(BluetoothManager::class.java).adapter?.bluetoothLeScanner
    private var callback: ScanCallback? = null

    val available: Boolean get() = scanner != null

    fun start(onFound: (Found) -> Unit) {
        stop()
        val s = scanner ?: return
        val cb = object : ScanCallback() {
            override fun onScanResult(callbackType: Int, result: ScanResult) {
                val data = result.scanRecord?.getManufacturerSpecificData(ESPRESSIF) ?: return
                if (data.size < 2 || data[0] != 'G'.code.toByte() || data[1] != 'L'.code.toByte()) return
                val flags = if (data.size > 2) data[2].toInt() else 1
                onFound(Found(result.device.address, result.rssi, flags and 1 != 0, flags and 2 != 0))
            }
        }
        val filter = ScanFilter.Builder()
            .setManufacturerData(ESPRESSIF, byteArrayOf('G'.code.toByte(), 'L'.code.toByte()), byteArrayOf(-1, -1))
            .build()
        val settings = ScanSettings.Builder().setScanMode(ScanSettings.SCAN_MODE_LOW_LATENCY).build()
        s.startScan(listOf(filter), settings, cb)
        callback = cb
    }

    fun stop() {
        callback?.let { cb -> runCatching { scanner?.stopScan(cb) } }
        callback = null
    }

    private companion object {
        const val ESPRESSIF = 0x02E5
    }
}
