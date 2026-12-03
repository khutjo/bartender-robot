package com.kristel.bartender

import android.content.Intent
import android.os.Bundle
import android.widget.Toast
import androidx.activity.ComponentActivity
import androidx.activity.OnBackPressedCallback
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.pager.HorizontalPager
import androidx.compose.foundation.pager.PagerState
import androidx.compose.foundation.pager.rememberPagerState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableLongStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.input.pointer.PointerEventPass
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.tooling.preview.Preview
import androidx.compose.ui.unit.dp
import androidx.core.splashscreen.SplashScreen.Companion.installSplashScreen
import com.kristel.bartender.ui.theme.Bar
import com.kristel.bartender.ui.theme.BartenderTheme
import com.kristel.bartender.ui.theme.Mono
import kotlinx.coroutines.delay
import kotlin.math.absoluteValue

class MainActivity : ComponentActivity() {
    // Asks for Bluetooth + location on launch so the robot connection is ready to use
    private val permissionRequest =
        registerForActivityResult(ActivityResultContracts.RequestMultiplePermissions()) { result ->
            if (result.values.all { it }) {
                RobotBle.autoConnect()
            } else {
                Toast.makeText(
                    this,
                    "Bluetooth and location are needed to talk to the robot. You can allow them in Settings.",
                    Toast.LENGTH_LONG
                ).show()
            }
        }

    override fun onCreate(savedInstanceState: Bundle?) {
        // Must run before super.onCreate(): shows the splash, then switches to Theme.Bartender.
        installSplashScreen()
        super.onCreate(savedInstanceState)
        RobotBle.init(this)
        if (!RobotBle.hasPermissions()) permissionRequest.launch(RobotBle.requiredPermissions)
        else RobotBle.autoConnect()
        enableEdgeToEdge()
        applyKiosk()
        // Kiosk: Back on the menu does nothing, so a guest can't close the app by accident
        onBackPressedDispatcher.addCallback(this, object : OnBackPressedCallback(true) {
            override fun handleOnBackPressed() {}
        })
        setContent {
            BartenderTheme {
                MainScreen()
            }
        }
    }

    override fun onResume() {
        super.onResume()
        RobotBle.autoConnect()
    }

    override fun onWindowFocusChanged(hasFocus: Boolean) {
        super.onWindowFocusChanged(hasFocus)
        // Bars come back after dialogs or app switching, so hide them again
        if (hasFocus) hideSystemBars()
    }
}

/** No touch for this long = the carousel starts turning by itself. */
private const val ATTRACT_AFTER_MS = 30_000L
private const val ATTRACT_STEP_MS = 4_000L

@Composable
fun MainScreen() {
    val context = LocalContext.current
    val pagerState = rememberPagerState(pageCount = { DRINKS.size })
    val selected = DRINKS[pagerState.currentPage]
    val stations by StationConfig.map.collectAsState()
    val pourCfg by PourConfig.values.collectAsState()
    val bleState by RobotBle.state.collectAsState()
    val pending by RobotSession.pending.collectAsState()
    val run by RobotSession.run.collectAsState()
    val demo by RobotSession.demoRunning.collectAsState()
    var size by remember { mutableStateOf(DrinkSize.LARGE) }
    var lastTouch by remember { mutableLongStateOf(System.currentTimeMillis()) }
    val busy = pending != null || run?.active == true
    val busyNow by rememberUpdatedState(busy)

    // Attract loop: after 30 s without a touch, show the drinks one by one; back to Large too
    LaunchedEffect(Unit) {
        while (true) {
            delay(ATTRACT_STEP_MS)
            if (!busyNow && System.currentTimeMillis() - lastTouch > ATTRACT_AFTER_MS) {
                size = DrinkSize.LARGE
                pagerState.animateScrollToPage((pagerState.currentPage + 1) % DRINKS.size)
            }
        }
    }

    Box(
        modifier = Modifier
            .fillMaxSize()
            .background(Bar.Bg)
            .pointerInput(Unit) {
                // Watch every touch without taking it, to know when the screen is idle
                awaitPointerEventScope {
                    while (true) {
                        awaitPointerEvent(PointerEventPass.Initial)
                        lastTouch = System.currentTimeMillis()
                    }
                }
            }
    ) {
        Row(
            modifier = Modifier
                .fillMaxSize()
                .padding(start = 20.dp, end = 20.dp, top = 12.dp, bottom = 16.dp),
            horizontalArrangement = Arrangement.spacedBy(20.dp)
        ) {
            // Left: swipe through the drinks
            Column(
                modifier = Modifier
                    .weight(0.6f)
                    .fillMaxHeight()
            ) {
                Row(verticalAlignment = Alignment.CenterVertically) {
                    // Settings are behind a long press on the title (no gear for guests to find)
                    Text(
                        "Bartender",
                        style = MaterialTheme.typography.displaySmall,
                        color = Bar.Ink,
                        modifier = Modifier.pointerInput(Unit) {
                            detectTapGestures(onLongPress = {
                                context.startActivity(Intent(context, SettingsActivity::class.java))
                            })
                        }
                    )
                    Spacer(Modifier.width(14.dp))
                    ConnectionChip(bleState, demo)
                    Spacer(modifier = Modifier.weight(1f))
                    // Build your own
                    OutlinedButton(
                        onClick = { context.startActivity(Intent(context, CustomDrinkActivity::class.java)) },
                        enabled = !busy,
                        modifier = Modifier.height(52.dp),
                    ) {
                        Text("Make your own", color = Bar.Ink, style = MaterialTheme.typography.titleMedium)
                    }
                }
                DrinkCarousel(
                    pagerState = pagerState,
                    modifier = Modifier
                        .weight(1f)
                        .fillMaxWidth()
                )
            }
            // Right: ingredients of the drink in the middle, size, and the Make Drink button
            DrinkDetails(
                drink = selected,
                size = size,
                onSize = { size = it },
                stations = stations,
                pourCfg = pourCfg,
                connected = bleState == RobotBle.State.Connected,
                busy = busy,
                onMakeDrink = {
                    val result = DrinkCommand.build(DrinkCommand.sized(selected.pour, size, pourCfg), stations, pourCfg, selected.name)
                    val plan = result.plan
                    val error = if (plan == null) "Can't make ${selected.name}: ${result.error}" else RobotSession.order(plan)
                    if (error != null) Toast.makeText(context, error, Toast.LENGTH_SHORT).show()
                    size = DrinkSize.LARGE
                },
                modifier = Modifier
                    .weight(0.4f)
                    .fillMaxHeight()
            )
        }
        OrderOverlay()
    }
}

