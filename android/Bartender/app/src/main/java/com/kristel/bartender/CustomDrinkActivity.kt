package com.kristel.bartender

import android.os.Bundle
import android.widget.Toast
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.compose.foundation.background
import androidx.compose.foundation.border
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
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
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
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.kristel.bartender.ui.theme.Bar
import com.kristel.bartender.ui.theme.BartenderTheme
import com.kristel.bartender.ui.theme.Mono
import kotlin.math.roundToInt

/** Build your own drink: shots from the optics plus seconds from the taps, drawn in a glass. */
class CustomDrinkActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        RobotBle.init(this)
        enableEdgeToEdge()
        applyKiosk()
        setContent {
            BartenderTheme {
                CustomDrinkScreen(onBack = { finish() })
            }
        }
    }

    override fun onWindowFocusChanged(hasFocus: Boolean) {
        super.onWindowFocusChanged(hasFocus)
        if (hasFocus) hideSystemBars()
    }
}

/** Mixer +/- step, in display seconds. */
private const val STEP_SEC = 0.5f

/**
 * Mixers are shown in "display seconds" at the average tap speed (about 10 ml a second), so the
 * same number means the same amount on every tap. The robot gets grams and pours each tap for its
 * own real time. Spirits stay whole shots, because an optic pours a full pull.
 */
@Composable
fun CustomDrinkScreen(onBack: () -> Unit) {
    val context = LocalContext.current
    val pour by CustomDrink.pour.collectAsState()
    val stations by StationConfig.map.collectAsState()
    val pourCfg by PourConfig.values.collectAsState()
    val bleState by RobotBle.state.collectAsState()
    val run by RobotSession.run.collectAsState()
    val pending by RobotSession.pending.collectAsState()
    val busy = pending != null || run?.active == true

    // When the pour screen of our drink closes, go back to the menu
    var hadRun by remember { mutableStateOf(false) }
    LaunchedEffect(run) {
        if (run != null) hadRun = true
        else if (hadRun) onBack()
    }

    val stepMl = (STEP_SEC * TapFlow.AVG_G_PER_S).roundToInt()  // 5 ml
    val capacity = pourCfg.capacityMl

    // Only liquids that are loaded somewhere, sorted by where they come from
    val loaded = CustomDrink.POUR_ORDER.mapNotNull { l -> StationConfig.stationFor(l, stations)?.let { l to it } }
    val spirits = loaded.filter { it.second.isOptic }
    val mixers = loaded.filterNot { it.second.isOptic }
    // Ignore anything saved earlier that isn't loaded any more
    val active = pour.filterKeys { l -> loaded.any { it.first == l } }
    val result = DrinkCommand.build(active, stations, pourCfg, "custom drink")
    val plan = result.plan
    val totalMl = plan?.totalMl ?: 0
    val totalShots = active.entries.filter { (l, _) -> spirits.any { it.first == l } }
        .sumOf { (_, ml) -> DrinkCommand.shotsFor(ml, pourCfg) }
    val overfill = totalMl > capacity
    val mixerSec = active.entries.filter { (l, _) -> mixers.any { it.first == l } }
        .sumOf { it.value } / TapFlow.AVG_G_PER_S

    fun setMl(l: Liquid, ml: Int) = CustomDrink.set(pour + (l to ml))

    Box(Modifier.fillMaxSize().background(Bar.Bg)) {
        Row(
            modifier = Modifier
                .fillMaxSize()
                .padding(20.dp),
            horizontalArrangement = Arrangement.spacedBy(24.dp)
        ) {
            // ---------- Left: the glass ----------
            Column(
                modifier = Modifier
                    .weight(0.32f)
                    .fillMaxHeight(),
                horizontalAlignment = Alignment.CenterHorizontally,
                verticalArrangement = Arrangement.spacedBy(10.dp)
            ) {
                Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
                    TextButton(onClick = onBack) { Text("‹ Menu", color = Bar.Accent, style = MaterialTheme.typography.titleMedium) }
                }
                Glass(
                    layers = plan?.let { layersFor(it.steps) } ?: emptyList(),
                    capacityMl = capacity.toFloat(),
                    overfill = overfill,
                    modifier = Modifier.weight(1f)
                )
                Text(
                    when {
                        overfill -> "Over the rim: take some out"
                        totalMl == 0 -> "Add something to your glass"
                        else -> "${(totalMl * 100 / capacity).coerceAtMost(999)}% of your glass"
                    },
                    style = MaterialTheme.typography.titleMedium,
                    color = if (overfill) Bar.Danger else Bar.Ink
                )
                Text(
                    "Poured bottom to top: spirits first, fizzy last",
                    style = MaterialTheme.typography.bodySmall,
                    color = Bar.Muted,
                    textAlign = TextAlign.Center
                )
            }

            // ---------- Right: ingredients ----------
            Column(
                modifier = Modifier
                    .weight(0.68f)
                    .fillMaxHeight()
            ) {
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Text("Make your own", style = MaterialTheme.typography.displaySmall, color = Bar.Ink, modifier = Modifier.weight(1f))
                    TextButton(onClick = { CustomDrink.set(emptyMap()) }, enabled = !busy) {
                        Text("Empty glass", color = Bar.Muted, style = MaterialTheme.typography.titleMedium)
                    }
                }
                Column(
                    modifier = Modifier
                        .weight(1f)
                        .verticalScroll(rememberScrollState()),
                    verticalArrangement = Arrangement.spacedBy(10.dp)
                ) {
                    SectionLabel("Spirits · up to ${CustomDrink.MAX_SHOTS} shots")
                    if (spirits.isEmpty()) Text("Nothing loaded in the optics", color = Bar.Muted)
                    CardGrid(spirits) { (l, _) ->
                        val shots = DrinkCommand.shotsFor(active[l] ?: 0, pourCfg)
                        IngredientCard(
                            liquid = l,
                            value = when (shots) { 0 -> "None"; 1 -> "1 shot"; else -> "$shots shots" },
                            canMinus = shots > 0,
                            canPlus = totalShots < CustomDrink.MAX_SHOTS && totalMl + pourCfg.mlPerShot <= capacity,
                            onMinus = { setMl(l, (shots - 1) * pourCfg.mlPerShot) },
                            onPlus = { setMl(l, (shots + 1) * pourCfg.mlPerShot) },
                        )
                    }
                    SectionLabel("Mixers · seconds of pouring")
                    if (mixers.isEmpty()) Text("Nothing loaded in the taps", color = Bar.Muted)
                    CardGrid(mixers) { (l, _) ->
                        val ml = active[l] ?: 0
                        IngredientCard(
                            liquid = l,
                            value = if (ml == 0) "None" else secondsLabel(ml / TapFlow.AVG_G_PER_S),
                            canMinus = ml > 0,
                            canPlus = totalMl + stepMl <= capacity,
                            onMinus = { setMl(l, (ml - stepMl).coerceAtLeast(0)) },
                            onPlus = { setMl(l, ml + stepMl) },
                        )
                    }
                }

                // ---------- Pour ----------
                Row(
                    verticalAlignment = Alignment.CenterVertically,
                    modifier = Modifier.padding(top = 12.dp)
                ) {
                    Column(Modifier.weight(1f)) {
                        Text(
                            buildString {
                                append(if (totalShots == 1) "1 shot" else "$totalShots shots")
                                append(" + ")
                                append(secondsLabel(mixerSec))
                                append(" of mixer")
                            },
                            style = MaterialTheme.typography.titleMedium,
                            color = Bar.Ink
                        )
                        if (plan == null && totalMl > 0) {
                            Text(result.error ?: "", color = Bar.Danger, style = MaterialTheme.typography.bodySmall)
                        }
                    }
                    Button(
                        onClick = {
                            val p = plan ?: return@Button
                            RobotSession.order(p)?.let { Toast.makeText(context, it, Toast.LENGTH_SHORT).show() }
                        },
                        enabled = plan != null && !overfill && !busy && bleState == RobotBle.State.Connected,
                        shape = RoundedCornerShape(14.dp),
                        colors = ButtonDefaults.buttonColors(containerColor = Bar.Accent, contentColor = Bar.OnAccent),
                        modifier = Modifier.width(260.dp).height(64.dp)
                    ) {
                        Text(
                            when {
                                bleState != RobotBle.State.Connected -> "Robot offline"
                                busy -> "Making a drink…"
                                else -> "Pour my drink"
                            },
                            style = MaterialTheme.typography.titleMedium, fontWeight = FontWeight.Bold
                        )
                    }
                }
            }
        }
        OrderOverlay()
    }
}

