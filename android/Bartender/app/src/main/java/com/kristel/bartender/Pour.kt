package com.kristel.bartender

import android.content.Context
import android.content.SharedPreferences
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlin.math.roundToInt

/**
 * How millilitres turn into robot steps. Saved on the phone.
 * - Optic (S1-S4): one optic pull gives [Values.mlPerShot] ml (kk measured 50 ml), so 50 ml = one S step.
 * - Tap (T1-T6): poured by weight, "T n:<g>G". The firmware turns grams into open time from kk's
 *   measured flow (config.h TAP_G_PER_S / TAP_G_OFFSET). 1 ml of mixer is taken as 1 g.
 *   [Values.tapOffsetG] adds a per-tap correction (set on System setup) when a tap pours a bit off.
 * - Glass: [Values.glassMl] is how much liquid the event glass holds with ice, measured on the
 *   Glass setup screen. 0 = not measured, recipes pour as written (the test glass).
 */
object PourConfig {
    const val DEFAULT_ML_PER_SHOT = 50   // one optic pull, measured 2026-11-27
    const val MIN_OFFSET_G = -50
    const val MAX_OFFSET_G = 50

    /** Firmware limit (config.h): DRINK_MAX_STEPS 10. */
    const val MAX_STEPS = 10

    /**
     * The glass the recipes were written for: 50 ml spirit + 150 ml mixer = 200 ml with ice.
     * A measured glass scales the mixers by (glass - 50) / 150.
     */
    const val REF_GLASS_ML = 200
    const val REF_SPIRIT_ML = 50
    const val REF_MIXER_ML = 150
    const val MIN_GLASS_ML = 100
    const val MAX_GLASS_ML = 600

    data class Values(
        val mlPerShot: Int,
        val tapOffsetG: Map<Station, Int> = emptyMap(),
        val glassMl: Int = 0,
    ) {
        fun offset(st: Station) = tapOffsetG[st] ?: 0

        /** What a full glass holds with ice, for drawings and the custom drink's rim. */
        val capacityMl: Int get() = if (glassMl > 0) glassMl else REF_GLASS_ML

        /** How much the recipe mixers are multiplied by for a Large in this glass. */
        val mixerScale: Float
            get() = if (glassMl <= 0) 1f
            else ((glassMl - REF_SPIRIT_ML).toFloat() / REF_MIXER_ML).coerceIn(0.3f, 4f)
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
            prefs.getInt("glassMl", 0),
        )
    }

    fun set(v: Values) {
        val clean = v.copy(mlPerShot = v.mlPerShot.coerceIn(5, 100))
        _values.value = clean
        if (::prefs.isInitialized) prefs.edit().putInt("mlPerShot", clean.mlPerShot).apply()
    }

    fun setTapOffset(st: Station, grams: Int) {
        val g = grams.coerceIn(MIN_OFFSET_G, MAX_OFFSET_G)
        _values.value = _values.value.copy(tapOffsetG = _values.value.tapOffsetG + (st to g))
        if (::prefs.isInitialized) prefs.edit().putInt("offset_${st.name}", g).apply()
    }

    /** Save the event glass (ml with ice). 0 goes back to the recipes as written. */
    fun setGlassMl(ml: Int) {
        val v = if (ml <= 0) 0 else ml.coerceIn(MIN_GLASS_ML, MAX_GLASS_ML)
        _values.value = _values.value.copy(glassMl = v)
        if (::prefs.isInitialized) prefs.edit().putInt("glassMl", v).apply()
    }
}

/**
 * Tap flow from kk's pour log, copied from the firmware's config.h (TAP_G_PER_S, TAP_G_OFFSET,
 * TAP_STOP_MS). Keep in step with config.h. grams = rate * seconds + offset.
 */
object TapFlow {
    private val G_PER_S = floatArrayOf(11.67f, 10.42f, 8.75f, 6.67f, 13.75f, 8.75f)
    private val G_OFFSET = floatArrayOf(15.4f, -0.7f, 1.7f, 0.7f, -2.0f, -1.3f)
    const val STOP_MS = 500L

    /** Average of the six taps, about 10 g/s. The custom drink page shows seconds at this speed. */
    val AVG_G_PER_S: Float = G_PER_S.average().toFloat()

    private fun index(st: Station) = st.code.removePrefix("T").toInt() - 1

    fun rate(st: Station): Float = G_PER_S[index(st)]

