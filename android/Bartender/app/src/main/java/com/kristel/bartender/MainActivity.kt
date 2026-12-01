package com.kristel.bartender

import android.os.Bundle
import android.content.Intent
import android.widget.Toast
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.result.contract.ActivityResultContracts
import androidx.activity.enableEdgeToEdge
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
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
import androidx.compose.foundation.pager.HorizontalPager
import androidx.compose.foundation.pager.PagerState
import androidx.compose.foundation.pager.rememberPagerState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Button
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.animation.core.LinearEasing
import androidx.compose.animation.core.RepeatMode
import androidx.compose.animation.core.animateFloat
import androidx.compose.animation.core.infiniteRepeatable
import androidx.compose.animation.core.rememberInfiniteTransition
import androidx.compose.animation.core.tween
import androidx.compose.runtime.Composable
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Shadow
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.sp
import androidx.compose.ui.tooling.preview.Preview
import androidx.compose.ui.unit.dp
import androidx.core.splashscreen.SplashScreen.Companion.installSplashScreen
import com.kristel.bartender.ui.theme.BartenderTheme
import kotlin.math.absoluteValue

class MainActivity : ComponentActivity() {
    // Asks for Bluetooth + location on launch so the robot connection is ready to use
    private val permissionRequest =
        registerForActivityResult(ActivityResultContracts.RequestMultiplePermissions()) { result ->
            if (!result.values.all { it }) {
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
        StationConfig.init(this)
        if (!RobotBle.hasPermissions()) permissionRequest.launch(RobotBle.requiredPermissions)
        enableEdgeToEdge()
        hideSystemBars()
        setContent {
            BartenderTheme {
                MainScreen()
            }
        }
    }

    override fun onWindowFocusChanged(hasFocus: Boolean) {
        super.onWindowFocusChanged(hasFocus)
        // Bars come back after dialogs or app switching, so hide them again
        if (hasFocus) hideSystemBars()
    }
}

@Composable
fun MainScreen() {
    val context = LocalContext.current
    val pagerState = rememberPagerState(pageCount = { DRINKS.size })
    val selected = DRINKS[pagerState.currentPage]
    val stations by StationConfig.map.collectAsState()

    Box(modifier = Modifier.fillMaxSize()) {
        // Full-screen bar background
        Image(
            painter = painterResource(R.drawable.background),
            contentDescription = null,
            contentScale = ContentScale.Crop,
            modifier = Modifier.fillMaxSize()
        )
        Row(
            modifier = Modifier
                .fillMaxSize()
                .padding(start = 16.dp, end = 16.dp, top = 4.dp, bottom = 16.dp),
            horizontalArrangement = Arrangement.spacedBy(16.dp)
        ) {
            // Left: swipe through the drinks
            Column(
                modifier = Modifier
                    .weight(0.62f)
                    .fillMaxHeight()
            ) {
                Row(verticalAlignment = Alignment.CenterVertically) {
                    // Settings: Bluetooth connection and manual robot commands
                    IconButton(onClick = {
                        context.startActivity(Intent(context, SettingsActivity::class.java))
                    }) {
                        Icon(
                            painter = painterResource(R.drawable.ic_settings),
                            contentDescription = "Robot settings",
                            tint = Color.White.copy(alpha = 0.85f),
                            modifier = Modifier.size(30.dp)
                        )
                    }
                    NeonTitle(
                        text = "Bartender",
                        modifier = Modifier.padding(start = 4.dp)
                    )
                    Spacer(modifier = Modifier.weight(1f))
                    // Build your own: shots plus mixers
                    OutlinedButton(onClick = {
                        context.startActivity(Intent(context, CustomDrinkActivity::class.java))
                    }) {
                        Text("Custom drink", color = Color.White)
                    }
                }
                DrinkCarousel(
                    pagerState = pagerState,
                    modifier = Modifier
                        .weight(1f)
                        .fillMaxWidth()
                )
            }
            // Right: ingredients of the drink in the middle, and the Make Drink button
            DrinkDetails(
                drink = selected,
                stations = stations,
                onMakeDrink = {
                    val result = DrinkCommand.build(selected.pour, stations)
                    val msg = when {
                        result.command == null -> "Can't make ${selected.name}: ${result.error}"
                        RobotBle.send(result.command) -> "Making ${selected.name}…"
                        else -> "Not connected to the robot. Connect in Settings."
                    }
                    Toast.makeText(context, msg, Toast.LENGTH_SHORT).show()
                },
                modifier = Modifier
                    .weight(0.38f)
                    .fillMaxHeight()
            )
        }
    }
}

private val NeonCore = Color(0xFFE9FCFF)
private val NeonGlow = Color(0xFF3FD4FF)   // ice-blue, matches the app icon's neon

/** Neon-sign title: a bright core with stacked glows that slowly breathe. */
@Composable
fun NeonTitle(text: String, modifier: Modifier = Modifier) {
    val pulse by rememberInfiniteTransition(label = "neon").animateFloat(
        initialValue = 0.75f,
        targetValue = 1f,
        animationSpec = infiniteRepeatable(tween(1800, easing = LinearEasing), RepeatMode.Reverse),
        label = "glow"
    )
    val base = TextStyle(fontSize = 40.sp, fontWeight = FontWeight.Bold, letterSpacing = 2.sp)
    Box(modifier = modifier) {
        // Wide, soft halo layers underneath, then the bright tube on top
        listOf(48f, 28f, 14f).forEach { blur ->
            Text(
                text = text,
                style = base.copy(
                    color = NeonGlow.copy(alpha = 0.55f * pulse),
                    shadow = Shadow(NeonGlow.copy(alpha = pulse), Offset.Zero, blur * pulse)
                )
            )
        }
        Text(
            text = text,
            style = base.copy(
                color = NeonCore,
                shadow = Shadow(NeonGlow, Offset.Zero, 6f)
            )
        )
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
                    style = MaterialTheme.typography.titleLarge,
                    fontWeight = FontWeight.SemiBold,
                    color = Color.White,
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
                        .size(if (i == pagerState.currentPage) 9.dp else 5.dp)
                        .clip(CircleShape)
                        .background(
                            if (i == pagerState.currentPage) Color.White
                            else Color.White.copy(alpha = 0.35f)
                        )
                )
            }
        }
    }
}

