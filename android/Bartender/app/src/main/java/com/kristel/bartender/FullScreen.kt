package com.kristel.bartender

import android.app.Activity
import android.view.WindowManager
import androidx.core.view.WindowCompat
import androidx.core.view.WindowInsetsCompat
import androidx.core.view.WindowInsetsControllerCompat

/** Full-screen kiosk look: no status bar or navigation bar. Swipe from an edge to peek at them. */
fun Activity.hideSystemBars() {
    // Draw into the camera cut-out area too
    window.attributes.layoutInDisplayCutoutMode =
        WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_ALWAYS
    WindowCompat.getInsetsController(window, window.decorView).apply {
        hide(WindowInsetsCompat.Type.systemBars())
        systemBarsBehavior = WindowInsetsControllerCompat.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE
    }
}

/**
 * Kiosk mode for the event, on every screen: the screen never sleeps, runs at full brightness
 * (this window only, the phone's own setting is untouched), and the app shows on top of the
 * lock screen if the phone locks anyway. Call from onCreate.
 */
fun Activity.applyKiosk() {
    window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
    window.attributes = window.attributes.apply {
        screenBrightness = WindowManager.LayoutParams.BRIGHTNESS_OVERRIDE_FULL
    }
    setShowWhenLocked(true)
    setTurnScreenOn(true)
    hideSystemBars()
}
