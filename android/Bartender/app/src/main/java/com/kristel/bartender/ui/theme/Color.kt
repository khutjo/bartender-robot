package com.kristel.bartender.ui.theme

import androidx.compose.ui.graphics.Color

/**
 * Sunlight-readable palette: white background, near-black text, one strong accent.
 * Taken from the "Bartender Robot Menu" page (teal accent, slate ink).
 */
object Bar {
    val Bg = Color(0xFFFFFFFF)
    val Surface = Color(0xFFF4F7F6)      // cards
    val Line = Color(0xFFD3DCDB)         // thin card borders
    val Ink = Color(0xFF13222A)          // text
    val Muted = Color(0xFF4F5F66)        // secondary text (kept dark for sunlight)
    val Accent = Color(0xFF1C6E61)       // Make Drink, Pour, links
    val OnAccent = Color(0xFFFFFFFF)
    val Danger = Color(0xFFB3261E)
    val Good = Color(0xFF2E7D32)
    val Warn = Color(0xFFA35A00)
    val Scrim = Color(0xCC13222A)
}
