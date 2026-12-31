// TyrianBox: Tyrian 2000 on an Arduino GIGA R1 WiFi with the GIGA Display Shield.
//
// src/game      the game: OpenTyrian2000 with a few edits, marked "TyrianBox"
// src/platform  what it runs on: giga.cpp for this board, sdl.c for the little SDL it needs

void platform_setup();
void platform_loop();

void setup() { platform_setup(); }
void loop() { platform_loop(); }