    /** Grams a tap pours when held open [ms]. */
    fun gramsFor(st: Station, ms: Long): Float = G_PER_S[index(st)] * ms / 1000f + G_OFFSET[index(st)]

    /** Hold time the firmware will use for [grams] (as gramsToMs in the firmware). */
    fun msFor(st: Station, grams: Float): Long =
        ((grams - G_OFFSET[index(st)]) / G_PER_S[index(st)] * 1000f).toLong().coerceAtLeast(STOP_MS)
}

/** S1-S4 are servo optics (fixed shots); T1-T6 are taps poured by weight. */
val Station.isOptic: Boolean get() = code.startsWith("S")

/** Small, medium and large: share of a full glass of mixer. Spirits never change (whole optic pulls). */
enum class DrinkSize(val label: String, val letter: String, val factor: Float) {
    SMALL("Small", "S", 0.5f),
    MEDIUM("Medium", "M", 0.75f),
    LARGE("Large", "L", 1f),
}

/** One robot step: one optic pull or one tap pour. [token] is its part of the MK line. */
data class PourStep(val liquid: Liquid, val station: Station, val ml: Int, val token: String) {
    /** Expected pour time, for the pour screen until the robot reports the real one. */
    val expectedMs: Long
        get() = if (station.isOptic) 4000L else TapFlow.msFor(station, ml.toFloat())
}

/** A drink ready to send: its steps in pour order and the "MK ..." line. */
data class DrinkPlan(val name: String, val steps: List<PourStep>, val capacityMl: Int) {
    val command: String get() = "MK " + steps.joinToString(" ") { it.token }
    val totalMl: Int get() = steps.sumOf { it.ml }
}

/** Builds the "MK ..." line for a drink from the current station load-out. */
object DrinkCommand {
    data class Result(val plan: DrinkPlan?, val error: String?) {
        val command: String? get() = plan?.command
    }

    /** Shots an optic gives for this many ml (at least one if ml > 0). */
    fun shotsFor(ml: Int, v: PourConfig.Values = PourConfig.values.value): Int =
        if (ml <= 0) 0 else maxOf(1, (ml.toFloat() / v.mlPerShot).roundToInt())

    /** Grams to ask a tap for: the ml wanted plus that tap's offset, at least 1 g. */
    fun tapGramsFor(st: Station, ml: Int, v: PourConfig.Values = PourConfig.values.value): Int =
        (ml + v.offset(st)).coerceAtLeast(1)

    /**
     * A menu recipe at a size, in this glass: spirits as written, mixers times the glass scale
     * times the size. Large in a measured glass fills it.
     */
    fun sized(pour: Map<Liquid, Int>, size: DrinkSize, v: PourConfig.Values = PourConfig.values.value): Map<Liquid, Int> =
        pour.mapValues { (liquid, ml) ->
            if (liquid.isSpirit) ml else (ml * v.mixerScale * size.factor).roundToInt().coerceAtLeast(if (ml > 0) 5 else 0)
        }

    /**
     * Steps in pour order (map order). Returns an error instead of a plan when a liquid
     * isn't loaded, nothing would be poured, or there are more steps than the robot takes.
     */
    fun build(
        pour: Map<Liquid, Int>,
        stations: Map<Station, Liquid?> = StationConfig.map.value,
        v: PourConfig.Values = PourConfig.values.value,
        name: String = "Your drink",
    ): Result {
        val steps = mutableListOf<PourStep>()
        for ((liquid, ml) in pour) {
            if (ml <= 0) continue
            val st = StationConfig.stationFor(liquid, stations)
                ?: return Result(null, "${liquid.label} isn't loaded")
            if (st.isOptic) {
                repeat(shotsFor(ml, v)) { steps += PourStep(liquid, st, v.mlPerShot, st.code) }
            } else {
                steps += PourStep(liquid, st, ml, "${st.code}:${tapGramsFor(st, ml, v)}G")
            }
        }
        if (steps.isEmpty()) return Result(null, "Nothing to pour")
        if (steps.size > PourConfig.MAX_STEPS) {
            return Result(null, "Too many steps (${steps.size}, the robot takes ${PourConfig.MAX_STEPS})")
        }
        return Result(DrinkPlan(name, steps, v.capacityMl), null)
    }
}

/** The custom drink built on the Custom drink page. Amounts in ml; the page shows taps as seconds. */
object CustomDrink {
    /** Most optic pulls in one custom drink. */
    const val MAX_SHOTS = 2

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