@Composable
private fun SectionLabel(text: String) {
    Text(
        text.uppercase(),
        fontFamily = Mono,
        fontSize = 13.sp,
        letterSpacing = 1.5.sp,
        color = Bar.Accent,
        modifier = Modifier.padding(top = 6.dp)
    )
}

/** Two cards per row. */
@Composable
private fun <T> CardGrid(items: List<T>, card: @Composable (T) -> Unit) {
    items.chunked(2).forEach { row ->
        Row(horizontalArrangement = Arrangement.spacedBy(10.dp)) {
            row.forEach { Box(Modifier.weight(1f)) { card(it) } }
            if (row.size == 1) Spacer(Modifier.weight(1f))
        }
    }
}

@Composable
private fun IngredientCard(
    liquid: Liquid,
    value: String,
    canMinus: Boolean,
    canPlus: Boolean,
    onMinus: () -> Unit,
    onPlus: () -> Unit,
) {
    val none = value == "None"
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .clip(RoundedCornerShape(10.dp))
            .border(1.dp, if (none) Bar.Line else Bar.Ink.copy(alpha = 0.5f), RoundedCornerShape(10.dp))
            .background(if (none) Bar.Bg else Bar.Surface)
            .padding(start = 0.dp, end = 10.dp),
        verticalAlignment = Alignment.CenterVertically
    ) {
        // Slot colour strip
        Box(
            Modifier
                .width(10.dp)
                .height(72.dp)
                .background(liquid.color)
        )
        Spacer(Modifier.width(12.dp))
        Column(Modifier.weight(1f)) {
            Text(liquid.label, style = MaterialTheme.typography.titleMedium, color = Bar.Ink)
            Text(value, fontFamily = Mono, fontSize = 18.sp, color = if (none) Bar.Muted else Bar.Ink)
        }
        RoundButton("−", canMinus, onMinus)
        Spacer(Modifier.width(8.dp))
        RoundButton("+", canPlus, onPlus)
    }
}

@Composable
private fun RoundButton(label: String, enabled: Boolean, onClick: () -> Unit) {
    OutlinedButton(
        onClick = onClick,
        enabled = enabled,
        shape = CircleShape,
        contentPadding = androidx.compose.foundation.layout.PaddingValues(0.dp),
        modifier = Modifier.size(52.dp)
    ) { Text(label, color = if (enabled) Bar.Ink else Bar.Line, fontSize = 26.sp) }
}
