# Schreibt eine Datei als C-Array in einen Header.
# Aufruf: cmake -DIN=<datei> -DOUT=<header> -DNAME=<bezeichner> -P embed_png.cmake
file(READ "${IN}" _hex HEX)
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," _bytes "${_hex}")
string(REGEX REPLACE "(0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,)" "\\1\n" _bytes "${_bytes}")
file(WRITE "${OUT}.tmp" "// Erzeugt aus ${IN}, nicht von Hand ändern.\n#pragma once\nstatic const unsigned char ${NAME}[] = {\n${_bytes}\n};\n")
file(COPY_FILE "${OUT}.tmp" "${OUT}" ONLY_IF_DIFFERENT)
file(REMOVE "${OUT}.tmp")
