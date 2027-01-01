package expo.modules.glyphweb

import android.app.PendingIntent
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.hardware.usb.UsbConstants
import android.hardware.usb.UsbDevice
import android.hardware.usb.UsbDeviceConnection
import android.hardware.usb.UsbEndpoint
import android.hardware.usb.UsbInterface
import android.hardware.usb.UsbManager
import android.os.Build
import android.os.SystemClock
import androidx.core.content.ContextCompat
import java.io.ByteArrayOutputStream
import java.io.Closeable
import java.io.IOException
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.security.MessageDigest
import java.util.concurrent.CountDownLatch
import java.util.concurrent.TimeUnit
import java.util.zip.Deflater
import kotlin.concurrent.thread

// Installs GLYPH's firmware from the phone, over a USB-C cable: no computer
// and no internet. The firmware is the one inside the app (the web packs
// carry flasher/firmware.bin), so the app and the device it installs always
// come from the same release.
//
// GLYPH is an ESP32-S3 with "USB CDC on boot": its USB-C port is the chip's
// own USB serial/JTAG controller, a CDC-ACM device that Android's USB host
// API drives directly, and that can put the chip into its ROM bootloader by
// itself (the DTR/RTS sequence esptool uses). Everything here speaks the ROM
// bootloader's serial protocol, as esptool does without its RAM stub:
// SLIP-framed commands, compressed (deflate) writes, an MD5 check of every
// region written, then a reset into the new firmware.
//
// An update keeps the device's settings and Bluetooth pairing: the regions
// written are the bootloader and partition table, the OTA data and the first
// app slot, never the NVS partition. A factory reset writes the whole image.
internal object GlyphFlash {
  private const val ESPRESSIF_VID = 0x303A
  private const val ACTION_PERMISSION = "expo.modules.glyphweb.USB_PERMISSION"

  @Volatile private var job: Job? = null

  fun devices(context: Context): List<Map<String, Any>> {
    val usb = context.getSystemService(UsbManager::class.java) ?: return emptyList()
    return usb.deviceList.values.filter { it.vendorId == ESPRESSIF_VID }.map {
      mapOf("name" to (it.productName ?: "ESP32-S3"), "vendorId" to it.vendorId, "productId" to it.productId)
    }
  }

  fun cancel() { job?.cancelled = true }

  /**
   * Flashes [image] (the merged image from flasher/firmware.bin) to the first
   * ESP32 on USB. [emit] gets the stages and the progress; [done] is called
   * once, with null or the reason it failed.
   */
  fun flash(context: Context, image: ByteArray, factoryReset: Boolean,
            emit: (Map<String, Any?>) -> Unit, done: (Failure?) -> Unit) {
    if (job != null) { done(Failure("BUSY", "An install is already running")); return }
    val j = Job(context.applicationContext, image, factoryReset, emit)
    job = j
    thread(name = "glyph-flash", isDaemon = true) {
      val result = try { j.run(); null } catch (e: Failure) { e } catch (e: Exception) {
        Failure("USB", e.message ?: e.toString())
      } finally { job = null }
      done(result)
    }
  }

  class Failure(val code: String, message: String) : IOException(message)

  private class Region(val offset: Int, val data: ByteArray)

  private class Job(val context: Context, val image: ByteArray, val factoryReset: Boolean,
                    val emit: (Map<String, Any?>) -> Unit) {
    @Volatile var cancelled = false

    fun stage(name: String, extra: Map<String, Any?> = emptyMap()) {
      emit(mapOf("stage" to name) + extra)
    }

    fun run() {
      val regions = plan(image, factoryReset)
      val usb = context.getSystemService(UsbManager::class.java) ?: throw Failure("NOUSB", "This phone has no USB host")
      val device = usb.deviceList.values.firstOrNull { it.vendorId == ESPRESSIF_VID }
        ?: throw Failure("NODEVICE", "No GLYPH on the cable")
      stage("permission")
      if (!usb.hasPermission(device) && !askPermission(usb, device)) {
        throw Failure("DENIED", "Android was not allowed to use the USB device")
      }
      UsbCdc(usb, device).use { port ->
        val rom = RomLoader(port) { cancelled }
        stage("connect")
        rom.enterBootloader()
        rom.checkChip()
        rom.disableWatchdogs()
        rom.attachFlash()
        val total = regions.sumOf { it.data.size.toLong() }
        var before = 0L
        for (r in regions) {
          rom.write(r.offset, r.data) { written ->
            stage("write", mapOf("written" to (before + written).toDouble(), "total" to total.toDouble()))
          }
          before += r.data.size
        }
        stage("verify")
        for (r in regions) rom.verify(r.offset, r.data)
        stage("restart")
        rom.hardReset()
      }
      stage("done")
    }

    // Android asks the user once per device; "always" makes it stick.
    private fun askPermission(usb: UsbManager, device: UsbDevice): Boolean {
      val latch = CountDownLatch(1)
      var granted = false
      val receiver = object : BroadcastReceiver() {
        override fun onReceive(c: Context, i: Intent) {
          granted = i.getBooleanExtra(UsbManager.EXTRA_PERMISSION_GRANTED, false)
          latch.countDown()
        }
      }
      ContextCompat.registerReceiver(context, receiver, IntentFilter(ACTION_PERMISSION), ContextCompat.RECEIVER_NOT_EXPORTED)
      try {
        // Android 14 wants it explicit and mutable (the system adds the result).
        val intent = Intent(ACTION_PERMISSION).setPackage(context.packageName)
        val flags = if (Build.VERSION.SDK_INT >= 31) PendingIntent.FLAG_MUTABLE else 0
        usb.requestPermission(device, PendingIntent.getBroadcast(context, 0, intent, flags))
        latch.await(120, TimeUnit.SECONDS)
      } finally {
        context.unregisterReceiver(receiver)
      }
      return granted
    }
  }

