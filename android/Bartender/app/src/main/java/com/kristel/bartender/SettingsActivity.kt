package com.kristel.bartender

import android.content.Intent
import android.net.Uri
import android.os.Bundle
import android.os.PowerManager
import android.provider.Settings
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
import com.kristel.bartender.ui.theme.Bar
import com.kristel.bartender.ui.theme.BartenderTheme

/** Robot settings: connect over Bluetooth (BLE) and send commands by hand. */
class SettingsActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        RobotBle.init(this)
        enableEdgeToEdge()
        applyKiosk()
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

private val Panel = Bar.Surface
private val Accent = Bar.Accent
private val Amber = Bar.Warn
private val Dim = Bar.Muted

/** One-tap commands for the Mega firmware (see BartenderSystem). */
private val QUICK_COMMANDS = listOf(
    "?" to "Help",
    "ST" to "Status",
    "H" to "Home",
    "PR" to "Present",
    "LT" to "LED test",
    "TC" to "Close taps",
    "DEMO" to "Demo show",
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
            .background(Bar.Bg)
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
                    Text("Robot connection", color = Bar.Ink, fontSize = 20.sp, fontWeight = FontWeight.Bold)
                }
                StatusRow(state, connectedName)
                OutlinedButton(
                    onClick = { context.startActivity(Intent(context, SystemSetupActivity::class.java)) },
                    modifier = Modifier.fillMaxWidth()
                ) { Text("System setup: liquids in each optic and tap", color = Bar.Ink) }
                OutlinedButton(
                    onClick = { context.startActivity(Intent(context, GlassSetupActivity::class.java)) },
                    modifier = Modifier.fillMaxWidth()
                ) { Text("Glass setup: measure the event glass", color = Bar.Ink) }
                KioskTools()

                when (state) {
                    RobotBle.State.Connected -> OutlinedButton(
                        onClick = { RobotBle.disconnect() },
                        modifier = Modifier.fillMaxWidth()
                    ) { Text("Disconnect", color = Bar.Ink) }

                    RobotBle.State.Scanning -> OutlinedButton(
                        onClick = { RobotBle.stopScan() },
                        modifier = Modifier.fillMaxWidth()
                    ) { Text("Stop scanning", color = Bar.Ink) }

                    RobotBle.State.Connecting -> OutlinedButton(
                        onClick = { RobotBle.disconnect() },
                        modifier = Modifier.fillMaxWidth()
                    ) { Text("Cancel", color = Bar.Ink) }

                    RobotBle.State.Disconnected -> Button(
                        onClick = { scan() },
                        colors = ButtonDefaults.buttonColors(containerColor = Accent, contentColor = Bar.OnAccent),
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
                                    .background(if (isRobot) Bar.Accent.copy(alpha = 0.12f) else Bar.Bg)
                                    .clickable(enabled = state != RobotBle.State.Connecting) { RobotBle.connect(d) }
                                    .padding(horizontal = 12.dp, vertical = 10.dp),
                                verticalAlignment = Alignment.CenterVertically
                            ) {
                                Column(Modifier.weight(1f)) {
                                    Text(d.name, color = if (isRobot) Accent else Bar.Ink, fontWeight = FontWeight.SemiBold)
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
                    Text("Commands", color = Bar.Ink, fontSize = 20.sp, fontWeight = FontWeight.Bold, modifier = Modifier.weight(1f))
                    Button(
                        onClick = { RobotBle.send("X") },
                        enabled = state == RobotBle.State.Connected,
                        colors = ButtonDefaults.buttonColors(containerColor = Bar.Danger, contentColor = Bar.OnAccent)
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
                        ) { Text(label, color = if (state == RobotBle.State.Connected) Bar.Ink else Dim) }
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
                        textStyle = TextStyle(color = Bar.Ink, fontFamily = FontFamily.Monospace),
                        colors = OutlinedTextFieldDefaults.colors(focusedBorderColor = Accent, cursorColor = Accent),
                        modifier = Modifier.weight(1f)
                    )
                    Spacer(Modifier.width(8.dp))
                    Button(
                        onClick = { sendTyped() },
                        enabled = state == RobotBle.State.Connected && command.isNotBlank(),
                        colors = ButtonDefaults.buttonColors(containerColor = Accent, contentColor = Bar.OnAccent)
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
        RobotBle.State.Connected -> Bar.Good to "Connected to ${name ?: "robot"}"
        RobotBle.State.Connecting -> Amber to "Connecting to ${name ?: "robot"}…"
        RobotBle.State.Scanning -> Accent to "Scanning…"
        RobotBle.State.Disconnected -> Bar.Danger to "Not connected"
    }
    Row(verticalAlignment = Alignment.CenterVertically) {
        Box(Modifier.size(10.dp).clip(CircleShape).background(color))
        Spacer(Modifier.width(8.dp))
        Text(text, color = Bar.Ink)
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
            .background(Bar.Bg)
            .padding(10.dp)
    ) {
        items(log) { line ->
            val color = when (line.dir) {
                '>' -> Bar.Accent
                '<' -> Bar.Ink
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

/** Kiosk helpers: battery exemption (keeps Bluetooth alive) and unlocking Make Drink if it ever sticks. */
@Composable
private fun KioskTools() {
    val context = LocalContext.current
    val pm = context.getSystemService(PowerManager::class.java)
    val exempt = pm?.isIgnoringBatteryOptimizations(context.packageName) == true
    if (!exempt) {
        OutlinedButton(
            onClick = {
                context.startActivity(
                    Intent(Settings.ACTION_REQUEST_IGNORE_BATTERY_OPTIMIZATIONS, Uri.parse("package:" + context.packageName))
                )
            },
            modifier = Modifier.fillMaxWidth()
        ) { Text("Keep Bluetooth on: allow battery exemption", color = Bar.Ink) }
    }
    OutlinedButton(
        onClick = { RobotSession.reset() },
        modifier = Modifier.fillMaxWidth()
    ) { Text("Unlock Make Drink (if stuck)", color = Bar.Ink) }
}
