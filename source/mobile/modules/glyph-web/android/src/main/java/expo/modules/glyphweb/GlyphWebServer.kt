package expo.modules.glyphweb

import android.content.res.AssetManager
import android.util.Log
import java.io.BufferedInputStream
import java.io.BufferedOutputStream
import java.io.ByteArrayOutputStream
import java.io.FileNotFoundException
import java.io.IOException
import java.io.InputStream
import java.io.OutputStream
import java.net.InetAddress
import java.net.InetSocketAddress
import java.net.ServerSocket
import java.net.Socket
import java.nio.ByteBuffer
import java.nio.charset.CharacterCodingException
import java.nio.charset.CodingErrorAction
import java.util.Locale
import java.util.concurrent.ExecutorService
import java.util.concurrent.Executors
import java.util.concurrent.RejectedExecutionException
import kotlin.concurrent.thread

// The GLYPH web app (dashboard/ and privacy.html), served to the app's own
// WebView. The files come from the packs App.tsx hands over (made by
// scripts/pack-web.js, shipped as assets, so EAS Update can replace them);
// without packs, from the copy plugins/withGlyphWeb.js puts in the APK
// under assets/www.
//
// It has to be http, not file:// or a custom scheme: the service worker,
// fetch() of the page's own files and the secure-context APIs need a real
// origin, and 127.0.0.1 counts as a secure one. That origin also has to be the
// same on every launch, because localStorage, IndexedDB and the saved map
// tiles all belong to it, so the port is fixed and only moves on when another
// app already holds it. Bound to the loopback address, no other device can
// reach it.
//
// /map/<id>.pmtiles are the offline maps (GlyphMaps), read in ranges.
internal object GlyphWebServer {
  const val FIRST_PORT = 47631
  private const val PORT_TRIES = 16
  private const val ROOT = "www"
  // Chromium opens up to six connections to one host, and may open one more
  // ahead of time that sits idle until it has a request to send.
  private const val WORKERS = 8
  private const val MAX_HEAD = 16 * 1024
  private const val READ_TIMEOUT_MS = 10_000
  private const val TAG = "GlyphWeb"

  private var server: ServerSocket? = null
  private var workers: ExecutorService? = null

  // One file inside a pack.
  private class Entry(val pack: ByteArray, val offset: Int, val length: Int)

  // Path -> file, from the packs; null serves the APK copy. Swapped whole,
  // so a request sees either the old packs or the new ones.
  @Volatile private var packed: Map<String, Entry>? = null

  /**
   * Serves from these packs from now on (empty: the APK copy). A pack that
   * cannot be read is reported and the previous source stays.
   */
  @Synchronized
  fun usePacks(paths: List<String>) {
    if (paths.isEmpty()) { packed = null; return }
    val map = HashMap<String, Entry>(64)
    for (path in paths) {
      val bytes = java.io.File(path).readBytes()
      if (bytes.size < 12 || String(bytes, 0, 8, Charsets.US_ASCII) != "GLYPHPK1") {
        throw IOException("$path is not a GLYPH web pack")
      }
      val indexLen = ByteBuffer.wrap(bytes, 8, 4).int
      val dataStart = 12 + indexLen
      if (indexLen <= 0 || dataStart > bytes.size) throw IOException("$path is cut short")
      val files = org.json.JSONObject(String(bytes, 12, indexLen, Charsets.UTF_8)).getJSONObject("files")
      for (name in files.keys()) {
        val at = files.getJSONArray(name)
        val off = dataStart + at.getInt(0)
        val len = at.getInt(1)
        if (off < dataStart || len < 0 || off + len > bytes.size) throw IOException("$path: $name is outside the pack")
        map[name] = Entry(bytes, off, len)
      }
    }
    packed = map
  }

  /** Starts the server once and returns its port; later calls return the same port. */
  @Synchronized
  fun start(assets: AssetManager): Int {
    server?.let { if (!it.isClosed) return it.localPort }
    val pool = workers ?: Executors.newFixedThreadPool(WORKERS) { r ->
      Thread(r, "glyph-web").apply { isDaemon = true }
    }.also { workers = it }
    val loopback = InetAddress.getByAddress(byteArrayOf(127, 0, 0, 1))
    var failure: IOException? = null
    for (port in FIRST_PORT until FIRST_PORT + PORT_TRIES) {
      val socket = ServerSocket()
      try {
        // A relaunch finds its own last connections still in TIME_WAIT on
        // this port. Without this the bind fails, the port moves on and the
        // page opens without anything it saved.
        socket.reuseAddress = true
        socket.bind(InetSocketAddress(loopback, port), 32)
      } catch (e: IOException) {
        socket.close()
        failure = e
        continue
      }
      if (port != FIRST_PORT) Log.w(TAG, "Port $FIRST_PORT is taken, serving on $port")
      server = socket
      thread(name = "glyph-web-accept", isDaemon = true) { accept(socket, pool, assets) }
      return port
    }
    throw IOException("No free port from $FIRST_PORT to ${FIRST_PORT + PORT_TRIES - 1}", failure)
  }

