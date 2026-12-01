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
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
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
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.kristel.bartender.ui.theme.BartenderTheme

/** Choose which liquid is loaded in each optic and dispenser tap. */
class SystemSetupActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        StationConfig.init(this)
        PourConfig.init(this)
        enableEdgeToEdge()
        hideSystemBars()
        setContent {
            BartenderTheme {
                SystemSetupScreen(onBack = { finish() })
            }
        }
    }

    override fun onWindowFocusChanged(hasFocus: Boolean) {
        super.onWindowFocusChanged(hasFocus)
        if (hasFocus) hideSystemBars()
    }
}

private val SetupPanel = Color(0xCC0A1626)
private val SetupAccent = Color(0xFF3FD4FF)
private val SetupAmber = Color(0xFFE8A33D)
private val SetupDim = Color.White.copy(alpha = 0.6f)

@Composable
fun SystemSetupScreen(onBack: () -> Unit) {
    val map by StationConfig.map.collectAsState()
    val pourCfg by PourConfig.values.collectAsState()
    val groups = Station.entries.groupBy { it.group }
    val available = DRINKS.count { StationConfig.missingFor(it, map).isEmpty() }
    val loaded = map.values.filterNotNull().toSet()
    val unloaded = Liquid.entries.filter { it !in loaded }
    val duplicates = map.values.filterNotNull().groupingBy { it }.eachCount().filter { it.value > 1 }.keys

    Column(
        modifier = Modifier
            .fillMaxSize()
            .background(Color(0xFF010F20))
            .padding(16.dp),
        verticalArrangement = Arrangement.spacedBy(12.dp)
    ) {
        // Header
        Row(verticalAlignment = Alignment.CenterVertically) {
            TextButton(onClick = onBack) { Text("‹ Back", color = SetupAccent) }
            Text("System setup", color = Color.White, fontSize = 22.sp, fontWeight = FontWeight.Bold)
            Spacer(Modifier.width(16.dp))
            Text(
                "$available of ${DRINKS.size} drinks can be made",
                color = if (available == DRINKS.size) Color(0xFF3DDC84) else SetupAmber,
                modifier = Modifier.weight(1f)
            )
            TextButton(onClick = { StationConfig.resetToDefaults() }) { Text("Reset to defaults", color = SetupDim) }
        }

        // One column per part of the robot
        Row(
            modifier = Modifier.weight(1f),
            horizontalArrangement = Arrangement.spacedBy(12.dp)
        ) {
            groups.forEach { (group, stations) ->
                Column(
                    modifier = Modifier
                        .weight(1f)
                        .fillMaxHeight()
                        .clip(RoundedCornerShape(20.dp))
                        .background(SetupPanel)
                        .verticalScroll(rememberScrollState())
                        .padding(14.dp),
                    verticalArrangement = Arrangement.spacedBy(10.dp)
                ) {
                    Text(group, color = Color.White, fontSize = 18.sp, fontWeight = FontWeight.Bold)
                    Text(
                        if (group == "Optics") "Servo optics, for spirits"
                        else "Gravity taps, for mixers. Offset adds grams to every pour from that tap.",
                        color = SetupDim, fontSize = 12.sp
                    )
                    stations.forEach { st ->
                        StationPicker(
                            station = st,
                            liquid = map[st],
                            isDuplicate = map[st] in duplicates,
                            onPick = { StationConfig.set(st, it) }
                        )
                        if (!st.isOptic) {
                            TapOffsetRow(
                                grams = pourCfg.offset(st),
                                onChange = { PourConfig.setTapOffset(st, it) }
                            )
                        }
                    }
                }
            }
        }

        // Footer warnings
        val notes = buildList {
            if (unloaded.isNotEmpty()) add("Not loaded: " + unloaded.joinToString { it.label })
            if (duplicates.isNotEmpty()) add("In two places: " + duplicates.joinToString { it.label } + " (the first one is used)")
        }
        if (notes.isNotEmpty()) {
            Text(notes.joinToString("   ·   "), color = SetupAmber, fontSize = 13.sp)
        }
    }
}

@Composable
private fun StationPicker(station: Station, liquid: Liquid?, isDuplicate: Boolean, onPick: (Liquid?) -> Unit) {
    var open by remember { mutableStateOf(false) }
    Box {
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .clip(RoundedCornerShape(12.dp))
                .background(Color.White.copy(alpha = 0.07f))
                .border(
                    1.dp,
                    if (isDuplicate) SetupAmber else Color.White.copy(alpha = 0.12f),
                    RoundedCornerShape(12.dp)
                )
                .clickable { open = true }
                .padding(horizontal = 12.dp, vertical = 12.dp),
            verticalAlignment = Alignment.CenterVertically
        ) {
            Column(Modifier.weight(1f)) {
                Text("${station.label}  (${station.code})", color = SetupDim, fontSize = 12.sp)
                Text(
                    liquid?.label ?: "Empty",
                    color = if (liquid == null) SetupDim else Color.White,
                    fontSize = 17.sp,
                    fontWeight = FontWeight.SemiBold
                )
            }
            Text("▾", color = SetupAccent, fontSize = 18.sp)
        }
        DropdownMenu(expanded = open, onDismissRequest = { open = false }) {
            // Spirits first for optics, mixers first for taps
            val ordered = Liquid.entries.sortedByDescending { it.isSpirit == station.name.startsWith("S") }
            ordered.forEach { l ->
                DropdownMenuItem(
                    text = { Text(l.label + if (l == liquid) "  ✓" else "") },
                    onClick = { onPick(l); open = false }
                )
            }
            DropdownMenuItem(
                text = { Text("Empty" + if (liquid == null) "  ✓" else "") },
                onClick = { onPick(null); open = false }
            )
        }
    }
}

/** Per-tap correction: grams added to (or taken off) every pour from this tap. */
@Composable
private fun TapOffsetRow(grams: Int, onChange: (Int) -> Unit) {
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .padding(start = 8.dp),
        verticalAlignment = Alignment.CenterVertically
    ) {
        Text("Flow offset", color = SetupDim, fontSize = 13.sp, modifier = Modifier.weight(1f))
        TextButton(
            onClick = { onChange(grams - 1) },
            enabled = grams > PourConfig.MIN_OFFSET_G
        ) { Text("−", color = SetupAccent, fontSize = 20.sp) }
        Text(
            (if (grams > 0) "+" else "") + "$grams g",
            color = if (grams == 0) SetupDim else SetupAmber,
            fontSize = 15.sp,
            fontWeight = FontWeight.SemiBold,
            modifier = Modifier.width(56.dp),
            textAlign = androidx.compose.ui.text.style.TextAlign.Center
        )
        TextButton(
            onClick = { onChange(grams + 1) },
            enabled = grams < PourConfig.MAX_OFFSET_G
        ) { Text("+", color = SetupAccent, fontSize = 20.sp) }
        if (grams != 0) {
            TextButton(onClick = { onChange(0) }) { Text("Reset", color = SetupDim, fontSize = 12.sp) }
        }
    }
}