  // What to write: everything but the NVS partition (settings, Bluetooth
  // pairing), or the whole image for a factory reset. Trailing erased bytes
  // (0xFF) are not sent; the flash erase covers them.
  private fun plan(image: ByteArray, factoryReset: Boolean): List<Region> {
    if (image.size < 0x10000 || image[0] != 0xE9.toByte()) throw Failure("IMAGE", "The firmware in the app is not a full image")
    if (factoryReset) return listOf(Region(0, trimmed(image, 0, image.size)))
    val table = partitions(image)
    val nvs = table.firstOrNull { it.type == 1 && it.subtype == 2 } ?: throw Failure("IMAGE", "The image has no NVS partition")
    val ota = table.firstOrNull { it.type == 1 && it.subtype == 0 }
    val app = table.firstOrNull { it.type == 0 && it.subtype == 0x10 }
      ?: table.firstOrNull { it.type == 0 } ?: throw Failure("IMAGE", "The image has no app partition")
    val out = mutableListOf(Region(0, image.copyOfRange(0, nvs.offset)))   // bootloader and partition table
    if (ota != null) out += Region(ota.offset, image.copyOfRange(ota.offset, ota.offset + ota.size))
    out += Region(app.offset, trimmed(image, app.offset, minOf(image.size, app.offset + app.size)))
    return out
  }

  private class Partition(val type: Int, val subtype: Int, val offset: Int, val size: Int)

  private fun partitions(image: ByteArray): List<Partition> {
    val out = mutableListOf<Partition>()
    val b = ByteBuffer.wrap(image).order(ByteOrder.LITTLE_ENDIAN)
    var at = 0x8000
    while (at + 32 <= 0x9000 && at + 32 <= image.size) {
      if (image[at] != 0xAA.toByte() || image[at + 1] != 0x50.toByte()) break
      out += Partition(image[at + 2].toInt() and 0xFF, image[at + 3].toInt() and 0xFF, b.getInt(at + 4), b.getInt(at + 8))
      at += 32
    }
    if (out.isEmpty()) throw Failure("IMAGE", "The image has no partition table")
    return out
  }

  private fun trimmed(image: ByteArray, from: Int, to: Int): ByteArray {
    var end = to
    while (end > from && image[end - 1] == 0xFF.toByte()) end--
    end = minOf(to, (end + 0xFFF) and 0xFFF.inv())   // whole 4 KB sectors
    return image.copyOfRange(from, maxOf(end, from + 0x1000))
  }

  // ---------------------------------------------------------------- USB CDC-ACM

  private class UsbCdc(usb: UsbManager, device: UsbDevice) : Closeable {
    private val conn: UsbDeviceConnection
    private val control: UsbInterface
    private val data: UsbInterface
    private val epIn: UsbEndpoint
    private val epOut: UsbEndpoint

