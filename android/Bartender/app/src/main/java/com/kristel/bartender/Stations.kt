package com.kristel.bartender

import android.content.Context
import android.content.SharedPreferences
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow

/**
 * Every place on the robot a liquid can come from.
 * [code] is the station name used in robot commands (e.g. "MK S1 T2").
 * Dispenser 2 taps are numbered on from dispenser 1 (T4..T6).
 */
enum class Station(val code: String, val group: String, val label: String) {
    S1("S1", "Optics", "Optic 1"),
    S2("S2", "Optics", "Optic 2"),
    S3("S3", "Optics", "Optic 3"),
    S4("S4", "Optics", "Optic 4"),
    T1("T1", "Dispenser 1", "Tap 1"),
    T2("T2", "Dispenser 1", "Tap 2"),
    T3("T3", "Dispenser 1", "Tap 3"),
    T4("T4", "Dispenser 2", "Tap 1"),
    T5("T5", "Dispenser 2", "Tap 2"),
    T6("T6", "Dispenser 2", "Tap 3");

    val fullLabel: String get() = if (group == "Optics") label else "$group · $label"
}

/** Which liquid is loaded at each station. Saved on the phone, so it survives restarts. */
object StationConfig {
    val DEFAULTS: Map<Station, Liquid?> = mapOf(
        Station.S1 to Liquid.GIN,
        Station.S2 to Liquid.VODKA,
        Station.S3 to Liquid.WHITE_RUM,
        Station.S4 to Liquid.BRANDY,
        Station.T1 to Liquid.TONIC,
        Station.T2 to Liquid.COLA,
        Station.T3 to Liquid.GINGER_BEER,
        Station.T4 to Liquid.CRANBERRY,
        Station.T5 to Liquid.ORANGE_JUICE,
        Station.T6 to Liquid.LIME_CORDIAL,
    )

    private lateinit var prefs: SharedPreferences
    private val _map = MutableStateFlow(DEFAULTS)
    val map: StateFlow<Map<Station, Liquid?>> = _map.asStateFlow()

    fun init(context: Context) {
        if (::prefs.isInitialized) return
        prefs = context.applicationContext.getSharedPreferences("stations", Context.MODE_PRIVATE)
        _map.value = Station.entries.associateWith { st ->
            when (val saved = prefs.getString(st.name, null)) {
                null -> DEFAULTS[st]                                  // never set: use default
                "" -> null                                            // set to Empty
                else -> Liquid.entries.firstOrNull { it.name == saved }
            }
        }
    }

    fun set(station: Station, liquid: Liquid?) {
        _map.value = _map.value + (station to liquid)
        if (::prefs.isInitialized) prefs.edit().putString(station.name, liquid?.name ?: "").apply()
    }

    fun resetToDefaults() {
        _map.value = DEFAULTS
        if (::prefs.isInitialized) prefs.edit().clear().apply()
    }

    /** First station holding this liquid, or null if it isn't loaded. */
    fun stationFor(liquid: Liquid, map: Map<Station, Liquid?> = _map.value): Station? =
        Station.entries.firstOrNull { map[it] == liquid }

    /** Liquids a drink needs that aren't loaded anywhere. */
    fun missingFor(drink: Drink, map: Map<Station, Liquid?> = _map.value): List<Liquid> =
        drink.pour.keys.filter { stationFor(it, map) == null }
}
