package com.kristel.bartender

import androidx.annotation.DrawableRes
import androidx.compose.ui.graphics.Color

/**
 * Everything the robot can pour. Which station holds which liquid is set on the System setup screen.
 * [color] is the slot colour from the menu page, used for the glass drawings.
 */
enum class Liquid(val label: String, val isSpirit: Boolean, val color: Color) {
    GIN("Gin", true, Color(0xFF7FB8A8)),
    VODKA("Vodka", true, Color(0xFFB8C4CC)),
    WHITE_RUM("White rum", true, Color(0xFFE3D2A6)),
    BRANDY("Brandy", true, Color(0xFFB0703A)),
    TONIC("Tonic water", false, Color(0xFFCFE6EE)),
    COLA("Cola", false, Color(0xFF4A2A1E)),
    GINGER_BEER("Ginger beer", false, Color(0xFFD9B25A)),
    CRANBERRY("Cranberry juice", false, Color(0xFFB7324A)),
    ORANGE_JUICE("Orange juice", false, Color(0xFFF2A23A)),
    LIME_CORDIAL("Lime cordial", false, Color(0xFF9CC94A)),
}

/**
 * The robot's menu. Order here is the swipe order in the app (Gin & Tonic first).
 * Pour amounts are millilitres. Map order is pour order: spirits, cordial, juice, fizzy last.
 */
data class Drink(
    val id: Int,
    val name: String,
    @DrawableRes val image: Int,
    val pour: Map<Liquid, Int>,
)

private val GIN = Liquid.GIN
private val VODKA = Liquid.VODKA
private val RUM = Liquid.WHITE_RUM
private val BRANDY = Liquid.BRANDY
private val TONIC = Liquid.TONIC
private val COLA = Liquid.COLA
private val GINGER = Liquid.GINGER_BEER
private val CRAN = Liquid.CRANBERRY
private val OJ = Liquid.ORANGE_JUICE
private val LIME = Liquid.LIME_CORDIAL

val DRINKS = listOf(
    Drink(1, "Gin & Tonic", R.drawable.drink_gin_tonic, mapOf(GIN to 50, TONIC to 150)),
    Drink(2, "Cranberry G&T", R.drawable.drink_cranberry_gt, mapOf(GIN to 50, CRAN to 40, TONIC to 110)),
    Drink(3, "Gin Buck", R.drawable.drink_gin_buck, mapOf(GIN to 50, LIME to 10, GINGER to 140)),
    Drink(4, "Gimlet", R.drawable.drink_gimlet, mapOf(GIN to 50, LIME to 25)),
    Drink(5, "Orange Blossom", R.drawable.drink_orange_blossom, mapOf(GIN to 50, OJ to 120)),
    Drink(6, "Vodka Tonic", R.drawable.drink_vodka_tonic, mapOf(VODKA to 50, TONIC to 150)),
    Drink(7, "Moscow Mule", R.drawable.drink_moscow_mule, mapOf(VODKA to 50, LIME to 15, GINGER to 140)),
    Drink(8, "Screwdriver", R.drawable.drink_screwdriver, mapOf(VODKA to 50, OJ to 150)),
    Drink(9, "Cape Codder", R.drawable.drink_cape_codder, mapOf(VODKA to 50, LIME to 10, CRAN to 140)),
    Drink(10, "Madras", R.drawable.drink_madras, mapOf(VODKA to 50, CRAN to 90, OJ to 60)),
    Drink(11, "Vodka & Cola", R.drawable.drink_vodka_cola, mapOf(VODKA to 50, COLA to 150)),
    Drink(12, "Cuba Libre", R.drawable.drink_cuba_libre, mapOf(RUM to 50, LIME to 10, COLA to 140)),
    Drink(13, "Rum & Ginger", R.drawable.drink_rum_ginger, mapOf(RUM to 50, LIME to 10, GINGER to 140)),
    Drink(14, "Rum Punch", R.drawable.drink_rum_punch, mapOf(RUM to 50, LIME to 15, OJ to 70, CRAN to 50)),
    Drink(15, "Brandy & Coke", R.drawable.drink_brandy_coke, mapOf(BRANDY to 50, COLA to 150)),
    Drink(16, "Brandy & Ginger", R.drawable.drink_brandy_ginger, mapOf(BRANDY to 50, GINGER to 150)),
    Drink(17, "Robot Punch", R.drawable.drink_robot_punch, mapOf(VODKA to 25, RUM to 25, LIME to 15, OJ to 80, CRAN to 70)),
    Drink(18, "Ginger Lime Cooler", R.drawable.drink_ginger_cooler, mapOf(LIME to 20, GINGER to 170)),
    Drink(19, "Cranberry Fizz", R.drawable.drink_cranberry_fizz, mapOf(LIME to 10, CRAN to 100, TONIC to 90)),
    Drink(20, "Sunset Cooler", R.drawable.drink_sunset_cooler, mapOf(OJ to 120, CRAN to 70)),
)
