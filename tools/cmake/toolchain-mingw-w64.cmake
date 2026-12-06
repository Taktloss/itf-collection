# Cross-Build Linux -> Windows x86_64 (MinGW-w64) für die Collection.
# Nutzt die Toolchain von psxrecomp und ergänzt die Sysroot-Varianten der
# Distributionen (Fedora: /usr/x86_64-w64-mingw32/sys-root/mingw), damit
# z. B. SDL3 aus mingw64-SDL3 gefunden wird.
include("${CMAKE_CURRENT_LIST_DIR}/../../psxrecomp/cmake/toolchain-mingw-w64.cmake")
if(EXISTS "/usr/${MINGW_TRIPLE}/sys-root/mingw")
    list(PREPEND CMAKE_FIND_ROOT_PATH "/usr/${MINGW_TRIPLE}/sys-root/mingw")
    if(EXISTS "/usr/${MINGW_TRIPLE}/sys-root/mingw/lib/pkgconfig")
        set(ENV{PKG_CONFIG_LIBDIR} "/usr/${MINGW_TRIPLE}/sys-root/mingw/lib/pkgconfig")
    endif()
endif()
