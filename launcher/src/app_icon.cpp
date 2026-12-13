#include "app_icon.h"
#include "app_icon_data.h"  // erzeugt: kAppIconPng[]

const unsigned char* app_icon_png(size_t* size) {
    if (size) *size = sizeof(kAppIconPng);
    return kAppIconPng;
}