    init {
      var ctl: UsbInterface? = null
      var dat: UsbInterface? = null
      for (i in 0 until device.interfaceCount) {
        val itf = device.getInterface(i)
        if (itf.interfaceClass == UsbConstants.USB_CLASS_COMM && ctl == null) ctl = itf
        if (itf.interfaceClass == UsbConstants.USB_CLASS_CDC_DATA && dat == null) dat = itf
      }
      control = ctl ?: throw Failure("USB", "The device has no serial port")
      data = dat ?: throw Failure("USB", "The device has no serial data channel")
      conn = usb.openDevice(device) ?: throw Failure("USB", "Android could not open the USB device")
      if (!conn.claimInterface(control, true) || !conn.claimInterface(data, true)) {
        conn.close()
        throw Failure("USB", "The USB device is in use")
      }
      var i: UsbEndpoint? = null
      var o: UsbEndpoint? = null
      for (k in 0 until data.endpointCount) {
        val ep = data.getEndpoint(k)
        if (ep.type != UsbConstants.USB_ENDPOINT_XFER_BULK) continue
        if (ep.direction == UsbConstants.USB_DIR_IN) i = ep else o = ep
      }
      epIn = i ?: throw Failure("USB", "No input endpoint")
      epOut = o ?: throw Failure("USB", "No output endpoint")
      // 115200 8N1; the USB serial controller ignores the speed, a bridge would not.
      val coding = ByteBuffer.allocate(7).order(ByteOrder.LITTLE_ENDIAN).putInt(115200).put(0).put(0).put(8).array()
      conn.controlTransfer(0x21, 0x20, 0, control.id, coding, coding.size, 1000)
    }

    /** DTR and RTS together, as one SET_CONTROL_LINE_STATE. */
    fun lines(dtr: Boolean, rts: Boolean) {
      val value = (if (dtr) 1 else 0) or (if (rts) 2 else 0)
      if (conn.controlTransfer(0x21, 0x22, value, control.id, null, 0, 1000) < 0) throw IOException("USB control failed")
    }

    fun write(bytes: ByteArray) {
      var at = 0
      while (at < bytes.size) {
        val n = minOf(16384, bytes.size - at)
        val chunk = if (at == 0 && n == bytes.size) bytes else bytes.copyOfRange(at, at + n)
        val sent = conn.bulkTransfer(epOut, chunk, n, 3000)
        if (sent <= 0) throw IOException("The USB cable stopped taking data")
        at += sent
      }
    }

    /** Some bytes, or none after [timeoutMs]. */
    fun read(timeoutMs: Int): ByteArray {
      val buf = ByteArray(maxOf(epIn.maxPacketSize, 64) * 8)
      val n = conn.bulkTransfer(epIn, buf, buf.size, timeoutMs)
      return if (n > 0) buf.copyOf(n) else ByteArray(0)
    }

    override fun close() {
      try { conn.releaseInterface(data); conn.releaseInterface(control) } catch (e: Exception) {}
      conn.close()
    }
  }

  // ---------------------------------------------------------------- ROM bootloader

  private class RomLoader(val port: UsbCdc, val cancelled: () -> Boolean) {
    private val pending = ByteArrayOutputStream()

    companion object {
      const val SYNC = 0x08
      const val WRITE_REG = 0x09
      const val READ_REG = 0x0A
      const val SPI_SET_PARAMS = 0x0B
      const val SPI_ATTACH = 0x0D
      const val FLASH_DEFL_BEGIN = 0x10
      const val FLASH_DEFL_DATA = 0x11
      const val SPI_FLASH_MD5 = 0x13
      const val BLOCK = 0x400               // what the ROM takes per data command
      const val CHIP_MAGIC_REG = 0x40001000
      const val ESP32S3_MAGIC = 0x9
      const val FLASH_SIZE = 4 * 1024 * 1024

      // The RTC watchdogs and the download-boot flag (esptool, targets/esp32s3.py).
      const val RTC_CNTL_WDTCONFIG0_REG = 0x60008098
      const val RTC_CNTL_WDTWPROTECT_REG = 0x600080B0
      const val RTC_CNTL_WDT_WKEY = 0x50D83AA1
      const val RTC_CNTL_SWD_CONF_REG = 0x600080B4
      const val RTC_CNTL_SWD_WPROTECT_REG = 0x600080B8
      const val RTC_CNTL_SWD_WKEY = 0x8F1D312A.toInt()
      const val RTC_CNTL_SWD_AUTO_FEED_EN = 1 shl 31
      const val RTC_CNTL_OPTION1_REG = 0x6000812C
      const val FORCE_DOWNLOAD_BOOT = 0x1
    }

    class Reply(val value: Int, val data: ByteArray)

    // The USB serial controller's own way into the bootloader (esptool's
    // USBJTAGSerialReset); the chip restarts, the USB link stays.
    fun enterBootloader() {
      for (attempt in 0 until 4) {
        port.lines(dtr = false, rts = false); SystemClock.sleep(100)
        port.lines(dtr = true, rts = false); SystemClock.sleep(100)
        port.lines(dtr = true, rts = true)
        port.lines(dtr = false, rts = true); SystemClock.sleep(100)
        port.lines(dtr = false, rts = false)
        SystemClock.sleep(150)
        drain()
        if (sync()) return
      }
      throw Failure("NOSYNC", "GLYPH did not start its bootloader. Unplug it, hold BOOT while plugging it back in, then try again.")
    }