  private fun accept(socket: ServerSocket, pool: ExecutorService, assets: AssetManager) {
    while (!socket.isClosed) {
      val client = try {
        socket.accept()
      } catch (e: IOException) {
        // Out of file descriptors or similar: back off instead of spinning.
        Thread.sleep(100)
        continue
      }
      try {
        pool.execute { serve(client, assets) }
      } catch (e: RejectedExecutionException) {
        client.close()
      }
    }
  }

  // One request per connection (Connection: close). Over loopback a new
  // connection costs next to nothing, and no idle keep-alive connection can
  // hold one of the few workers.
  private fun serve(client: Socket, assets: AssetManager) {
    try {
      client.use {
        it.soTimeout = READ_TIMEOUT_MS
        val head = readHead(BufferedInputStream(it.getInputStream())) ?: return
        val out = BufferedOutputStream(it.getOutputStream())
        answer(head, assets, out)
        out.flush()
      }
    } catch (e: IOException) {
      // The page went away mid-request (a reload, a cancelled fetch) or sent
      // nothing in time: there is no one left to answer.
    } catch (e: RuntimeException) {
      // A worker must never take the app down with it.
      Log.w(TAG, "Request failed", e)
    }
  }

  // The request line and headers, up to the blank line that ends them; null
  // when the connection closed first, "" when they are too long. Nothing
  // after them is read: GET and HEAD carry no body.
  private fun readHead(input: InputStream): String? {
    val head = ByteArrayOutputStream(512)
    var last4 = 0
    while (true) {
      val b = input.read()
      if (b < 0) return null
      head.write(b)
      last4 = (last4 shl 8) or b
      if (last4 == 0x0D0A0D0A || (last4 and 0xFFFF) == 0x0A0A) return head.toString("ISO-8859-1")
      if (head.size() > MAX_HEAD) return ""
    }
  }

  private fun answer(head: String, assets: AssetManager, out: OutputStream) {
    if (head.isEmpty()) return fail(out, 431, "Request Header Fields Too Large", true)
    val parts = head.substringBefore('\n').trimEnd('\r').split(' ')
    if (parts.size != 3 || !parts[2].startsWith("HTTP/1.")) return fail(out, 400, "Bad Request", true)
    val (method, target) = parts
    val withBody = method != "HEAD"
    if (method != "GET" && method != "HEAD") {
      return fail(out, 405, "Method Not Allowed", true, "Allow: GET, HEAD\r\n")
    }
    val path = assetPath(target) ?: return fail(out, 400, "Bad Request", withBody)
    if (path.startsWith("map/")) return serveMap(path.removePrefix("map/"), head, assets, out, withBody)
    val body = read(assets, path) ?: return fail(out, 404, "Not Found", withBody)
    send(out, 200, "OK", contentType(path), body, withBody)
  }

  // A map archive, whole or the one byte range asked for. PMTiles readers
  // only ever ask for ranges; the archive is never read into memory.
  private fun serveMap(name: String, head: String, assets: AssetManager, out: OutputStream, withBody: Boolean) {
    if (!name.endsWith(".pmtiles")) return fail(out, 404, "Not Found", withBody)
    val archive = GlyphMaps.open(assets, name.removeSuffix(".pmtiles")) ?: return fail(out, 404, "Not Found", withBody)
    archive.use { a ->
      var from = 0L
      var to = a.length - 1
      val range = header(head, "range")
      if (range != null) {
        val r = byteRange(range, a.length)
          ?: return fail(out, 416, "Range Not Satisfiable", withBody, "Content-Range: bytes */${a.length}\r\n")
        from = r.first
        to = r.last
      }
      val len = to - from + 1
      val status = if (range != null) "206 Partial Content" else "200 OK"
      val text = "HTTP/1.1 $status\r\n" +
        "Content-Type: application/octet-stream\r\n" +
        "Content-Length: $len\r\n" +
        "Accept-Ranges: bytes\r\n" +
        (if (range != null) "Content-Range: bytes $from-$to/${a.length}\r\n" else "") +
        "Cache-Control: no-cache\r\n" +
        "X-Content-Type-Options: nosniff\r\n" +
        "Connection: close\r\n\r\n"
      out.write(text.toByteArray(Charsets.ISO_8859_1))
      if (!withBody) return
      val buf = ByteBuffer.allocate(64 * 1024)
      var at = from
      while (at <= to) {
        buf.clear()
        buf.limit(minOf(buf.capacity().toLong(), to - at + 1).toInt())
        val n = a.channel.read(buf, a.offset + at)
        if (n <= 0) throw IOException("The map file ended early")
        out.write(buf.array(), 0, n)
        at += n
      }
    }
  }

  // A request header's value, or null.
  private fun header(head: String, name: String): String? {
    for (line in head.split('\n').drop(1)) {
      val colon = line.indexOf(':')
      if (colon > 0 && line.substring(0, colon).trim().equals(name, ignoreCase = true)) {
        return line.substring(colon + 1).trim()
      }
    }
    return null
  }

