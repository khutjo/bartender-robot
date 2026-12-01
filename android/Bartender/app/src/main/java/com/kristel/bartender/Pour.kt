package com.kristel.bartender

import android.content.Context
import android.content.SharedPreferences
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlin.math.roundToInt

/**
 * How millilitres turn into robot steps. Saved on the phone.
 * - Optic (S1-S4): one optic pull gives [mlPerShot] ml (kk measured 50 ml), so 50 ml = one S step.
 * - Tap (T1-T6): poured by weight, "T n:<g>G". The firmware turns grams into open time from kk's
 *   measured flow (config.h TAP_G_PER_S / TAP_G_OFFSET). 1 ml of mixer is taken as 1 g.
 *   [tapOffsetG] adds a per-tap correction (set on System setup) when a tap pours a bit off.
 */
object PourConfig {
    const val DEFAULT_ML_PER_SHOT = 50   // one optic pull, measured 2026-11-27
    const val MIN_OFFSET_G = -50
    const val MAX_OFFSET_G = 50

    /** Firmware limit (config.h): DRINK_MAX_STEPS 10. */
    const val MAX_STEPS = 10

    /** [tapOffsetG]: grams added to every pour from that tap (negative pours less). */
    data class Values(val mlPerShot: Int, val tapOffsetG: Map<Station, Int> = emptyMap()) {
        fun offset(st: Station) = tapOffsetG[st] ?: 0
    }

    private lateinit var prefs: SharedPreferences
    private val _values = MutableStateFlow(Values(DEFAULT_ML_PER_SHOT))
    val values: StateFlow<Values> = _values.asStateFlow()

    fun init(context: Context) {
        if (::prefs.isInitialized) return
        prefs = context.applicationContext.getSharedPreferences("pour", Context.MODE_PRIVATE)
        // The first version guessed 25 ml per pull, which made every drink pull the optic twice.
        // Move a saved 25 to the measured 50 once.
        if (!prefs.getBoolean("shot50Fix", false)) {
            val e = prefs.edit().putBoolean("shot50Fix", true)
            if (prefs.getInt("mlPerShot", DEFAULT_ML_PER_SHOT) == 25) e.putInt("mlPerShot", DEFAULT_ML_PER_SHOT)
            e.apply()
        }
        _values.value = Values(
            prefs.getInt("mlPerShot", DEFAULT_ML_PER_SHOT),
            Station.entries.filterNot { it.isOptic }
                .associateWith { prefs.getInt("offset_${it.name}", 0) }
                .filterValues { it != 0 },
        )
    }

    fun set(v: Values) {
        val clean = Values(v.mlPerShot.coerceIn(5, 100), v.tapOffsetG)
        _values.value = clean
        if (::prefs.isInitialized) prefs.edit().putInt("mlPerShot", clean.mlPerShot).apply()
    }

    fun setTapOffset(st: Station, grams: Int) {
        val g = grams.coerceIn(MIN_OFFSET_G, MAX_OFFSET_G)
        _values.value = _values.value.copy(tapOffsetG = _values.value.tapOffsetG + (st to g))
        if (::prefs.isInitialized) prefs.edit().putInt("offset_${st.name}", g).apply()
    }
}

/** S1-S4 are servo optics (fixed shots); T1-T6 are taps poured by weight. */
val Station.isOptic: Boolean get() = code.startsWith("S")

/** Builds the "MK ..." line for a drink from the current station load-out. */
object DrinkCommand {
    data class Result(val command: String?, val error: String?)

    /** Shots an optic gives for this many ml (at least one if ml > 0). */
    fun shotsFor(ml: Int, v: PourConfig.Values = PourConfig.values.value): Int =
        if (ml <= 0) 0 else maxOf(1, (ml.toFloat() / v.mlPerShot).roundToInt())

    /** Grams to ask a tap for: the ml wanted plus that tap's offset, at least 1 g. */
    fun tapGramsFor(st: Station, ml: Int, v: PourConfig.Values = PourConfig.values.value): Int =
        (ml + v.offset(st)).coerceAtLeast(1)

    /**
     * Steps in pour order (map order). Returns an error instead of a command when a liquid
     * isn't loaded, nothing would be poured, or there are more steps than the robot takes.
     */
    fun build(
        pour: Map<Liquid, Int>,
        stations: Map<Station, Liquid?> = StationConfig.map.value,
        v: PourConfig.Values = PourConfig.values.value,
    ): Result {
        val steps = mutableListOf<String>()
        for ((liquid, ml) in pour) {
            if (ml <= 0) continue
            val st = StationConfig.stationFor(liquid, stations)
                ?: return Result(null, "${liquid.label} isn't loaded")
            if (st.isOptic) {
                repeat(shotsFor(ml, v)) { steps += st.code }
            } else {
                steps += "${st.code}:${tapGramsFor(st, ml, v)}G"
            }
        }
        if (steps.isEmpty()) return Result(null, "Nothing to pour")
        if (steps.size > PourConfig.MAX_STEPS) {
            return Result(null, "Too many steps (${steps.size}, the robot takes ${PourConfig.MAX_STEPS})")
        }
        return Result("MK " + steps.joinToString(" "), null)
    }
}

/** The custom drink built on the Custom drink page. Saved so a robot button can pour it too. */
object CustomDrink {
    private lateinit var prefs: SharedPreferences
    private val _pour = MutableStateFlow<Map<Liquid, Int>>(emptyMap())
    val pour: StateFlow<Map<Liquid, Int>> = _pour.asStateFlow()

    fun init(context: Context) {
        if (::prefs.isInitialized) return
        prefs = context.applicationContext.getSharedPreferences("custom_drink", Context.MODE_PRIVATE)
        _pour.value = decode(prefs.getString("pour", null) ?: "GIN=50,TONIC=150")
    }

    fun set(pour: Map<Liquid, Int>) {
        // Keep the usual pour order: spirits, cordial, juices, fizzy last
        val ordered = POUR_ORDER.filter { (pour[it] ?: 0) > 0 }.associateWith { pour.getValue(it) }
        _pour.value = ordered
        if (::prefs.isInitialized) prefs.edit().putString("pour", encode(ordered)).apply()
    }

    val POUR_ORDER = listOf(
        Liquid.GIN, Liquid.VODKA, Liquid.WHITE_RUM, Liquid.BRANDY,
        Liquid.LIME_CORDIAL, Liquid.ORANGE_JUICE, Liquid.CRANBERRY,
        Liquid.TONIC, Liquid.COLA, Liquid.GINGER_BEER,
    )

    private fun encode(p: Map<Liquid, Int>) = p.entries.joinToString(",") { "${it.key.name}=${it.value}" }

    private fun decode(s: String): Map<Liquid, Int> = s.split(",").mapNotNull { part ->
        val (k, v) = part.split("=").takeIf { it.size == 2 } ?: return@mapNotNull null
        val liquid = Liquid.entries.firstOrNull { it.name == k } ?: return@mapNotNull null
        v.toIntOrNull()?.let { liquid to it }
    }.toMap()
}
