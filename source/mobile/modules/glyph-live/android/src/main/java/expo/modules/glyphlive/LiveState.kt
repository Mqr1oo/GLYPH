package expo.modules.glyphlive

// What the ongoing notification shows, as App.tsx last sent it. The page and
// the device lines both feed it on the JS side; here it is only read.
internal data class LiveState(
  val link: String = "off",              // connected | reconnecting | off
  val device: String? = null,
  val battery: Int? = null,
  val charging: Boolean = false,
  val sats: Int? = null,
  val fix: Boolean = false,
  val rec: Boolean = false,
  val recStartedAt: Long? = null,        // ms since the epoch
  val distM: Double? = null,
  val speedKmh: Double? = null,
  val route: Route? = null,
  val sos: Boolean = false,
  val lastMsg: Msg? = null,
  val track: List<DoubleArray> = emptyList(),   // [lat, lng], oldest first
  val pos: DoubleArray? = null,
) {
  data class Route(val name: String, val totalM: Double, val leftM: Double, val offM: Double)
  data class Msg(val from: String, val text: String, val at: Long)

  /** Something under way that earns the status-bar chip, not just a link. */
  val ongoing get() = rec || route != null || sos

  companion object {
    fun from(m: Map<String, Any?>): LiveState = LiveState(
      link = (m["link"] as? String) ?: "off",
      device = (m["device"] as? String)?.takeIf { it.isNotBlank() },
      battery = num(m["battery"])?.toInt(),
      charging = m["charging"] == true,
      sats = num(m["sats"])?.toInt(),
      fix = m["fix"] == true,
      rec = m["rec"] == true,
      recStartedAt = num(m["recStartedAt"])?.toLong(),
      distM = num(m["distM"]),
      speedKmh = num(m["speedKmh"]),
      route = (m["route"] as? Map<*, *>)?.let { r ->
        val total = num(r["totalM"]) ?: return@let null
        Route(
          name = (r["name"] as? String)?.takeIf { it.isNotBlank() } ?: "Route",
          totalM = total,
          leftM = num(r["leftM"]) ?: total,
          offM = num(r["offM"]) ?: 0.0,
        )
      },
      sos = m["sos"] == true,
      lastMsg = (m["lastMsg"] as? Map<*, *>)?.let { x ->
        val text = x["text"] as? String ?: return@let null
        Msg((x["from"] as? String) ?: "GLYPH", text, num(x["at"])?.toLong() ?: 0L)
      },
      track = (m["track"] as? List<*>)?.mapNotNull(::point) ?: emptyList(),
      pos = point(m["pos"]),
    )

    private fun num(v: Any?): Double? = (v as? Number)?.toDouble()?.takeIf { it.isFinite() }

    private fun point(v: Any?): DoubleArray? {
      val p = v as? List<*> ?: return null
      val lat = num(p.getOrNull(0)) ?: return null
      val lng = num(p.getOrNull(1)) ?: return null
      if (lat !in -90.0..90.0 || lng !in -180.0..180.0) return null
      return doubleArrayOf(lat, lng)
    }
  }
}
