# cmake -DSRC=<datei> -DDST=<ziel> -P copy_if_missing.cmake
# Kopiert nur, wenn das Ziel fehlt (Nutzerdateien wie keybinds.ini bleiben).
if(NOT EXISTS "${DST}")
    configure_file("${SRC}" "${DST}" COPYONLY)
endif()
