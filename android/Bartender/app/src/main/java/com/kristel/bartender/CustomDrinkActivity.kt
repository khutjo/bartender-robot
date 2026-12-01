package com.kristel.bartender

import android.os.Bundle
import android.widget.Toast
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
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
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.OutlinedTextFieldDefaults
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
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.kristel.bartender.ui.theme.BartenderTheme

/** Build your own drink: shots from the optics plus ml from the taps, then pour it. */
class CustomDrinkActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        RobotBle.init(this)
        enableEdgeToEdge()
        hideSystemBars()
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

private val CdPanel = Color(0xCC0A1626)
private val CdAccent = Color(0xFF3FD4FF)
private val CdAmber = Color(0xFFE8A33D)
private val CdDim = Color.White.copy(alpha = 0.6f)

private const val TAP_STEP_ML = 10
private const val TAP_MAX_ML = 300
private const val MAX_SHOTS = 4

@Composable
fun CustomDrinkScreen(onBack: () -> Unit) {
    val context = LocalContext.current
    val pour by CustomDrink.pour.collectAsState()
    val stations by StationConfig.map.collectAsState()
    val pourCfg by PourConfig.values.collectAsState()
    val state by RobotBle.state.collectAsState()

    // Only liquids that are loaded somewhere, sorted by where they come from
    val loaded = CustomDrink.POUR_ORDER.mapNotNull { l -> StationConfig.stationFor(l, stations)?.let { l to it } }
    val fromOptics = loaded.filter { it.second.isOptic }
    val fromTaps = loaded.filterNot { it.second.isOptic }
    // Ignore anything saved earlier that isn't loaded any more
    val active = pour.filterKeys { l -> loaded.any { it.first == l } }
    val result = DrinkCommand.build(active, stations, pourCfg)
    val totalMl = active.entries.sumOf { (l, ml) ->
        val st = StationConfig.stationFor(l, stations)
        if (st != null && st.isOptic) DrinkCommand.shotsFor(ml, pourCfg) * pourCfg.mlPerShot else ml
    }

    fun setMl(l: Liquid, ml: Int) = CustomDrink.set(pour + (l to ml))

    Row(
        modifier = Modifier
            .fillMaxSize()
            .background(Color(0xFF010F20))
            .padding(16.dp),
        horizontalArrangement = Arrangement.spacedBy(12.dp)
    ) {
        // ---------- Optics: shots ----------
        Column(
            modifier = Modifier
                .weight(0.3f)
                .fillMaxHeight()
                .clip(RoundedCornerShape(20.dp))
                .background(CdPanel)
                .verticalScroll(rememberScrollState())
                .padding(14.dp),
            verticalArrangement = Arrangement.spacedBy(8.dp)
        ) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                TextButton(onClick = onBack) { Text("‹ Back", color = CdAccent) }
                Text("Custom drink", color = Color.White, fontSize = 20.sp, fontWeight = FontWeight.Bold)
            }
            Text("Spirits (shots of ${pourCfg.mlPerShot} ml)", color = CdDim, fontSize = 13.sp)
            if (fromOptics.isEmpty()) Text("Nothing loaded in the optics", color = CdDim)
            fromOptics.forEach { (l, st) ->
                val shots = DrinkCommand.shotsFor(active[l] ?: 0, pourCfg)
                AmountRow(
                    title = l.label,
                    subtitle = st.fullLabel,
                    value = when (shots) { 0 -> "None"; 1 -> "Single"; 2 -> "Double"; else -> "$shots shots" },
                    canMinus = shots > 0,
                    canPlus = shots < MAX_SHOTS,
                    onMinus = { setMl(l, (shots - 1) * pourCfg.mlPerShot) },
                    onPlus = { setMl(l, (shots + 1) * pourCfg.mlPerShot) },
                )
            }
        }

        // ---------- Taps: ml ----------
        Column(
            modifier = Modifier
                .weight(0.35f)
                .fillMaxHeight()
                .clip(RoundedCornerShape(20.dp))
                .background(CdPanel)
                .verticalScroll(rememberScrollState())
                .padding(14.dp),
            verticalArrangement = Arrangement.spacedBy(8.dp)
        ) {
            Text("Mixers", color = Color.White, fontSize = 20.sp, fontWeight = FontWeight.Bold,
                modifier = Modifier.padding(top = 10.dp, bottom = 6.dp))
            if (fromTaps.isEmpty()) Text("Nothing loaded in the taps", color = CdDim)
            fromTaps.forEach { (l, st) ->
                val ml = active[l] ?: 0
                AmountRow(
                    title = l.label,
                    subtitle = st.fullLabel,
                    value = if (ml == 0) "None" else "$ml ml",
                    canMinus = ml > 0,
                    canPlus = ml < TAP_MAX_ML,
                    onMinus = { setMl(l, (ml - TAP_STEP_ML).coerceAtLeast(0)) },
                    onPlus = { setMl(l, (ml + TAP_STEP_ML).coerceAtMost(TAP_MAX_ML)) },
                )
            }
        }

        // ---------- Summary and pour ----------
        Column(
            modifier = Modifier
                .weight(0.35f)
                .fillMaxHeight()
                .clip(RoundedCornerShape(20.dp))
                .background(CdPanel)
                .verticalScroll(rememberScrollState())
                .padding(14.dp),
            verticalArrangement = Arrangement.spacedBy(8.dp)
        ) {
            Row(verticalAlignment = Alignment.CenterVertically, modifier = Modifier.padding(top = 10.dp)) {
                Text("Your drink", color = Color.White, fontSize = 20.sp, fontWeight = FontWeight.Bold, modifier = Modifier.weight(1f))
                TextButton(onClick = { CustomDrink.set(emptyMap()) }) { Text("Clear", color = CdDim) }
            }
            Text("About $totalMl ml", color = Color.White, fontSize = 16.sp)
            Text(
                result.command ?: result.error ?: "",
                color = if (result.command != null) CdAmber else Color(0xFFFF8A80),
                fontFamily = FontFamily.Monospace,
                fontSize = 13.sp
            )
            Button(
                onClick = {
                    val cmd = result.command ?: return@Button
                    if (RobotBle.send(cmd)) Toast.makeText(context, "Pouring your drink…", Toast.LENGTH_SHORT).show()
                },
                enabled = result.command != null && state == RobotBle.State.Connected,
                shape = RoundedCornerShape(14.dp),
                colors = ButtonDefaults.buttonColors(containerColor = CdAmber, contentColor = Color(0xFF1A1208)),
                modifier = Modifier.fillMaxWidth().height(56.dp)
            ) {
                Text(
                    if (state == RobotBle.State.Connected) "Pour" else "Not connected",
                    fontSize = 18.sp, fontWeight = FontWeight.Bold
                )
            }
            Text("The robot's button can pour this drink too (Settings › Robot button).", color = CdDim, fontSize = 12.sp)

            Spacer(Modifier.height(8.dp))
            Text("Pour calibration", color = Color.White, fontSize = 15.sp, fontWeight = FontWeight.SemiBold)
            Text("Measure one optic pull. Tap amounts are poured by weight; fine-tune each tap with its offset on System setup.", color = CdDim, fontSize = 12.sp)
            NumberField("ml per optic pull", pourCfg.mlPerShot.toString(), Modifier.fillMaxWidth()) { s ->
                s.toIntOrNull()?.let { PourConfig.set(pourCfg.copy(mlPerShot = it)) }
            }
        }
    }
}


