package com.kristel.bartender

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.interaction.MutableInteractionSource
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
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableLongStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.kristel.bartender.ui.theme.Bar
import com.kristel.bartender.ui.theme.Mono
import kotlinx.coroutines.delay
import kotlin.math.roundToInt

/** Rough time for the gantry to reach the next station, for the pour animation. */
private const val MOVE_EST_MS = 2500L

/** How long "Your drink is ready" stays up before the menu comes back. */
private const val DONE_SHOW_MS = 8000L

/**
 * Everything that sits on top of the menu while an order runs: stopping the demo show,
 * the "put a glass with ice" reminder, and the full-screen pour screen.
 * Put it last inside the screen's root Box.
 */
@Composable
fun OrderOverlay() {
    val pending by RobotSession.pending.collectAsState()
    val run by RobotSession.run.collectAsState()
    val p = pending
    val r = run
    when {
        p != null && p.stoppingDemo -> Scrim {
            Card {
                Text("Stopping the light show…", style = MaterialTheme.typography.headlineSmall, color = Bar.Ink)
                Text(
                    "The robot finishes its move and parks, then your drink starts.",
                    style = MaterialTheme.typography.bodyLarge, color = Bar.Muted,
                )
                OutlinedButton(onClick = { RobotSession.cancelOrder() }, modifier = Modifier.fillMaxWidth().height(56.dp)) {
                    Text("Cancel order", color = Bar.Ink)
                }
            }
        }
        p != null -> Scrim {
            Card {
                Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(20.dp)) {
                    Glass(emptyList(), capacityMl = 1f, modifier = Modifier.width(90.dp))
                    Column(verticalArrangement = Arrangement.spacedBy(8.dp), modifier = Modifier.weight(1f)) {
                        Text("Put a glass with ice under the robot", style = MaterialTheme.typography.headlineSmall, color = Bar.Ink)
                        Text(
                            "Place it on the holder at the front, then press Continue to make your ${p.plan.name}.",
                            style = MaterialTheme.typography.bodyLarge, color = Bar.Muted,
                        )
                    }
                }
                Row(horizontalArrangement = Arrangement.spacedBy(12.dp)) {
                    OutlinedButton(
                        onClick = { RobotSession.cancelOrder() },
                        modifier = Modifier.weight(1f).height(60.dp),
                    ) { Text("Cancel", color = Bar.Ink, style = MaterialTheme.typography.titleMedium) }
                    Button(
                        onClick = { RobotSession.confirmGlass() },
                        colors = ButtonDefaults.buttonColors(containerColor = Bar.Accent, contentColor = Bar.OnAccent),
                        modifier = Modifier.weight(2f).height(60.dp),
                    ) { Text("Continue", style = MaterialTheme.typography.titleMedium) }
                }
            }
        }
        r != null && r.kind == RobotSession.Kind.DRINK -> PourScreen(r)
    }
}

@Composable
private fun Scrim(content: @Composable () -> Unit) {
    Box(
        modifier = Modifier
            .fillMaxSize()
            .background(Bar.Scrim)
            // Swallow touches so the menu underneath can't be used
            .clickable(interactionSource = remember { MutableInteractionSource() }, indication = null) {},
        contentAlignment = Alignment.Center,
    ) { content() }
}

@Composable
private fun Card(content: @Composable () -> Unit) {
    Column(
        modifier = Modifier
            .widthIn(max = 620.dp)
            .padding(24.dp)
            .clip(RoundedCornerShape(20.dp))
            .background(Bar.Bg)
            .padding(28.dp),
        verticalArrangement = Arrangement.spacedBy(20.dp),
    ) { content() }
}