  // "bytes=a-b", "bytes=a-" or "bytes=-n" (one range) as first..last inside
  // a file of [size] bytes; null when it asks for nothing that is there.
  private fun byteRange(value: String, size: Long): LongRange? {
    if (!value.startsWith("bytes=") || value.contains(',') || size <= 0) return null
    val spec = value.removePrefix("bytes=").trim()
    val dash = spec.indexOf('-')
    if (dash < 0) return null
    val a = spec.substring(0, dash).trim()
    val b = spec.substring(dash + 1).trim()
    return try {
      if (a.isEmpty()) {
        val n = b.toLong()
        if (n <= 0) null else maxOf(0L, size - n)..(size - 1)
      } else {
        val first = a.toLong()
        val last = if (b.isEmpty()) size - 1 else minOf(b.toLong(), size - 1)
        if (first < 0 || first >= size || last < first) null else first..last
      }
    } catch (e: NumberFormatException) {
      null
    }
  }

  // The file under www/ that a request target names, or null for anything
  // that is not a plain path inside it: an absolute URL, an empty segment
  // ("//etc"), "." or "..", a backslash or control character, or a percent
  // escape that hides one of those or is not UTF-8. Chromium already removes
  // dot segments from the URLs it requests, so any that arrive were escaped
  // on purpose.
  private fun assetPath(target: String): String? {
    if (!target.startsWith("/")) return null
    val path = percentDecode(target.substringBefore('?').substringBefore('#')) ?: return null
    if (path.contains("//") || path.any { it == '\\' || it < ' ' || it == '\u007f' }) return null
    val segments = path.split('/').drop(1)
    if (segments.any { it == "." || it == ".." }) return null
    return segments.joinToString("/")
  }

  private fun percentDecode(s: String): String? {
    val bytes = ByteArrayOutputStream(s.length)
    var i = 0
    while (i < s.length) {
      val c = s[i]
      if (c == '%') {
        if (i + 2 >= s.length) return null
        val hi = Character.digit(s[i + 1], 16)
        val lo = Character.digit(s[i + 2], 16)
        if (hi < 0 || lo < 0) return null
        bytes.write(hi * 16 + lo)
        i += 3
      } else {
        bytes.write(c.code)   // the head was read as ISO-8859-1: one char per byte
        i++
      }
    }
    val utf8 = Charsets.UTF_8.newDecoder()
      .onMalformedInput(CodingErrorAction.REPORT)
      .onUnmappableCharacter(CodingErrorAction.REPORT)
    return try {
      utf8.decode(ByteBuffer.wrap(bytes.toByteArray())).toString()
    } catch (e: CharacterCodingException) {
      null
    }
  }

  /** A file of the web app (a pack, or the APK copy), e.g. flasher/firmware.bin. */
  fun file(assets: AssetManager, path: String): ByteArray? = read(assets, path)

  // Whole files: the largest (the firmware image) is a few megabytes, and
  // the length has to be known before the first byte goes out.
  private fun read(assets: AssetManager, path: String): ByteArray? {
    if (path.isEmpty() || path.endsWith("/")) return null
    packed?.let { files ->
      val e = files[path] ?: return null
      return e.pack.copyOfRange(e.offset, e.offset + e.length)
    }
    return try {
      assets.open("$ROOT/$path", AssetManager.ACCESS_STREAMING).use { it.readBytes() }
    } catch (e: FileNotFoundException) {
      null
    }
  }

  private val TYPES = mapOf(
    "html" to "text/html; charset=utf-8",
    "js" to "text/javascript; charset=utf-8",
    "css" to "text/css; charset=utf-8",
    "json" to "application/json; charset=utf-8",
    "webmanifest" to "application/manifest+json; charset=utf-8",
    "txt" to "text/plain; charset=utf-8",
    "kml" to "application/vnd.google-earth.kml+xml; charset=utf-8",
    "svg" to "image/svg+xml",
    "png" to "image/png",
    "jpg" to "image/jpeg",
    "jpeg" to "image/jpeg",
    "webp" to "image/webp",
    "ico" to "image/x-icon",
    "woff2" to "font/woff2",
  )

  private fun contentType(path: String): String {
    val ext = path.substringAfterLast('/').substringAfterLast('.', "").lowercase(Locale.ROOT)
    return TYPES[ext] ?: "application/octet-stream"
  }

  private fun fail(out: OutputStream, code: Int, reason: String, withBody: Boolean, extra: String = "") {
    send(out, code, reason, "text/plain; charset=utf-8", "$code $reason\n".toByteArray(), withBody, extra)
  }

  private fun send(
    out: OutputStream, code: Int, reason: String, type: String, body: ByteArray,
    withBody: Boolean, extra: String = "",
  ) {
    val head = "HTTP/1.1 $code $reason\r\n" +
      "Content-Type: $type\r\n" +
      "Content-Length: ${body.size}\r\n" +
      // Always ask: an app update brings new files under the same URLs.
      "Cache-Control: no-cache\r\n" +
      "X-Content-Type-Options: nosniff\r\n" +
      extra +
      "Connection: close\r\n\r\n"
    out.write(head.toByteArray(Charsets.ISO_8859_1))
    if (withBody) out.write(body)
  }
}
