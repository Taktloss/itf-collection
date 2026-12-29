#include "menu_art.h"
#include "menu_background_data.h"  // erzeugt: kMenuBackground[]
#include "menu_title_data.h"       // erzeugt: kMenuTitle[]

const unsigned char* menu_background_jpg(size_t* size) {
    *size = sizeof(kMenuBackground);
    return kMenuBackground;
}

const unsigned char* menu_title_png(size_t* size) {
    *size = sizeof(kMenuTitle);
    return kMenuTitle;
}
