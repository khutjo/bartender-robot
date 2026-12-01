package com.kristel.bartender

import android.content.Context
import android.content.SharedPreferences
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow

/**
 * What the robot's physical button does. The robot sends "EVENT BUTTON n" (n = presses: 1, 2 or 3)
 * over BLE and the app answers with the command line for that press. Nothing is sent for "Nothing".
 */
sealed class ButtonAction {
    abstract val label: String

    object None : ButtonAction() { override val label = "Nothing" }
    object Demo : ButtonAction() { override val label = "Demo show" }
    object Repeat : ButtonAction() { override val label = "Repeat last drink" }
    object Present : ButtonAction() { override val label = "Bring glass to the front" }
    object Home : ButtonAction() { override val label = "Home the robot" }
    object Custom : ButtonAction() { override val label = "My custom drink" }
    data class MenuDrink(val drinkId: Int) : ButtonAction() {
        override val label get() = "Pour " + (DRINKS.firstOrNull { it.id == drinkId }?.name ?: "drink $drinkId")
    }
    data class Command(val text: String) : ButtonAction() {
        override val label get() = "Send \"$text\""
    }

    fun encode(): String = when (this) {
        None -> "NONE"
        Demo -> "DEMO"
        Repeat -> "REPEAT"
        Present -> "PRESENT"
        Home -> "HOME"
        Custom -> "CUSTOM"
        is MenuDrink -> "DRINK:$drinkId"
        is Command -> "CMD:$text"
    }

    companion object {
        fun decode(s: String?): ButtonAction? = when {
            s == null -> null
            s == "NONE" -> None
            s == "DEMO" -> Demo
            s == "REPEAT" -> Repeat
            s == "PRESENT" -> Present
            s == "HOME" -> Home
            s == "CUSTOM" -> Custom
            s.startsWith("DRINK:") -> s.removePrefix("DRINK:").toIntOrNull()?.let { MenuDrink(it) }
            s.startsWith("CMD:") -> Command(s.removePrefix("CMD:"))
            else -> null
        }
    }
}

object ButtonConfig {
    /** Presses the robot can report. */
    val PRESSES = listOf(1, 2, 3)

    val DEFAULTS: Map<Int, ButtonAction> = mapOf(1 to ButtonAction.Demo, 2 to ButtonAction.None, 3 to ButtonAction.None)

    private lateinit var prefs: SharedPreferences
    private val _map = MutableStateFlow(DEFAULTS)
    val map: StateFlow<Map<Int, ButtonAction>> = _map.asStateFlow()

    fun init(context: Context) {
        if (::prefs.isInitialized) return
        prefs = context.applicationContext.getSharedPreferences("button", Context.MODE_PRIVATE)
        _map.value = PRESSES.associateWith { n ->
            ButtonAction.decode(prefs.getString("press$n", null)) ?: DEFAULTS.getValue(n)
        }
    }

    fun set(presses: Int, action: ButtonAction) {
        _map.value = _map.value + (presses to action)
        if (::prefs.isInitialized) prefs.edit().putString("press$presses", action.encode()).apply()
    }

    fun pressName(n: Int) = when (n) {
        1 -> "Single press"
        2 -> "Double press"
        3 -> "Triple press"
        else -> "$n presses"
    }

    /** The command line an action sends, or an error to show in the log. */
    fun commandFor(action: ButtonAction): DrinkCommand.Result = when (action) {
        ButtonAction.None -> DrinkCommand.Result(null, null)
        ButtonAction.Demo -> DrinkCommand.Result("DEMO", null)
        ButtonAction.Repeat -> DrinkCommand.Result("MK", null)
        ButtonAction.Present -> DrinkCommand.Result("PR", null)
        ButtonAction.Home -> DrinkCommand.Result("H", null)
        ButtonAction.Custom -> DrinkCommand.build(CustomDrink.pour.value)
        is ButtonAction.MenuDrink -> DRINKS.firstOrNull { it.id == action.drinkId }
            ?.let { DrinkCommand.build(it.pour) }
            ?: DrinkCommand.Result(null, "That drink is no longer on the menu")
        is ButtonAction.Command -> DrinkCommand.Result(action.text.trim().ifEmpty { null }, null)
    }

    private val EVENT = Regex("""EVENT BUTTON (\d+)""")

    /**
     * Called by [RobotBle] for every line from the robot. Answers "EVENT BUTTON n".
     * Returns true if the line was a button event.
     */
    fun onRobotLine(line: String, log: (String) -> Unit, send: (String) -> Unit): Boolean {
        val n = EVENT.find(line)?.groupValues?.get(1)?.toIntOrNull() ?: return false
        val action = _map.value[n] ?: ButtonAction.None
        val result = commandFor(action)
        when {
            result.command != null -> {
                log("${pressName(n)}: ${action.label}")
                send(result.command)
            }
            result.error != null -> log("${pressName(n)}: ${action.label} not sent, ${result.error}")
            else -> log("${pressName(n)}: nothing set")
        }
        return true
    }
}
