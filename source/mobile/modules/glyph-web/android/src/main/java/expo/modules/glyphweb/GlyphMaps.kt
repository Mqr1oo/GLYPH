package expo.modules.glyphweb

import android.content.Context
import android.content.res.AssetManager
import android.os.SystemClock
import java.io.Closeable
import java.io.File
import java.io.FileNotFoundException
import java.io.IOException
import java.io.InputStream
import java.io.RandomAccessFile
import java.net.HttpURLConnection
import java.net.URL
import java.nio.channels.FileChannel
import java.security.MessageDigest
import java.util.concurrent.ConcurrentHashMap
import kotlin.concurrent.thread

// Offline maps for the web app: PMTiles archives of OpenStreetMap vector
// tiles, which the page draws with protomaps-leaflet.
//
// - The whole world, to zoom 6, ships inside the APK (assets/map/world.pmtiles,
//   stored uncompressed by plugins/withGlyphWeb.js so it is read in place).
// - A country in detail is downloaded once, from the catalog the page reads,
//   into the app's own storage (files/maps/<id>.pmtiles).
//
// GlyphWebServer serves both under /map/<id>.pmtiles. The page reads an
// archive with range requests: only the tiles on screen, never the file.
internal object GlyphMaps {
  private const val WORLD_ASSET = "map/world.pmtiles"
  const val WORLD = "world"
  private val ID = Regex("[a-z0-9][a-z0-9_-]{0,63}")
  // Left free for the rest of the phone after a download.
  private const val RESERVE = 200L * 1024 * 1024
  private const val TRIES = 4
  private const val PROGRESS_EVERY_MS = 300L

  @Volatile private var dir: File? = null
  private val running = ConcurrentHashMap<String, Download>()

  fun init(context: Context) {
    if (dir == null) dir = File(context.filesDir, "maps").apply { mkdirs() }
  }

  /** An archive opened for reading: [length] bytes from [offset] of [channel]. */
  class Archive(val channel: FileChannel, val offset: Long, val length: Long, private val owner: Closeable) : Closeable {
    override fun close() = owner.close()
  }

  /** The world from the APK, a country from the downloads; null when there is none. */
  fun open(assets: AssetManager, id: String): Archive? {
    if (id == WORLD) {
      // Fails when the build has no world map, or packed it compressed.
      val afd = try { assets.openFd(WORLD_ASSET) } catch (e: IOException) { return null }
      val input = afd.createInputStream()
      return Archive(input.channel, afd.startOffset, afd.length, Closeable { input.close(); afd.close() })
    }
    if (!ID.matches(id)) return null
    val file = File(dir ?: return null, "$id.pmtiles")
    if (!file.isFile) return null
    val raf = RandomAccessFile(file, "r")
    return Archive(raf.channel, 0, raf.length(), raf)
  }

  /** Downloaded maps, and downloads that stopped part way (partial: true). */
  fun list(): List<Map<String, Any>> {
    val files = dir?.listFiles() ?: return emptyList()
    return files.filter { it.isFile }.mapNotNull { f ->
      when {
        f.name.endsWith(".pmtiles") ->
          mapOf("id" to f.name.removeSuffix(".pmtiles"), "bytes" to f.length().toDouble(), "partial" to false)
        f.name.endsWith(".pmtiles.part") ->
          mapOf("id" to f.name.removeSuffix(".pmtiles.part"), "bytes" to f.length().toDouble(), "partial" to true,
                "running" to running.containsKey(f.name.removeSuffix(".pmtiles.part")))
        else -> null
      }
    }
  }

  class Part(val url: String, val bytes: Long)

  /**
   * Downloads a map made of [parts] (one file split in pieces, joined in
   * order) to files/maps/<id>.pmtiles, carrying on from what an earlier,
   * interrupted download left. [emit] gets progress, then done, error or
   * cancelled.
   */
  fun download(id: String, parts: List<Part>, sha256: String?, emit: (Map<String, Any?>) -> Unit) {
    require(ID.matches(id) && id != WORLD) { "Not a map name: $id" }
    require(parts.isNotEmpty() && parts.all { it.bytes > 0 && (it.url.startsWith("https://") || it.url.startsWith("http://")) }) {
      "The map has no files to download"
    }
    val d = Download(id, parts, sha256?.lowercase(), emit)
    if (running.putIfAbsent(id, d) != null) return   // already on its way
    thread(name = "glyph-map-$id", isDaemon = true) { d.run() }
  }

  fun cancel(id: String) { running[id]?.cancelled = true }

  fun delete(id: String) {
    if (!ID.matches(id)) return
    cancel(id)
    val d = dir ?: return
    File(d, "$id.pmtiles").delete()
    File(d, "$id.pmtiles.part").delete()
  }

  private class Failure(val code: String, message: String) : IOException(message)

