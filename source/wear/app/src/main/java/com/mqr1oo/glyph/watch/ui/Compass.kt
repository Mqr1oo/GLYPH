package com.mqr1oo.glyph.watch.ui

import android.content.Context
import android.hardware.GeomagneticField
import android.hardware.Sensor
import android.hardware.SensorEvent
import android.hardware.SensorEventListener
import android.hardware.SensorManager
import android.view.Surface
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.State
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.ui.platform.LocalContext
import kotlin.math.atan2
import kotlin.math.cos
import kotlin.math.sin

/**
 * Where the top of the watch face points, degrees clockwise from true north,
 * or null on a watch without a compass. GLYPH's bearings are true north, so
 * the magnetic reading is corrected with the declination at GLYPH's position.
 */
@Composable
fun rememberHeading(lat: Double, lon: Double, hasPosition: Boolean): State<Float?> {
    val context = LocalContext.current
    val heading = remember { mutableStateOf<Float?>(null) }
    val declination = remember(lat.toInt(), lon.toInt(), hasPosition) {
        if (!hasPosition) 0f
        else GeomagneticField(lat.toFloat(), lon.toFloat(), 0f, System.currentTimeMillis()).declination
    }
    DisposableEffect(declination) {
        val sm = context.getSystemService(Context.SENSOR_SERVICE) as SensorManager
        val sensor = sm.getDefaultSensor(Sensor.TYPE_ROTATION_VECTOR)
            ?: sm.getDefaultSensor(Sensor.TYPE_GEOMAGNETIC_ROTATION_VECTOR)
        if (sensor == null) {
            heading.value = null
            return@DisposableEffect onDispose { }
        }
        val rotation = FloatArray(9)
        val remapped = FloatArray(9)
        val orientation = FloatArray(3)
        // Smoothed as a unit vector, so 359 and 1 average to 0 and not 180.
        var sx = 0.0
        var sy = 0.0
        var first = true
        val listener = object : SensorEventListener {
            override fun onSensorChanged(e: SensorEvent) {
                SensorManager.getRotationMatrixFromVector(rotation, e.values)
                // A watch worn the other way round shows its face turned by 180.
                @Suppress("DEPRECATION")
                val turned = context.display?.rotation ?: Surface.ROTATION_0
                val (ax, ay) = when (turned) {
                    Surface.ROTATION_90 -> SensorManager.AXIS_Y to SensorManager.AXIS_MINUS_X
                    Surface.ROTATION_180 -> SensorManager.AXIS_MINUS_X to SensorManager.AXIS_MINUS_Y
                    Surface.ROTATION_270 -> SensorManager.AXIS_MINUS_Y to SensorManager.AXIS_X
                    else -> SensorManager.AXIS_X to SensorManager.AXIS_Y
                }
                SensorManager.remapCoordinateSystem(rotation, ax, ay, remapped)
                SensorManager.getOrientation(remapped, orientation)
                val a = orientation[0].toDouble()
                if (first) { sx = cos(a); sy = sin(a); first = false }
                else { sx = sx * 0.85 + cos(a) * 0.15; sy = sy * 0.85 + sin(a) * 0.15 }
                val deg = Math.toDegrees(atan2(sy, sx)).toFloat() + declination
                heading.value = (deg % 360f + 360f) % 360f
            }

            override fun onAccuracyChanged(s: Sensor?, accuracy: Int) = Unit
        }
        sm.registerListener(listener, sensor, SensorManager.SENSOR_DELAY_UI)
        onDispose { sm.unregisterListener(listener) }
    }
    return heading
}

/** -180..180: how far to turn from [heading] to face [bearing]. */
fun turnTo(bearing: Float, heading: Float): Float {
    var d = (bearing - heading) % 360f
    if (d > 180f) d -= 360f
    if (d < -180f) d += 360f
    return d
}