/** Ingredient list (from the robot's slots) and the Make Drink button. */
@Composable
fun DrinkDetails(drink: Drink, stations: Map<Station, Liquid?>, onMakeDrink: () -> Unit, modifier: Modifier = Modifier) {
    val missing = StationConfig.missingFor(drink, stations)
    Column(
        modifier = modifier
            .clip(RoundedCornerShape(20.dp))
            .background(Color.Black.copy(alpha = 0.55f))
            .padding(20.dp)
    ) {
        Text(
            text = drink.name,
            style = MaterialTheme.typography.headlineSmall,
            fontWeight = FontWeight.Bold,
            color = Color.White
        )
        Text(
            text = "Ingredients",
            style = MaterialTheme.typography.labelLarge,
            color = Color.White.copy(alpha = 0.6f),
            modifier = Modifier.padding(top = 12.dp, bottom = 4.dp)
        )
        drink.pour.forEach { (liquid, ml) ->
            val station = StationConfig.stationFor(liquid, stations)
            Row(
                modifier = Modifier
                    .fillMaxWidth()
                    .padding(vertical = 6.dp),
                horizontalArrangement = Arrangement.SpaceBetween
            ) {
                Column {
                    Text(
                        text = liquid.label,
                        style = MaterialTheme.typography.bodyLarge,
                        color = if (station == null) Color(0xFFFF8A80) else Color.White
                    )
                    Text(
                        text = station?.fullLabel ?: "Not loaded",
                        style = MaterialTheme.typography.bodySmall,
                        color = Color.White.copy(alpha = 0.5f)
                    )
                }
                Text(
                    text = "$ml ml",
                    style = MaterialTheme.typography.bodyLarge,
                    color = Color.White.copy(alpha = 0.8f)
                )
            }
            HorizontalDivider(color = Color.White.copy(alpha = 0.12f))
        }
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .padding(top = 8.dp),
            horizontalArrangement = Arrangement.SpaceBetween
        ) {
            Text("Total", style = MaterialTheme.typography.bodyMedium, color = Color.White.copy(alpha = 0.6f))
            Text("${drink.pour.values.sum()} ml", style = MaterialTheme.typography.bodyMedium, color = Color.White.copy(alpha = 0.6f))
        }
        Spacer(modifier = Modifier.weight(1f))
        Button(
            onClick = onMakeDrink,
            enabled = missing.isEmpty(),
            shape = RoundedCornerShape(14.dp),
            colors = ButtonDefaults.buttonColors(containerColor = Color(0xFFE8A33D), contentColor = Color(0xFF1A1208)),
            modifier = Modifier
                .fillMaxWidth()
                .height(56.dp)
        ) {
            Text(if (missing.isEmpty()) "Make Drink" else "Missing: " + missing.joinToString { it.label }, style = MaterialTheme.typography.titleMedium, fontWeight = FontWeight.Bold)
        }
    }
}

@Preview(showBackground = true, widthDp = 800, heightDp = 400)
@Composable
fun MainScreenPreview() {
    BartenderTheme {
        MainScreen()
    }
}