/** Small status pill next to the title: robot online/offline. */
@Composable
fun ConnectionChip(state: RobotBle.State, demo: Boolean) {
    val (color, text) = when {
        state == RobotBle.State.Connected && demo -> Bar.Accent to "Light show"
        state == RobotBle.State.Connected -> Bar.Good to "Robot ready"
        state == RobotBle.State.Connecting -> Bar.Warn to "Connecting…"
        else -> Bar.Danger to "Robot offline"
    }
    Row(
        verticalAlignment = Alignment.CenterVertically,
        modifier = Modifier
            .clip(CircleShape)
            .border(1.dp, Bar.Line, CircleShape)
            .padding(horizontal = 12.dp, vertical = 6.dp)
    ) {
        Box(Modifier.size(10.dp).clip(CircleShape).background(color))
        Spacer(Modifier.width(8.dp))
        Text(text, style = MaterialTheme.typography.labelMedium, color = Bar.Ink)
    }
}

/** Swipe left/right through the menu. Gin & Tonic is the first page. */
@Composable
fun DrinkCarousel(pagerState: PagerState, modifier: Modifier = Modifier) {
    Column(modifier = modifier, horizontalAlignment = Alignment.CenterHorizontally) {
        HorizontalPager(
            state = pagerState,
            // Side padding lets the next and previous drinks peek in at the edges
            contentPadding = PaddingValues(horizontal = 110.dp),
            pageSpacing = 8.dp,
            modifier = Modifier
                .weight(1f)
                .fillMaxWidth()
        ) { page ->
            val drink = DRINKS[page]
            // 0 for the centred drink, 1 for a neighbour
            val distance = ((pagerState.currentPage - page) + pagerState.currentPageOffsetFraction)
                .absoluteValue.coerceIn(0f, 1f)
            Column(
                horizontalAlignment = Alignment.CenterHorizontally,
                verticalArrangement = Arrangement.Center,
                modifier = Modifier
                    .fillMaxSize()
                    .graphicsLayer {
                        val scale = 1f - 0.25f * distance
                        scaleX = scale
                        scaleY = scale
                        alpha = 1f - 0.6f * distance
                    }
            ) {
                Image(
                    painter = painterResource(drink.image),
                    contentDescription = drink.name,
                    contentScale = ContentScale.Fit,
                    modifier = Modifier
                        .weight(1f)
                        .fillMaxWidth()
                )
                Text(
                    text = drink.name,
                    style = MaterialTheme.typography.headlineSmall,
                    color = Bar.Ink,
                    textAlign = TextAlign.Center,
                    modifier = Modifier.padding(top = 8.dp)
                )
            }
        }
        // Page dots
        Row(
            horizontalArrangement = Arrangement.spacedBy(6.dp),
            verticalAlignment = Alignment.CenterVertically,
            modifier = Modifier.padding(top = 10.dp)
        ) {
            repeat(DRINKS.size) { i ->
                Box(
                    modifier = Modifier
                        .size(if (i == pagerState.currentPage) 10.dp else 6.dp)
                        .clip(CircleShape)
                        .background(if (i == pagerState.currentPage) Bar.Ink else Bar.Line)
                )
            }
        }
    }
}

