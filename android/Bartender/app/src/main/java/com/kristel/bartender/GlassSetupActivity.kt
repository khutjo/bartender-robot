package com.kristel.bartender

import android.os.Bundle
import android.widget.Toast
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
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateListOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.kristel.bartender.ui.theme.Bar
import com.kristel.bartender.ui.theme.BartenderTheme
import com.kristel.bartender.ui.theme.Mono
import kotlin.math.roundToInt

/**
 * First-glass setup: measure how much the event's glass holds with ice.
 * For each of three taps the robot pours until kk presses the front button ("EVENT SKIP T5 2310"),
 * and the hold time becomes ml with that tap's flow. The average is saved as the glass size,
 * and every drink's mixers are scaled to it.
 */
class GlassSetupActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        RobotBle.init(this)
        enableEdgeToEdge()
        applyKiosk()
        setContent {
            BartenderTheme {
                GlassSetupScreen(onBack = { finish() })
            }
        }
    }

    override fun onWindowFocusChanged(hasFocus: Boolean) {
        super.onWindowFocusChanged(hasFocus)
        if (hasFocus) hideSystemBars()
    }
}

/** Longest the robot pours in one test: about 600 ml, at most the firmware's 60 s limit. */
private const val TEST_MAX_ML = 600f
private const val TEST_MAX_MS = 60_000L

/** One test pour and what came of it. */
private data class Measure(val station: Station, val ml: Int? = null, val note: String? = null)

@Composable
fun GlassSetupScreen(onBack: () -> Unit) {
    val context = LocalContext.current
    val stations by StationConfig.map.collectAsState()
    val pourCfg by PourConfig.values.collectAsState()
    val run by RobotSession.run.collectAsState()
    val bleState by RobotBle.state.collectAsState()

    // Defaults (kk, 1 Dec): orange juice and cranberry on dispenser 2, any tap on dispenser 1
    val measures = remember {
        mutableStateListOf(
            Measure(StationConfig.stationFor(Liquid.ORANGE_JUICE, stations)?.takeIf { !it.isOptic } ?: Station.T5),
            Measure(StationConfig.stationFor(Liquid.CRANBERRY, stations)?.takeIf { !it.isOptic } ?: Station.T4),
            Measure(Station.T1),
        )
    }
    var testing by remember { mutableStateOf(-1) }   // index being poured

    // Pick up the result of the test pour when the robot reports the end
    LaunchedEffect(run) {
        val r = run ?: return@LaunchedEffect
        if (r.kind != RobotSession.Kind.GLASS_TEST || testing < 0 || r.active) return@LaunchedEffect
        val i = testing
        val st = measures[i].station
        val held = r.skipped[0]
        measures[i] = when {
            r.outcome == RobotSession.Outcome.ABORTED -> measures[i].copy(ml = null, note = "Aborted (long press)")
            held != null -> measures[i].copy(ml = TapFlow.gramsFor(st, held).roundToInt(), note = "Full after ${secondsLabel(held / 1000f)}")
            r.outcome == RobotSession.Outcome.DONE -> measures[i].copy(ml = null, note = "No button press, so the pour ran to the limit. Try again.")
            else -> measures[i].copy(ml = null, note = r.message ?: "Stopped")
        }
        testing = -1
        RobotSession.dismiss()
    }

    val results = measures.mapNotNull { it.ml }
    val average = if (results.isEmpty()) 0 else results.average().roundToInt()
    val busy = run?.active == true

    fun startTest(i: Int) {
        val st = measures[i].station
        val ms = (((TEST_MAX_ML) / TapFlow.rate(st)) * 1000f).toLong().coerceAtMost(TEST_MAX_MS)
        val plan = DrinkPlan("glass test", listOf(PourStep(stations[st] ?: Liquid.TONIC, st, TEST_MAX_ML.toInt(), "${st.code}:$ms")), pourCfg.capacityMl)
        val err = RobotSession.order(plan, RobotSession.Kind.GLASS_TEST)
        if (err != null) Toast.makeText(context, err, Toast.LENGTH_SHORT).show()
        else {
            testing = i
            measures[i] = measures[i].copy(ml = null, note = null)
        }
    }

    Column(
        modifier = Modifier
            .fillMaxSize()
            .background(Bar.Bg)
            .padding(20.dp),
        verticalArrangement = Arrangement.spacedBy(14.dp)
    ) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            TextButton(onClick = onBack, enabled = !busy) { Text("‹ Back", color = Bar.Accent, style = MaterialTheme.typography.titleMedium) }
            Text("Glass setup", style = MaterialTheme.typography.headlineMedium, color = Bar.Ink, modifier = Modifier.weight(1f))
            Text(
                if (pourCfg.glassMl > 0) "Saved glass: ${pourCfg.glassMl} ml" else "Saved glass: the test glass (recipes as written)",
                style = MaterialTheme.typography.bodyLarge, color = Bar.Muted
            )
        }
        Text(
            "Measure the event's glass once before service. For each tap: put an empty event glass full of ice " +
                "at the front of the robot and press Pour. The robot takes it to the tap and pours. " +
                "Press the robot's button when the glass is full. (Hold it 1.5 s to abort.)",
            style = MaterialTheme.typography.bodyLarge, color = Bar.Ink
        )

        Row(Modifier.weight(1f), horizontalArrangement = Arrangement.spacedBy(14.dp)) {
            measures.forEachIndexed { i, m ->
                Column(
                    modifier = Modifier
                        .weight(1f)
                        .fillMaxHeight()
                        .clip(RoundedCornerShape(14.dp))
                        .border(1.dp, if (testing == i) Bar.Accent else Bar.Line, RoundedCornerShape(14.dp))
                        .background(Bar.Surface)
                        .padding(16.dp),
                    verticalArrangement = Arrangement.spacedBy(10.dp)
                ) {
                    Text("Glass ${i + 1}", fontFamily = Mono, fontSize = 13.sp, color = Bar.Accent)
                    TapPicker(m.station, stations, enabled = !busy) { st -> measures[i] = Measure(st) }
                    when {
                        testing == i -> Text("Pouring… press the robot's button when the glass is full",
                            style = MaterialTheme.typography.titleMedium, color = Bar.Accent)
                        m.ml != null -> Text("${m.ml} ml", fontFamily = Mono, fontSize = 34.sp, color = Bar.Ink)
                        else -> Text("Not measured", style = MaterialTheme.typography.bodyLarge, color = Bar.Muted)
                    }
                    m.note?.let { Text(it, style = MaterialTheme.typography.bodyMedium, color = if (m.ml == null) Bar.Warn else Bar.Muted) }
                    Spacer(Modifier.weight(1f))
                    Button(
                        onClick = { startTest(i) },
                        enabled = !busy && bleState == RobotBle.State.Connected,
                        colors = ButtonDefaults.buttonColors(containerColor = Bar.Accent, contentColor = Bar.OnAccent),
                        modifier = Modifier.fillMaxWidth().height(56.dp)
                    ) { Text(if (m.ml == null) "Pour" else "Pour again", style = MaterialTheme.typography.titleMedium) }
                }
            }
        }

        // Result and save
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(12.dp)) {
            Column(Modifier.weight(1f)) {
                Text(
                    if (average > 0) "This glass holds about $average ml with ice" else "Measure at least one glass",
                    style = MaterialTheme.typography.titleLarge, color = Bar.Ink
                )
                if (average > 0) {
                    val scale = PourConfig.Values(pourCfg.mlPerShot, glassMl = average).mixerScale
                    Text(
                        "Large fills it (one shot + mixers ×${"%.2f".format(scale)}). Medium is 75% of the mixer, small 50%.",
                        style = MaterialTheme.typography.bodyMedium, color = Bar.Muted
                    )
                }
            }
            OutlinedButton(
                onClick = { PourConfig.setGlassMl(0) },
                modifier = Modifier.height(56.dp)
            ) { Text("Use the test glass", color = Bar.Ink) }
            Button(
                onClick = {
                    PourConfig.setGlassMl(average)
                    Toast.makeText(context, "Glass saved: $average ml", Toast.LENGTH_SHORT).show()
                },
                enabled = average > 0 && !busy,
                colors = ButtonDefaults.buttonColors(containerColor = Bar.Accent, contentColor = Bar.OnAccent),
                modifier = Modifier.height(56.dp)
            ) { Text("Save $average ml", style = MaterialTheme.typography.titleMedium) }
        }
        // Fine-tune by hand
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            Text("Adjust the saved glass:", style = MaterialTheme.typography.bodyMedium, color = Bar.Muted)
            listOf(-20, -10, 10, 20).forEach { d ->
                OutlinedButton(
                    onClick = { PourConfig.setGlassMl(pourCfg.capacityMl + d) },
                ) { Text((if (d > 0) "+" else "") + "$d ml", color = Bar.Ink) }
            }
        }
    }
}

