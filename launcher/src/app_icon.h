// App-Icon der Collection (docs/logo), beim Bauen als PNG in die EXE eingebettet
// (launcher/cmake/embed_png.cmake), damit Fenster und Desktop-Eintrag ohne
// zusätzliche Datei neben der EXE auskommen.
#pragma once
#include <cstddef>

// Rohdaten des 256×256-PNGs (launcher/assets/itf-collection.png).
const unsigned char* app_icon_png(size_t* size);