/** Full-screen pour: the glass fills band by band as the robot reports each step. */
@Composable
private fun PourScreen(run: RobotSession.Run) {
    var now by remember { mutableLongStateOf(RobotSession.now()) }
    LaunchedEffect(run.active) {
        while (true) {
            now = RobotSession.now()
            delay(50)
        }
    }
    // Close "ready" by itself after a while
    LaunchedEffect(run.outcome) {
        if (run.outcome != null) {
            delay(DONE_SHOW_MS)
            RobotSession.dismiss()
        }
    }

    val steps = run.plan.steps
    // Fill of each step 0..1
    val fills = steps.indices.map { i ->
        val skipped = run.skipped[i]
        when {
            run.outcome == RobotSession.Outcome.DONE -> 1f
            i < run.step -> 1f
            i > run.step -> 0f
            skipped != null -> 1f
            else -> {
                val pourMs = if (run.stepMs > 0) run.stepMs else steps[i].expectedMs
                ((now - run.stepStartedAt - MOVE_EST_MS).toFloat() / pourMs).coerceIn(0f, 1f)
            }
        }
    }
    // A step cut short by the button shows the part that was actually poured
    val layers = steps.mapIndexed { i, s ->
        val skipped = run.skipped[i]
        val ml = if (skipped != null) {
            if (s.station.isOptic) s.ml.toFloat() else TapFlow.gramsFor(s.station, skipped).coerceIn(0f, s.ml.toFloat())
        } else s.ml.toFloat()
        GlassLayer(s.liquid.color, ml, fills[i])
    }

    // Time left: rest of this step + the steps after it
    val leftMs = if (!run.active) 0L else {
        val current = if (run.step < 0) 0L else {
            val pourMs = if (run.stepMs > 0) run.stepMs else steps[run.step].expectedMs
            (MOVE_EST_MS + pourMs - (now - run.stepStartedAt)).coerceAtLeast(0L)
        }
        val after = steps.drop(run.step + 1).sumOf { MOVE_EST_MS + it.expectedMs }
        current + after + MOVE_EST_MS // + the trip to the front
    }

    Box(
        modifier = Modifier
            .fillMaxSize()
            .background(Bar.Bg)
            .clickable(interactionSource = remember { MutableInteractionSource() }, indication = null) {
                if (!run.active) RobotSession.dismiss()
            }
            .padding(32.dp),
    ) {
        Row(
            modifier = Modifier.fillMaxSize(),
            horizontalArrangement = Arrangement.spacedBy(48.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Box(modifier = Modifier.weight(0.4f).fillMaxHeight(), contentAlignment = Alignment.Center) {
                Glass(layers, capacityMl = run.plan.capacityMl.toFloat(), modifier = Modifier.fillMaxHeight(0.92f))
            }
            Column(
                modifier = Modifier.weight(0.6f),
                verticalArrangement = Arrangement.spacedBy(14.dp),
            ) {
                val title = when (run.outcome) {
                    null -> "Making your ${run.plan.name}"
                    RobotSession.Outcome.DONE -> "Your ${run.plan.name} is ready!"
                    RobotSession.Outcome.ABORTED, RobotSession.Outcome.STOPPED -> "Drink stopped"
                    RobotSession.Outcome.FAILED -> "Something went wrong"
                }
                Text(title, style = MaterialTheme.typography.displaySmall, color = Bar.Ink)
                val sub = when {
                    run.outcome == RobotSession.Outcome.DONE -> "Take it from the front of the robot. Enjoy!"
                    run.outcome != null -> run.message ?: ""
                    run.step < 0 -> "Getting ready…"
                    else -> "Pouring ${steps[run.step].liquid.label.lowercase()}, ${run.step + 1} of ${steps.size}"
                }
                Text(sub, style = MaterialTheme.typography.headlineSmall, color = if (run.outcome == RobotSession.Outcome.FAILED) Bar.Danger else Bar.Accent)

                // Ingredient list with progress
                Column(verticalArrangement = Arrangement.spacedBy(6.dp), modifier = Modifier.padding(top = 8.dp)) {
                    steps.forEachIndexed { i, s ->
                        val state = when {
                            fills[i] >= 1f || i < run.step -> "✓"
                            i == run.step && run.active -> "…"
                            else -> ""
                        }
                        Row(verticalAlignment = Alignment.CenterVertically) {
                            Box(
                                Modifier
                                    .size(18.dp)
                                    .clip(RoundedCornerShape(4.dp))
                                    .background(s.liquid.color)
                                    .border(1.dp, Bar.Ink.copy(alpha = 0.25f), RoundedCornerShape(4.dp))
                            )
                            Spacer(Modifier.width(12.dp))
                            Text(
                                s.liquid.label + if (s.station.isOptic) " (shot)" else "",
                                style = MaterialTheme.typography.bodyLarge,
                                fontWeight = if (i == run.step && run.active) FontWeight.Bold else FontWeight.Normal,
                                color = Bar.Ink,
                                modifier = Modifier.weight(1f),
                            )
                            Text(state, style = MaterialTheme.typography.titleMedium, color = Bar.Good, modifier = Modifier.width(32.dp), textAlign = TextAlign.End)
                        }
                    }
                }

                if (run.active) {
                    Text(
                        "About ${((leftMs + 999) / 1000)} s",
                        fontFamily = Mono, fontSize = 40.sp, color = Bar.Ink,
                        modifier = Modifier.padding(top = 8.dp),
                    )
                    HoldToStop()
                } else {
                    Button(
                        onClick = { RobotSession.dismiss() },
                        colors = ButtonDefaults.buttonColors(containerColor = Bar.Accent, contentColor = Bar.OnAccent),
                        modifier = Modifier.height(60.dp).widthIn(min = 220.dp),
                    ) { Text("Back to the menu", style = MaterialTheme.typography.titleMedium) }
                }
            }
        }
    }
}

/** For the operator: a long press stops the drink after the ingredient that is pouring now. */
@Composable
private fun HoldToStop() {
    Box(
        modifier = Modifier
            .clip(CircleShape)
            .border(1.dp, Bar.Line, CircleShape)
            .pointerInput(Unit) { detectTapGestures(onLongPress = { RobotSession.stopAfterStep() }) }
            .padding(horizontal = 18.dp, vertical = 10.dp),
    ) {
        Text("Hold to stop after this ingredient", style = MaterialTheme.typography.bodySmall, color = Bar.Muted)
    }
}

/** "3.5 s" style. */
fun secondsLabel(sec: Float): String {
    val tenths = (sec * 10).roundToInt()
    return if (tenths % 10 == 0) "${tenths / 10} s" else "${tenths / 10}.${tenths % 10} s"
}