@Composable
private fun AmountRow(
    title: String,
    subtitle: String,
    value: String,
    canMinus: Boolean,
    canPlus: Boolean,
    onMinus: () -> Unit,
    onPlus: () -> Unit,
) {
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .clip(RoundedCornerShape(12.dp))
            .background(Color.White.copy(alpha = 0.07f))
            .padding(horizontal = 12.dp, vertical = 8.dp),
        verticalAlignment = Alignment.CenterVertically
    ) {
        Column(Modifier.weight(1f)) {
            Text(title, color = Color.White, fontSize = 16.sp, fontWeight = FontWeight.SemiBold)
            Text(subtitle, color = CdDim, fontSize = 11.sp)
        }
        RoundButton("−", canMinus, onMinus)
        Text(
            value,
            color = if (value == "None") CdDim else CdAccent,
            fontSize = 15.sp,
            fontWeight = FontWeight.SemiBold,
            modifier = Modifier.width(76.dp).padding(horizontal = 4.dp),
            textAlign = androidx.compose.ui.text.style.TextAlign.Center
        )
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
        modifier = Modifier.size(40.dp)
    ) { Text(label, color = if (enabled) Color.White else CdDim, fontSize = 20.sp) }
}

/** Text box that saves when the number is valid; keeps what was typed while editing. */
@Composable
private fun NumberField(label: String, saved: String, modifier: Modifier = Modifier, onValid: (String) -> Unit) {
    var text by remember { mutableStateOf(saved) }
    OutlinedTextField(
        value = text,
        onValueChange = { text = it; onValid(it) },
        label = { Text(label, fontSize = 12.sp) },
        singleLine = true,
        keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.Decimal),
        textStyle = TextStyle(color = Color.White),
        colors = OutlinedTextFieldDefaults.colors(focusedBorderColor = CdAccent, cursorColor = CdAccent),
        modifier = modifier
    )
}