  private class Download(
    val id: String, val parts: List<Part>, val sha256: String?, val emit: (Map<String, Any?>) -> Unit,
  ) {
    @Volatile var cancelled = false
    private val total = parts.sumOf { it.bytes }
    private var have = 0L
    private var lastProgress = 0L

    fun run() {
      try {
        val d = requireNotNull(dir)
        val part = File(d, "$id.pmtiles.part")
        have = if (part.isFile) part.length() else 0L
        if (have > total) { part.delete(); have = 0 }
        if (total - have > d.usableSpace - RESERVE) {
          throw Failure("NOSPACE", "Not enough free space: the map needs ${mb(total - have)} MB more")
        }
        val digest = sha256?.let { MessageDigest.getInstance("SHA-256") }
        if (digest != null && have > 0) part.inputStream().use { feed(it, digest, have) }

        RandomAccessFile(part, "rw").use { out ->
          out.setLength(have)
          out.seek(have)
          var start = 0L
          for (p in parts) {
            val end = start + p.bytes
            if (have < end) fetch(p, have - start, out, digest)
            start = end
          }
        }
        if (have != total) throw Failure("SHORT", "The download ended early")
        if (digest != null) {
          val got = digest.digest().joinToString("") { "%02x".format(it) }
          if (got != sha256) {
            part.delete()   // never resume from bytes that do not add up
            throw Failure("CHECKSUM", "The downloaded map is damaged; download it again")
          }
        }
        val done = File(d, "$id.pmtiles")
        done.delete()
        if (!part.renameTo(done)) throw Failure("STORAGE", "Could not save the map")
        emit(mapOf("id" to id, "state" to "done", "bytes" to total.toDouble()))
      } catch (e: Failure) {
        emit(mapOf("id" to id, "state" to if (e.code == "CANCELLED") "cancelled" else "error",
                   "code" to e.code, "message" to e.message, "received" to have.toDouble(), "total" to total.toDouble()))
      } catch (e: Exception) {
        emit(mapOf("id" to id, "state" to "error", "code" to "STORAGE", "message" to (e.message ?: e.toString()),
                   "received" to have.toDouble(), "total" to total.toDouble()))
      } finally {
        running.remove(id)
      }
    }

    // One part from byte [from] on, retried from where it stopped when the
    // connection drops: on a phone that happens.
    private fun fetch(p: Part, from: Long, out: RandomAccessFile, digest: MessageDigest?) {
      var at = from
      var tries = 0
      while (at < p.bytes) {
        if (cancelled) throw Failure("CANCELLED", "Cancelled")
        try {
          at += stream(p, at, out, digest)
          tries = 0
        } catch (e: Failure) {
          throw e
        } catch (e: IOException) {
          if (++tries >= TRIES) throw Failure("NETWORK", "The connection dropped. Tap download to carry on.")
          SystemClock.sleep(2000L * tries)
        }
      }
    }

    private fun stream(p: Part, from: Long, out: RandomAccessFile, digest: MessageDigest?): Long {
      val conn = URL(p.url).openConnection() as HttpURLConnection
      try {
        conn.connectTimeout = 15_000
        conn.readTimeout = 30_000
        if (from > 0) conn.setRequestProperty("Range", "bytes=$from-")
        val code = conn.responseCode
        if (code != 200 && code != 206) throw Failure("HTTP", "The map server answered $code")
        val input = conn.inputStream
        // A server that ignored the range sends the part from its start.
        if (from > 0 && code == 200) skip(input, from)
        val buf = ByteArray(64 * 1024)
        var got = 0L
        while (true) {
          if (cancelled) throw Failure("CANCELLED", "Cancelled")
          val want = minOf(buf.size.toLong(), p.bytes - from - got).toInt()
          if (want <= 0) break
          val n = input.read(buf, 0, want)
          if (n < 0) break
          out.write(buf, 0, n)
          digest?.update(buf, 0, n)
          got += n
          have += n
          progress()
        }
        return got
      } finally {
        conn.disconnect()
      }
    }

    private fun progress() {
      val now = SystemClock.elapsedRealtime()
      if (now - lastProgress < PROGRESS_EVERY_MS) return
      lastProgress = now
      emit(mapOf("id" to id, "state" to "progress", "received" to have.toDouble(), "total" to total.toDouble()))
    }
  }

  private fun skip(input: InputStream, n: Long) {
    var left = n
    val buf = ByteArray(64 * 1024)
    while (left > 0) {
      val r = input.read(buf, 0, minOf(buf.size.toLong(), left).toInt())
      if (r < 0) throw IOException("Ended early")
      left -= r
    }
  }

  private fun feed(input: InputStream, digest: MessageDigest, n: Long) {
    var left = n
    val buf = ByteArray(256 * 1024)
    while (left > 0) {
      val r = input.read(buf, 0, minOf(buf.size.toLong(), left).toInt())
      if (r < 0) throw FileNotFoundException("The partial map shrank")
      digest.update(buf, 0, r)
      left -= r
    }
  }

  private fun mb(bytes: Long) = (bytes + 1048575) / 1048576
}