/** Choose which tap a test glass uses. */
@Composable
private fun TapPicker(station: Station, map: Map<Station, Liquid?>, enabled: Boolean, onPick: (Station) -> Unit) {
    var open by remember { mutableStateOf(false) }
    Box {
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .clip(RoundedCornerShape(10.dp))
                .border(1.dp, Bar.Line, RoundedCornerShape(10.dp))
                .background(Bar.Bg)
                .clickable(enabled = enabled) { open = true }
                .padding(12.dp),
            verticalAlignment = Alignment.CenterVertically
        ) {
            Box(
                Modifier
                    .width(14.dp)
                    .height(14.dp)
                    .clip(RoundedCornerShape(3.dp))
                    .background(map[station]?.color ?: Bar.Line)
            )
            Spacer(Modifier.width(10.dp))
            Column(Modifier.weight(1f)) {
                Text(map[station]?.label ?: "Empty", style = MaterialTheme.typography.titleMedium, color = Bar.Ink)
                Text(station.fullLabel, style = MaterialTheme.typography.bodySmall, color = Bar.Muted)
            }
            Text("▾", color = Bar.Accent, fontSize = 18.sp)
        }
        DropdownMenu(expanded = open, onDismissRequest = { open = false }) {
            Station.entries.filterNot { it.isOptic }.forEach { st ->
                DropdownMenuItem(
                    text = { Text("${st.fullLabel}: ${map[st]?.label ?: "Empty"}") },
                    onClick = { onPick(st); open = false }
                )
            }
        }
    }
}
