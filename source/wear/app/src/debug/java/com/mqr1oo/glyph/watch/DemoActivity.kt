package com.mqr1oo.glyph.watch

import android.app.Activity
import android.content.Intent
import android.os.Bundle

/**
 * Debug builds only: opens a screen straight in demo mode (Demo.kt), for
 * screenshots and quick checks.
 *   adb shell am start -n com.mqr1oo.glyph.watch/.DemoActivity --es screen team
 * Add `--ez shots true` for store screenshots (no DEMO label).
 */
class DemoActivity : Activity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        Demo.badge = !intent.getBooleanExtra("shots", false)
        Demo.start()
        startActivity(
            Intent(this, MainActivity::class.java)
                .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK or Intent.FLAG_ACTIVITY_CLEAR_TOP)
                .putExtra(MainActivity.EXTRA_SCREEN, intent.getStringExtra(MainActivity.EXTRA_SCREEN)),
        )
        finish()
    }
}
