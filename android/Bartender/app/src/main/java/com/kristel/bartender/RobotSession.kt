package com.kristel.bartender

import android.os.Handler
import android.os.Looper
import android.os.SystemClock
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow

/**
 * What the robot is doing, as far as the app knows, and the order flow:
 *
 *   Make Drink -> (stop the demo show if it runs) -> "put a glass with ice" -> Continue -> MK sent
 *   -> pouring (MK step lines, EVENT SKIP) -> MK done / MK stopped / EVENT ABORT -> pour screen closes.
 *
 * While an order or a drink is in progress [busy] is true and nothing else may be sent: the Mega
 * stops a drink after the current step when any byte arrives.
 *
 * Robot lines this reads (firmware with the front button, Dec 2026):
 *   "MK step 2/3: tap 4 at ... pour 2310 ms"  "MK step 1/3: servo 1 at ... hold 4000 ms, 3 burps"
 *   "EVENT SKIP T4 2310" (button: step ended after 2310 ms)   "EVENT ABORT" (long press)
 *   "MK done, presenting"   "MK stopped ..."   "EVENT DEMO"   "DEMO: ..."   "DEMO done"   "DEMO stopped ..."
 */
object RobotSession {
    enum class Kind { DRINK, GLASS_TEST }
    enum class Outcome { DONE, STOPPED, ABORTED, FAILED }

    /** An order waiting for the guest (glass) or for the demo show to end. */
    data class Pending(val plan: DrinkPlan, val kind: Kind, val stoppingDemo: Boolean)

    data class Run(
        val plan: DrinkPlan,
        val kind: Kind,
        val startedAt: Long,
        /** Step the robot is on, 0-based; -1 before the first "MK step" line (homing, first move). */
        val step: Int = -1,
        val stepStartedAt: Long = 0,
        /** Pour/hold time the robot reported for the current step. */
        val stepMs: Long = 0,
        /** Steps cut short by the button: step index -> ms it actually poured. */
        val skipped: Map<Int, Long> = emptyMap(),
        val outcome: Outcome? = null,
        val message: String? = null,
        val endedAt: Long = 0,
    ) {
        val active: Boolean get() = outcome == null
    }

    private val _pending = MutableStateFlow<Pending?>(null)
    val pending: StateFlow<Pending?> = _pending.asStateFlow()
    private val _run = MutableStateFlow<Run?>(null)
    val run: StateFlow<Run?> = _run.asStateFlow()
    private val _demo = MutableStateFlow(false)
    val demoRunning: StateFlow<Boolean> = _demo.asStateFlow()

    /** No new order can start. */
    val busy: Boolean get() = _pending.value != null || _run.value?.active == true

    private val main = Handler(Looper.getMainLooper())
    private var lastLineAt = 0L

    /** No line from the robot for this long during a drink = give up waiting (a pour is at most 60 s). */
    private const val SILENCE_MS = 120_000L

    fun now(): Long = SystemClock.elapsedRealtime()

    /**
     * Start an order. A drink asks for the glass first; the glass test skips that (its screen
     * explains it). Returns an error message, or null when the order started.
     */
    fun order(plan: DrinkPlan, kind: Kind = Kind.DRINK): String? {
        if (busy) return "The robot is busy. Wait for this drink to finish."
        if (RobotBle.state.value != RobotBle.State.Connected) return "The robot is offline."
        // Clear a finished run so the pour screen of the last drink goes away
        if (_run.value?.active == false) _run.value = null
        if (_demo.value) {
            // Any byte ends the show after the current move; the robot then parks and says "DEMO done"
            _pending.value = Pending(plan, kind, stoppingDemo = true)
            RobotBle.send("ST")
            return null
        }
        if (kind == Kind.GLASS_TEST) return start(plan, kind)
        _pending.value = Pending(plan, kind, stoppingDemo = false)
        return null
    }

    /** The guest put the glass in and pressed Continue. */
    fun confirmGlass(): String? {
        val p = _pending.value ?: return null
        if (p.stoppingDemo) return null
        _pending.value = null
        return start(p.plan, p.kind)
    }

    fun cancelOrder() {
        _pending.value = null
    }