    private fun sync(): Boolean {
      val data = byteArrayOf(0x07, 0x07, 0x12, 0x20) + ByteArray(32) { 0x55 }
      for (i in 0 until 7) {
        if (cancelled()) throw Failure("CANCELLED", "Stopped")
        send(SYNC, data, 0)
        try {
          receive(SYNC, 120)
          // The ROM answers a sync several times over: take them all.
          SystemClock.sleep(50)
          drain()
          return true
        } catch (e: IOException) {
          // not yet
        }
      }
      return false
    }

    fun checkChip() {
      val magic = command(READ_REG, le(CHIP_MAGIC_REG), timeoutMs = 1000).value
      if (magic != ESP32S3_MAGIC) throw Failure("CHIP", "This is not GLYPH's chip (an ESP32-S3)")
    }

    // Over the chip's own USB the RTC watchdog and the super watchdog keep
    // running in the bootloader: left alone they restart GLYPH a few seconds
    // into the install, half written. esptool turns them off the same way.
    fun disableWatchdogs() {
      writeReg(RTC_CNTL_WDTWPROTECT_REG, RTC_CNTL_WDT_WKEY)
      writeReg(RTC_CNTL_WDTCONFIG0_REG, 0)
      writeReg(RTC_CNTL_WDTWPROTECT_REG, 0)
      writeReg(RTC_CNTL_SWD_WPROTECT_REG, RTC_CNTL_SWD_WKEY)
      val swd = command(READ_REG, le(RTC_CNTL_SWD_CONF_REG), timeoutMs = 1000).value
      writeReg(RTC_CNTL_SWD_CONF_REG, swd or RTC_CNTL_SWD_AUTO_FEED_EN)
      writeReg(RTC_CNTL_SWD_WPROTECT_REG, 0)
    }

    private fun writeReg(addr: Int, value: Int, mask: Int = -1) {
      command(WRITE_REG, le(addr, value, mask, 0), timeoutMs = 1000)
    }

    fun attachFlash() {
      command(SPI_ATTACH, ByteArray(8), timeoutMs = 3000)
      command(SPI_SET_PARAMS, le(0, FLASH_SIZE, 64 * 1024, 4 * 1024, 256, 0xFFFF), timeoutMs = 3000)
    }

    fun write(offset: Int, data: ByteArray, progress: (Long) -> Unit) {
      val packed = deflate(data)
      val blocks = (packed.size + BLOCK - 1) / BLOCK
      val eraseSize = (data.size + BLOCK - 1) / BLOCK * BLOCK
      // The ROM erases the whole region first: about 30 s per MB at worst.
      val eraseMs = maxOf(10_000, (eraseSize.toLong() * 40_000 / FLASH_SIZE * 4).toInt())
      command(FLASH_DEFL_BEGIN, le(eraseSize, blocks, BLOCK, offset, 0), timeoutMs = eraseMs)
      for (seq in 0 until blocks) {
        if (cancelled()) throw Failure("CANCELLED", "Stopped. GLYPH may not start until it is installed again.")
        val block = packed.copyOfRange(seq * BLOCK, minOf(packed.size, (seq + 1) * BLOCK))
        command(FLASH_DEFL_DATA, le(block.size, seq, 0, 0) + block, checksum(block), timeoutMs = 15_000)
        progress(data.size.toLong() * (seq + 1) / blocks)
      }
    }

    fun verify(offset: Int, data: ByteArray) {
      val reply = command(SPI_FLASH_MD5, le(offset, data.size, 0, 0), timeoutMs = maxOf(8000, data.size / 1024 * 10))
      val got = String(reply.data, 0, minOf(32, reply.data.size), Charsets.US_ASCII).lowercase()
      val want = MessageDigest.getInstance("MD5").digest(data).joinToString("") { "%02x".format(it) }
      if (got != want) throw Failure("VERIFY", "What GLYPH wrote does not match the firmware. Install again.")
    }

    // Out of the bootloader into the new firmware. The USB reset into the
    // bootloader leaves a "download mode" flag set that survives a reset:
    // cleared first, or GLYPH starts its bootloader again instead of the
    // firmware (arduino-esp32 issue 6762, esptool does the same).
    fun hardReset() {
      try { writeReg(RTC_CNTL_OPTION1_REG, 0, FORCE_DOWNLOAD_BOOT) } catch (e: IOException) { /* reset anyway */ }
      port.lines(dtr = false, rts = true); SystemClock.sleep(200)
      port.lines(dtr = false, rts = false); SystemClock.sleep(200)
    }

