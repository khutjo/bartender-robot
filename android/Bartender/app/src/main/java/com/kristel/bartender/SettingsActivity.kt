package com.kristel.bartender

import android.content.Intent
import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.OutlinedTextFieldDefaults
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.kristel.bartender.ui.theme.BartenderTheme

/** Robot settings: connect over Bluetooth (BLE) and send commands by hand. */
class SettingsActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        RobotBle.init(this)
        enableEdgeToEdge()
        hideSystemBars()
        setContent {
            BartenderTheme {
                SettingsScreen(onBack = { finish() })
            }
        }
    }

    override fun onWindowFocusChanged(hasFocus: Boolean) {
        super.onWindowFocusChanged(hasFocus)
        if (hasFocus) hideSystemBars()
    }

    override fun onPause() {
        super.onPause()
        RobotBle.stopScan() // scanning drains battery; the connection itself stays up
    }
}

private val Panel = Color(0xCC0A1626)
private val Accent = Color(0xFF3FD4FF)
private val Amber = Color(0xFFE8A33D)
private val Dim = Color.White.copy(alpha = 0.6f)

/** One-tap commands for the Mega firmware (see BartenderSystem). */
private val QUICK_COMMANDS = listOf(
    "?" to "Help",
    "ST" to "Status",
    "H" to "Home",
    "PR" to "Present",
    "LT" to "LED test",
    "TC" to "Close taps",
    "IDLE" to "Idle",
    "OFF" to "Motors off",
)

@OptIn(ExperimentalLayoutApi::class)
@Composable
fun SettingsScreen(onBack: () -> Unit) {
    val state by RobotBle.state.collectAsState()
    val devices by RobotBle.devices.collectAsState()
    val log by RobotBle.log.collectAsState()
    val connectedName by RobotBle.connectedName.collectAsState()
    var command by remember { mutableStateOf("") }
    val context = LocalContext.current

    val permissionLauncher = rememberLauncherForActivityResult(
        ActivityResultContracts.RequestMultiplePermissions()
    ) { granted -> if (granted.values.all { it }) RobotBle.startScan() }

    fun scan() {
        if (RobotBle.hasPermissions()) RobotBle.startScan()
        else permissionLauncher.launch(RobotBle.requiredPermissions)
    }

    fun sendTyped() {
        if (RobotBle.send(command)) command = ""
    }

    Box(
        modifier = Modifier
            .fillMaxSize()
            .background(Color(0xFF010F20))
    ) {
        Row(
            modifier = Modifier
                .fillMaxSize()
                .padding(16.dp),
            horizontalArrangement = Arrangement.spacedBy(16.dp)
        ) {
            // ---------- Left: connection ----------
            Column(
                modifier = Modifier
                    .weight(0.4f)
                    .fillMaxHeight()
                    .clip(RoundedCornerShape(20.dp))
                    .background(Panel)
                    .padding(16.dp),
                verticalArrangement = Arrangement.spacedBy(10.dp)
            ) {
                Row(verticalAlignment = Alignment.CenterVertically) {
                    TextButton(onClick = onBack) { Text("‹ Back", color = Accent) }
                    Spacer(Modifier.width(4.dp))
                    Text("Robot connection", color = Color.White, fontSize = 20.sp, fontWeight = FontWeight.Bold)
                }
                StatusRow(state, connectedName)
                OutlinedButton(
                    onClick = { context.startActivity(Intent(context, SystemSetupActivity::class.java)) },
                    modifier = Modifier.fillMaxWidth()
                ) { Text("System setup: liquids in each optic and tap", color = Color.White) }
                OutlinedButton(
                    onClick = { context.startActivity(Intent(context, ButtonSettingsActivity::class.java)) },
                    modifier = Modifier.fillMaxWidth()
                ) { Text("Robot button: single, double, triple press", color = Color.White) }

                when (state) {
                    RobotBle.State.Connected -> OutlinedButton(
                        onClick = { RobotBle.disconnect() },
                        modifier = Modifier.fillMaxWidth()
                    ) { Text("Disconnect", color = Color.White) }

                    RobotBle.State.Scanning -> OutlinedButton(
                        onClick = { RobotBle.stopScan() },
                        modifier = Modifier.fillMaxWidth()
                    ) { Text("Stop scanning", color = Color.White) }

                    RobotBle.State.Connecting -> OutlinedButton(
                        onClick = { RobotBle.disconnect() },
                        modifier = Modifier.fillMaxWidth()
                    ) { Text("Cancel", color = Color.White) }

                    RobotBle.State.Disconnected -> Button(
                        onClick = { scan() },
                        colors = ButtonDefaults.buttonColors(containerColor = Accent, contentColor = Color(0xFF01202C)),
                        modifier = Modifier.fillMaxWidth()
                    ) { Text("Scan for robot", fontWeight = FontWeight.Bold) }
                }

                if (state != RobotBle.State.Connected) {
                    Text(
                        if (devices.isEmpty()) "Tap Scan, then pick your robot (it shows up as \"${RobotBle.ROBOT_NAME_PREFIX}…\")."
                        else "Tap a device to connect",
                        color = Dim, fontSize = 13.sp
                    )
                    LazyColumn(
                        modifier = Modifier.weight(1f),
                        verticalArrangement = Arrangement.spacedBy(6.dp)
                    ) {
                        items(devices, key = { it.address }) { d ->
                            val isRobot = d.name.startsWith(RobotBle.ROBOT_NAME_PREFIX, ignoreCase = true)
                            Row(
                                modifier = Modifier
                                    .fillMaxWidth()
                                    .clip(RoundedCornerShape(12.dp))
                                    .background(Color.White.copy(alpha = if (isRobot) 0.14f else 0.06f))
                                    .clickable(enabled = state != RobotBle.State.Connecting) { RobotBle.connect(d) }
                                    .padding(horizontal = 12.dp, vertical = 10.dp),
                                verticalAlignment = Alignment.CenterVertically
                            ) {
                                Column(Modifier.weight(1f)) {
                                    Text(d.name, color = if (isRobot) Accent else Color.White, fontWeight = FontWeight.SemiBold)
                                    Text(d.address, color = Dim, fontSize = 12.sp)
                                }
                                Text("${d.rssi} dBm", color = Dim, fontSize = 12.sp)
                            }
                        }
                    }
                } else {
                    Spacer(Modifier.weight(1f))
                }
            }

            // ---------- Right: commands and log ----------
            Column(
                modifier = Modifier
                    .weight(0.6f)
                    .fillMaxHeight()
                    .clip(RoundedCornerShape(20.dp))
                    .background(Panel)
                    .padding(16.dp),
                verticalArrangement = Arrangement.spacedBy(10.dp)
            ) {
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Text("Commands", color = Color.White, fontSize = 20.sp, fontWeight = FontWeight.Bold, modifier = Modifier.weight(1f))
                    Button(
                        onClick = { RobotBle.send("X") },
                        enabled = state == RobotBle.State.Connected,
                        colors = ButtonDefaults.buttonColors(containerColor = Color(0xFFD7263D), contentColor = Color.White)
                    ) { Text("STOP", fontWeight = FontWeight.Bold) }
                }
                FlowRow(
                    horizontalArrangement = Arrangement.spacedBy(8.dp),
                    verticalArrangement = Arrangement.spacedBy(8.dp)
                ) {
                    QUICK_COMMANDS.forEach { (cmd, label) ->
                        OutlinedButton(
                            onClick = { RobotBle.send(cmd) },
                            enabled = state == RobotBle.State.Connected
                        ) { Text(label, color = if (state == RobotBle.State.Connected) Color.White else Dim) }
                    }
                }
                Row(verticalAlignment = Alignment.CenterVertically) {
                    OutlinedTextField(
                        value = command,
                        onValueChange = { command = it },
                        placeholder = { Text("Type a command, e.g. MK S1 T2", color = Dim) },
                        singleLine = true,
                        keyboardOptions = KeyboardOptions(imeAction = ImeAction.Send),
                        keyboardActions = KeyboardActions(onSend = { sendTyped() }),
                        textStyle = TextStyle(color = Color.White, fontFamily = FontFamily.Monospace),
                        colors = OutlinedTextFieldDefaults.colors(focusedBorderColor = Accent, cursorColor = Accent),
                        modifier = Modifier.weight(1f)
                    )
                    Spacer(Modifier.width(8.dp))
                    Button(
                        onClick = { sendTyped() },
                        enabled = state == RobotBle.State.Connected && command.isNotBlank(),
                        colors = ButtonDefaults.buttonColors(containerColor = Amber, contentColor = Color(0xFF1A1208))
                    ) { Text("Send", fontWeight = FontWeight.Bold) }
                }
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Text("Log", color = Dim, fontSize = 13.sp, modifier = Modifier.weight(1f))
                    TextButton(onClick = { RobotBle.clearLog() }) { Text("Clear", color = Dim) }
                }
                LogView(log, Modifier.weight(1f))
            }
        }
    }
}

