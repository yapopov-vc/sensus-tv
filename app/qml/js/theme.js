.pragma library
// SPDX-License-Identifier: GPL-3.0-or-later
// Look of the stock Sensus head unit: near-black, light text, thin separators, blue accent,
// large touch targets (at least 64 px). No fonts are bundled: the unit's own font is used.

var font = "Sans";

var bg = "#0d0d0d";
var bgRaised = "#171717";
var bgPressed = "#262626";
var surface = "#1d1d1d";
var line = "#2c2c2c";
var lineStrong = "#3a3a3a";

var text = "#f2f2f2";
var textDim = "#a3a3a3";
var textFaint = "#6b6b6b";

var accent = "#3b8de0";
var accentDim = "#1d4a78";
var warn = "#e0a03b";
var bad = "#e05a4f";
var good = "#4fbf7a";

var sizeTitle = 40;
var sizeLarge = 32;
var sizeBody = 28;
var sizeSmall = 23;
var sizeTiny = 19;

var touch = 72;         // minimum height of a touch target
var row = 96;           // list row
var pad = 24;           // outer padding inside the safe area
var shade = 56;         // the Sensus shade swipe and focus take the top of the screen
var gap = 12;
var radius = 6;