    // --- framing ---

    private fun command(op: Int, data: ByteArray, checksum: Int = 0, timeoutMs: Int): Reply {
      send(op, data, checksum)
      return receive(op, timeoutMs)
    }

    private fun send(op: Int, data: ByteArray, checksum: Int) {
      val head = ByteBuffer.allocate(8).order(ByteOrder.LITTLE_ENDIAN)
        .put(0).put(op.toByte()).putShort(data.size.toShort()).putInt(checksum).array()
      port.write(slip(head + data))
    }

    private fun receive(op: Int, timeoutMs: Int): Reply {
      val deadline = SystemClock.elapsedRealtime() + timeoutMs
      while (true) {
        val frame = frame(deadline) ?: throw IOException("No answer from GLYPH")
        if (frame.size < 8 || frame[0] != 1.toByte() || (frame[1].toInt() and 0xFF) != op) continue   // a stale answer
        val b = ByteBuffer.wrap(frame).order(ByteOrder.LITTLE_ENDIAN)
        val size = b.getShort(2).toInt() and 0xFFFF
        val value = b.getInt(4)
        val body = frame.copyOfRange(8, minOf(frame.size, 8 + size))
        // The ROM ends every answer with four status bytes: 0 is success.
        if (body.size >= 4 && body[body.size - 4] != 0.toByte()) {
          val err = body[body.size - 3].toInt() and 0xFF
          throw Failure("ROM", "GLYPH's bootloader refused a step (error 0x%02x)".format(err))
        }
        return Reply(value, if (body.size >= 4) body.copyOf(body.size - 4) else body)
      }
    }

    // One SLIP frame (between two 0xC0), unescaped, or null at the deadline.
    private fun frame(deadline: Long): ByteArray? {
      while (true) {
        val bytes = pending.toByteArray()
        val start = bytes.indexOf(0xC0.toByte())
        if (start >= 0) {
          val end = (start + 1 until bytes.size).firstOrNull { bytes[it] == 0xC0.toByte() }
          if (end != null) {
            pending.reset()
            pending.write(bytes, end + 1, bytes.size - end - 1)
            if (end == start + 1) continue   // two 0xC0 in a row: an empty frame
            return unslip(bytes.copyOfRange(start + 1, end))
          }
        }
        val left = deadline - SystemClock.elapsedRealtime()
        if (left <= 0) return null
        if (cancelled()) throw Failure("CANCELLED", "Stopped")
        pending.write(port.read(minOf(left, 200L).toInt()))
      }
    }

    private fun drain() {
      pending.reset()
      while (port.read(30).isNotEmpty()) { /* old bytes: dropped */ }
    }

    private fun slip(raw: ByteArray): ByteArray {
      val out = ByteArrayOutputStream(raw.size + 16)
      out.write(0xC0)
      for (b in raw) when (b) {
        0xC0.toByte() -> { out.write(0xDB); out.write(0xDC) }
        0xDB.toByte() -> { out.write(0xDB); out.write(0xDD) }
        else -> out.write(b.toInt())
      }
      out.write(0xC0)
      return out.toByteArray()
    }

    private fun unslip(raw: ByteArray): ByteArray {
      val out = ByteArrayOutputStream(raw.size)
      var i = 0
      while (i < raw.size) {
        val b = raw[i]
        if (b == 0xDB.toByte() && i + 1 < raw.size) {
          out.write(if (raw[i + 1] == 0xDC.toByte()) 0xC0 else 0xDB)
          i += 2
        } else {
          out.write(b.toInt())
          i++
        }
      }
      return out.toByteArray()
    }

    private fun checksum(data: ByteArray): Int {
      var c = 0xEF
      for (b in data) c = c xor (b.toInt() and 0xFF)
      return c
    }

    private fun le(vararg words: Int): ByteArray {
      val b = ByteBuffer.allocate(words.size * 4).order(ByteOrder.LITTLE_ENDIAN)
      for (w in words) b.putInt(w)
      return b.array()
    }

    private fun deflate(data: ByteArray): ByteArray {
      val d = Deflater(Deflater.BEST_COMPRESSION)   // zlib format, as the ROM expects
      d.setInput(data)
      d.finish()
      val out = ByteArrayOutputStream(data.size / 2)
      val buf = ByteArray(64 * 1024)
      while (!d.finished()) out.write(buf, 0, d.deflate(buf))
      d.end()
      return out.toByteArray()
    }
  }
}