    private fun start(plan: DrinkPlan, kind: Kind): String? {
        if (!RobotBle.send(plan.command)) return "Not connected to the robot."
        lastLineAt = now()
        _run.value = Run(plan, kind, startedAt = now())
        watchdog()
        return null
    }

    /** Ask the robot to stop the drink after the current ingredient (any byte does that). */
    fun stopAfterStep() {
        if (_run.value?.active == true) RobotBle.send("ST")
    }

    /** Close the pour screen of a finished drink. */
    fun dismiss() {
        if (_run.value?.active == false) _run.value = null
    }

    /** Manual unlock from Settings, if the app ever thinks the robot is busy when it isn't. */
    fun reset() {
        _pending.value = null
        _run.value = null
        _demo.value = false
    }

    /** The Bluetooth link dropped: the robot may still be pouring, but the app can't follow it. */
    fun onDisconnected() {
        _pending.value = null
        _demo.value = false
        finish(Outcome.FAILED, "Lost the robot connection. The drink may still be pouring.")
    }

    private val STEP = Regex("""MK step (\d+)/(\d+):.*?(?:pour|hold) (\d+) ms""")
    private val SKIP = Regex("""EVENT SKIP ([ST])(\d+) (\d+)""")

    /** Every line from the robot goes through here (from [RobotBle]). */
    fun onLine(line: String) {
        lastLineAt = now()
        when {
            line.startsWith("EVENT DEMO") || line.startsWith("DEMO:") ||
                (line.startsWith("DEMO ") && line.contains("gantry")) -> _demo.value = true
            line.startsWith("DEMO done") || line.startsWith("DEMO stopped") -> {
                _demo.value = false
                // The show was running without the app knowing, and swallowed the MK line
                val r = _run.value
                if (r != null && r.active && r.step < 0 && line.startsWith("DEMO stopped")) {
                    finish(Outcome.FAILED, "The demo show was running. Order again.")
                }
                // An order was waiting for the show to end: now ask for the glass
                _pending.value?.let { p ->
                    if (p.stoppingDemo) {
                        if (p.kind == Kind.GLASS_TEST) {
                            _pending.value = null
                            start(p.plan, p.kind)
                        } else {
                            _pending.value = p.copy(stoppingDemo = false)
                        }
                    }
                }
            }
        }

        val r = _run.value ?: return
        if (!r.active) return
        STEP.find(line)?.let { m ->
            _run.value = r.copy(
                step = m.groupValues[1].toInt() - 1,
                stepStartedAt = now(),
                stepMs = m.groupValues[3].toLong(),
            )
            return
        }
        SKIP.find(line)?.let { m ->
            val step = if (r.step >= 0) r.step else 0
            _run.value = r.copy(skipped = r.skipped + (step to m.groupValues[3].toLong()))
            return
        }
        when {
            line.startsWith("EVENT ABORT") -> finish(Outcome.ABORTED, "Stopped with the robot's button")
            line.startsWith("MK done") -> finish(Outcome.DONE, null)
            line.startsWith("MK stopped") -> finish(Outcome.STOPPED, "The drink was stopped")
            line.startsWith("Nothing moved") -> finish(Outcome.FAILED, "The robot didn't accept the drink")
            line.contains("homing FAILED") -> finish(Outcome.FAILED, "The robot couldn't home. Check it and try again.")
            line.startsWith("ERROR") -> _run.value = r.copy(message = line.removePrefix("ERROR:").trim())
        }
    }

    private fun finish(outcome: Outcome, message: String?) {
        val r = _run.value ?: return
        if (!r.active) return
        _run.value = r.copy(outcome = outcome, message = message ?: r.message, endedAt = now())
    }

    private fun watchdog() {
        main.removeCallbacksAndMessages(null)
        main.postDelayed(object : Runnable {
            override fun run() {
                val r = _run.value ?: return
                if (!r.active) return
                if (now() - lastLineAt > SILENCE_MS) {
                    finish(Outcome.FAILED, "No word from the robot for 2 minutes")
                    return
                }
                main.postDelayed(this, 5_000)
            }
        }, 5_000)
    }
}