@Composable
private fun StatusRow(state: RobotBle.State, name: String?) {
    val (color, text) = when (state) {
        RobotBle.State.Connected -> Color(0xFF3DDC84) to "Connected to ${name ?: "robot"}"
        RobotBle.State.Connecting -> Amber to "Connecting to ${name ?: "robot"}…"
        RobotBle.State.Scanning -> Accent to "Scanning…"
        RobotBle.State.Disconnected -> Color(0xFF8A96A3) to "Not connected"
    }
    Row(verticalAlignment = Alignment.CenterVertically) {
        Box(Modifier.size(10.dp).clip(CircleShape).background(color))
        Spacer(Modifier.width(8.dp))
        Text(text, color = Color.White)
    }
}

@Composable
private fun LogView(log: List<RobotBle.LogLine>, modifier: Modifier = Modifier) {
    val listState = rememberLazyListState()
    LaunchedEffect(log.size) { if (log.isNotEmpty()) listState.animateScrollToItem(log.lastIndex) }
    LazyColumn(
        state = listState,
        modifier = modifier
            .fillMaxWidth()
            .clip(RoundedCornerShape(12.dp))
            .background(Color.Black.copy(alpha = 0.5f))
            .padding(10.dp)
    ) {
        items(log) { line ->
            val color = when (line.dir) {
                '>' -> Amber
                '<' -> Color(0xFFBFEFFF)
                else -> Dim
            }
            Text(
                "${line.time}  ${line.dir} ${line.text}",
                color = color,
                fontFamily = FontFamily.Monospace,
                fontSize = 12.sp
            )
        }
    }
}
