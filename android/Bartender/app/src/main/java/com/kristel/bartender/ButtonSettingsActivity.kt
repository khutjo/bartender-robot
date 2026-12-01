package com.kristel.bartender

import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.kristel.bartender.ui.theme.BartenderTheme

/** Pick what the robot's button does on a single, double and triple press. */
class ButtonSettingsActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        RobotBle.init(this)
        enableEdgeToEdge()
        hideSystemBars()
        setContent {
            BartenderTheme {
                ButtonSettingsScreen(onBack = { finish() })
            }
        }
    }

    override fun onWindowFocusChanged(hasFocus: Boolean) {
        super.onWindowFocusChanged(hasFocus)
        if (hasFocus) hideSystemBars()
    }
}

private val BtnPanel = Color(0xCC0A1626)
private val BtnAccent = Color(0xFF3FD4FF)
private val BtnAmber = Color(0xFFE8A33D)
private val BtnDim = Color.White.copy(alpha = 0.6f)

@Composable
fun ButtonSettingsScreen(onBack: () -> Unit) {
    val map by ButtonConfig.map.collectAsState()
    val state by RobotBle.state.collectAsState()
    // Re-read so drink previews follow the load-out and pour settings
    StationConfig.map.collectAsState().value
    PourConfig.values.collectAsState().value
    CustomDrink.pour.collectAsState().value

    Column(
        modifier = Modifier
            .fillMaxSize()
            .background(Color(0xFF010F20))
            .padding(16.dp),
        verticalArrangement = Arrangement.spacedBy(12.dp)
    ) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            TextButton(onClick = onBack) { Text("‹ Back", color = BtnAccent) }
            Text("Robot button", color = Color.White, fontSize = 22.sp, fontWeight = FontWeight.Bold)
            Spacer(Modifier.width(16.dp))
            Text(
                if (state == RobotBle.State.Connected) "The phone answers the button while it's connected"
                else "Not connected: the button only works while the phone is connected",
                color = if (state == RobotBle.State.Connected) BtnDim else BtnAmber,
                fontSize = 13.sp
            )
        }
        Row(
            modifier = Modifier.weight(1f),
            horizontalArrangement = Arrangement.spacedBy(12.dp)
        ) {
            ButtonConfig.PRESSES.forEach { n ->
                PressCard(
                    presses = n,
                    action = map[n] ?: ButtonAction.None,
                    connected = state == RobotBle.State.Connected,
                    onPick = { ButtonConfig.set(n, it) },
                    modifier = Modifier.weight(1f).fillMaxHeight()
                )
            }
        }
    }
}

@Composable
private fun PressCard(
    presses: Int,
    action: ButtonAction,
    connected: Boolean,
    onPick: (ButtonAction) -> Unit,
    modifier: Modifier = Modifier,
) {
    val result = ButtonConfig.commandFor(action)
    Column(
        modifier = modifier
            .clip(RoundedCornerShape(20.dp))
            .background(BtnPanel)
            .verticalScroll(rememberScrollState())
            .padding(14.dp),
        verticalArrangement = Arrangement.spacedBy(10.dp)
    ) {
        Text(ButtonConfig.pressName(presses), color = Color.White, fontSize = 18.sp, fontWeight = FontWeight.Bold)
        Text("●".repeat(presses), color = BtnAccent, fontSize = 16.sp, letterSpacing = 4.sp)
        ActionPicker(action, onPick)
        Text("Sends", color = BtnDim, fontSize = 12.sp)
        Text(
            result.command ?: result.error ?: "nothing",
            color = when {
                result.command != null -> BtnAmber
                result.error != null -> Color(0xFFFF8A80)
                else -> BtnDim
            },
            fontFamily = FontFamily.Monospace,
            fontSize = 13.sp
        )
        OutlinedButton(
            onClick = { result.command?.let { RobotBle.send(it) } },
            enabled = connected && result.command != null,
            modifier = Modifier.fillMaxWidth()
        ) { Text("Try it now", color = if (connected && result.command != null) Color.White else BtnDim) }
    }
}

@Composable
private fun ActionPicker(action: ButtonAction, onPick: (ButtonAction) -> Unit) {
    var open by remember { mutableStateOf(false) }
    var drinksOpen by remember { mutableStateOf(false) }
    var typing by remember { mutableStateOf(false) }

    Box {
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .clip(RoundedCornerShape(12.dp))
                .background(Color.White.copy(alpha = 0.07f))
                .border(1.dp, Color.White.copy(alpha = 0.12f), RoundedCornerShape(12.dp))
                .clickable { open = true }
                .padding(horizontal = 12.dp, vertical = 12.dp),
            verticalAlignment = Alignment.CenterVertically
        ) {
            Text(
                action.label,
                color = if (action == ButtonAction.None) BtnDim else Color.White,
                fontSize = 17.sp,
                fontWeight = FontWeight.SemiBold,
                modifier = Modifier.weight(1f)
            )
            Text("▾", color = BtnAccent, fontSize = 18.sp)
        }
        DropdownMenu(expanded = open, onDismissRequest = { open = false }) {
            listOf(
                ButtonAction.None, ButtonAction.Demo, ButtonAction.Repeat,
                ButtonAction.Custom, ButtonAction.Present, ButtonAction.Home,
            ).forEach { a ->
                DropdownMenuItem(
                    text = { Text(a.label + if (a == action) "  ✓" else "") },
                    onClick = { onPick(a); open = false }
                )
            }
            HorizontalDivider()
            DropdownMenuItem(
                text = { Text("Pour a menu drink…" + if (action is ButtonAction.MenuDrink) "  ✓" else "") },
                onClick = { open = false; drinksOpen = true }
            )
            DropdownMenuItem(
                text = { Text("Send a command…" + if (action is ButtonAction.Command) "  ✓" else "") },
                onClick = { open = false; typing = true }
            )
        }
        DropdownMenu(
            expanded = drinksOpen,
            onDismissRequest = { drinksOpen = false },
            modifier = Modifier.heightIn(max = 320.dp)
        ) {
            DRINKS.forEach { d ->
                val chosen = action is ButtonAction.MenuDrink && action.drinkId == d.id
                val missing = StationConfig.missingFor(d)
                DropdownMenuItem(
                    text = {
                        Text(
                            d.name + (if (missing.isNotEmpty()) "  (needs ${missing.joinToString { it.label }})" else "") +
                                if (chosen) "  ✓" else ""
                        )
                    },
                    onClick = { onPick(ButtonAction.MenuDrink(d.id)); drinksOpen = false }
                )
            }
        }
    }

    if (typing) {
        var text by remember { mutableStateOf((action as? ButtonAction.Command)?.text ?: "") }
        val done = {
            if (text.isNotBlank()) onPick(ButtonAction.Command(text.trim()))
            typing = false
        }
        AlertDialog(
            onDismissRequest = { typing = false },
            title = { Text("Command to send") },
            text = {
                OutlinedTextField(
                    value = text,
                    onValueChange = { text = it },
                    placeholder = { Text("e.g. LT or MK S1 T1:150G") },
                    singleLine = true,
                    keyboardOptions = KeyboardOptions(imeAction = ImeAction.Done),
                    keyboardActions = KeyboardActions(onDone = { done() }),
                    modifier = Modifier.padding(top = 4.dp)
                )
            },
            confirmButton = { TextButton(onClick = done, enabled = text.isNotBlank()) { Text("Save") } },
            dismissButton = { TextButton(onClick = { typing = false }) { Text("Cancel") } }
        )
    }
}
