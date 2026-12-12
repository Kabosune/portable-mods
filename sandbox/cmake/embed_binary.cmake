# Writes a binary file as a C byte array: cmake -DIN=<file> -DOUT=<file.c> -DNAME=<symbol> -P embed_binary.cmake
file(READ "${IN}" _hex HEX)
string(LENGTH "${_hex}" _len)
math(EXPR _size "${_len} / 2")
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," _bytes "${_hex}")
string(REGEX REPLACE "(0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,)" "\\1\n" _bytes "${_bytes}")
file(WRITE "${OUT}" "/* Generated from ${IN}. Do not edit. */\n#include <stddef.h>\nconst unsigned char ${NAME}[] = {\n${_bytes}\n};\nconst size_t ${NAME}_size = ${_size};\n")
