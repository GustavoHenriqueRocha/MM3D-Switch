# Gera um .cpp com as fontes do menu L3+R3 como arrays (cmake -P).
#   -DOUTPUT=<arquivo .cpp> -DFONT_DIR=<esta pasta>
# FiraSansCondensed-Regular.ttf vira kMenuFontRegular[] / kMenuFontRegularSize e
# FiraSansCondensed-Bold.ttf vira kMenuFontBold[] / kMenuFontBoldSize, no
# namespace Oot3dNativeGame (fontes: SIL OFL 1.1, ver OFL.txt).
if(NOT OUTPUT OR NOT FONT_DIR)
    message(FATAL_ERROR "embed_fonts.cmake: OUTPUT e FONT_DIR são obrigatórios")
endif()
set(_text "// Gerado por tools/oot3d/ui_menu/font/embed_fonts.cmake. Não editar.\n")
string(APPEND _text "// Fira Sans Condensed (Mozilla/Telefonica), SIL Open Font License 1.1 (OFL.txt).\n")
string(APPEND _text "#include <cstddef>\n\nnamespace Oot3dNativeGame {\n")
foreach(_pair "Regular;FiraSansCondensed-Regular.ttf" "Bold;FiraSansCondensed-Bold.ttf")
    list(GET _pair 0 _name)
    list(GET _pair 1 _file)
    set(_input "${FONT_DIR}/${_file}")
    file(SIZE "${_input}" _size)
    file(READ "${_input}" _hex HEX)
    string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," _bytes "${_hex}")
    string(REGEX REPLACE "((0x..,){32})" "\\1\n" _bytes "${_bytes}")
    string(APPEND _text "extern const unsigned char kMenuFont${_name}[];\n")
    string(APPEND _text "extern const std::size_t kMenuFont${_name}Size;\n")
    string(APPEND _text "alignas(16) const unsigned char kMenuFont${_name}[] = {\n${_bytes}\n};\n")
    string(APPEND _text "const std::size_t kMenuFont${_name}Size = ${_size};\n\n")
endforeach()
string(APPEND _text "} // namespace Oot3dNativeGame\n")
file(WRITE "${OUTPUT}.tmp" "${_text}")
file(RENAME "${OUTPUT}.tmp" "${OUTPUT}")