/** Ingredient list (from the robot's slots), glass preview, size and the Make Drink button. */
@Composable
fun DrinkDetails(
    drink: Drink,
    size: DrinkSize,
    onSize: (DrinkSize) -> Unit,
    stations: Map<Station, Liquid?>,
    pourCfg: PourConfig.Values,
    connected: Boolean,
    busy: Boolean,
    onMakeDrink: () -> Unit,
    modifier: Modifier = Modifier,
) {
    val missing = StationConfig.missingFor(drink, stations)
    val pour = DrinkCommand.sized(drink.pour, size, pourCfg)
    val preview = DrinkCommand.build(pour, stations, pourCfg, drink.name).plan
    Column(
        modifier = modifier
            .clip(RoundedCornerShape(16.dp))
            .border(1.dp, Bar.Line, RoundedCornerShape(16.dp))
            .background(Bar.Surface)
            .padding(20.dp)
    ) {
        Row {
            Column(Modifier.weight(1f)) {
                Text(drink.name, style = MaterialTheme.typography.headlineMedium, color = Bar.Ink)
                Text(
                    "Ingredients",
                    style = MaterialTheme.typography.labelLarge,
                    color = Bar.Muted,
                    modifier = Modifier.padding(top = 10.dp, bottom = 2.dp)
                )
                pour.forEach { (liquid, ml) ->
                    val station = StationConfig.stationFor(liquid, stations)
                    Row(
                        modifier = Modifier
                            .fillMaxWidth()
                            .padding(vertical = 5.dp),
                        verticalAlignment = Alignment.CenterVertically
                    ) {
                        Box(
                            Modifier
                                .size(14.dp)
                                .clip(RoundedCornerShape(3.dp))
                                .background(liquid.color)
                                .border(1.dp, Bar.Ink.copy(alpha = 0.2f), RoundedCornerShape(3.dp))
                        )
                        Spacer(Modifier.width(10.dp))
                        Text(
                            text = liquid.label,
                            style = MaterialTheme.typography.bodyLarge,
                            color = if (station == null) Bar.Danger else Bar.Ink,
                            maxLines = 1,
                            overflow = TextOverflow.Ellipsis,
                            modifier = Modifier.weight(1f)
                        )
                        Text(
                            text = if (station == null) "not loaded" else if (liquid.isSpirit) shotsLabel(ml, pourCfg) else "$ml ml",
                            fontFamily = Mono,
                            color = Bar.Muted
                        )
                    }
                    HorizontalDivider(color = Bar.Line)
                }
            }
            Spacer(Modifier.width(16.dp))
            // The drink in the glass, to scale
            Glass(
                layers = preview?.let { layersFor(it.steps) } ?: emptyList(),
                capacityMl = pourCfg.capacityMl.toFloat(),
                modifier = Modifier.width(92.dp)
            )
        }

        Spacer(modifier = Modifier.weight(1f))

        // Small / medium / large
        Row(horizontalArrangement = Arrangement.spacedBy(8.dp), modifier = Modifier.padding(bottom = 12.dp)) {
            DrinkSize.entries.forEach { s ->
                val on = s == size
                Box(
                    contentAlignment = Alignment.Center,
                    modifier = Modifier
                        .weight(1f)
                        .height(52.dp)
                        .clip(RoundedCornerShape(12.dp))
                        .background(if (on) Bar.Ink else Bar.Bg)
                        .border(1.dp, if (on) Bar.Ink else Bar.Line, RoundedCornerShape(12.dp))
                        .clickable { onSize(s) }
                ) {
                    Text(
                        s.label,
                        style = MaterialTheme.typography.titleMedium,
                        color = if (on) Bar.Bg else Bar.Ink
                    )
                }
            }
        }

        val label = when {
            missing.isNotEmpty() -> "Missing: " + missing.joinToString { it.label }
            !connected -> "Robot offline"
            busy -> "Making a drink…"
            else -> "Make Drink"
        }
        Button(
            onClick = onMakeDrink,
            enabled = missing.isEmpty() && connected && !busy,
            shape = RoundedCornerShape(14.dp),
            colors = ButtonDefaults.buttonColors(containerColor = Bar.Accent, contentColor = Bar.OnAccent),
            modifier = Modifier
                .fillMaxWidth()
                .height(64.dp)
        ) {
            Text(label, style = MaterialTheme.typography.titleMedium, fontWeight = FontWeight.Bold)
        }
    }
}

/** "1 shot" / "2 shots" for an optic amount. */
fun shotsLabel(ml: Int, v: PourConfig.Values): String {
    val n = DrinkCommand.shotsFor(ml, v)
    return if (n == 1) "1 shot" else "$n shots"
}

@Preview(showBackground = true, widthDp = 900, heightDp = 450)
@Composable
fun MainScreenPreview() {
    BartenderTheme {
        MainScreen()
    }
}
