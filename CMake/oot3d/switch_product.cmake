# Produto Switch: qual jogo o NRO leva. Um NRO por jogo, cada um na sua pasta
# do SD, com NACP (nome no menu) e ícone próprios.
#
#   oot3d (padrão): sdmc:/switch/oot3dre, nada muda (nenhuma definição de
#                   compilação nova: os objetos do OoT3D ficam iguais).
#   mm3d:           sdmc:/switch/mm3dre, TRIAEVUM_SWITCH_SD_DIR e
#                   TRIAEVUM_SWITCH_PRODUCT_MM3D em todos os alvos (pasta,
#                   argv do NRO sem TopScreen e sem importação de dump do
#                   OoT3D). Script: scripts/switch/build-mm3d.sh.
#
# docs/pesquisas/2026-11-23-mm3d-produto-switch.md.
set(TRIAEVUM_SWITCH_PRODUCT "oot3d" CACHE STRING
    "Jogo do NRO do Switch: oot3d ou mm3d")
set_property(CACHE TRIAEVUM_SWITCH_PRODUCT PROPERTY STRINGS oot3d mm3d)

if(TRIAEVUM_SWITCH_PRODUCT STREQUAL "oot3d")
    set(TRIAEVUM_SWITCH_SD_DIR "/switch/oot3dre")
    set(TRIAEVUM_SWITCH_NACP_NAME
        "The Legend of Zelda: Ocarina of Time 3D Recompiled")
    set(TRIAEVUM_SWITCH_NACP_AUTHOR "OoT3D Recompiled contributors")
    set(TRIAEVUM_SWITCH_NACP_VERSION "0.1.0")
    set(TRIAEVUM_SWITCH_ICON "${CMAKE_CURRENT_SOURCE_DIR}/res/switch/icon.jpg")
elseif(TRIAEVUM_SWITCH_PRODUCT STREQUAL "mm3d")
    set(TRIAEVUM_SWITCH_SD_DIR "/switch/mm3dre")
    set(TRIAEVUM_SWITCH_NACP_NAME
        "The Legend of Zelda: Majora's Mask 3D Recompiled")
    set(TRIAEVUM_SWITCH_NACP_AUTHOR "Gustavo Henrique Rocha & TriAevum contributors")
    set(TRIAEVUM_SWITCH_NACP_VERSION "${PROJECT_VERSION}")
    set(TRIAEVUM_SWITCH_ICON
        "${CMAKE_CURRENT_SOURCE_DIR}/res/switch/mm3d/icon.jpg")
    add_compile_definitions(
        TRIAEVUM_SWITCH_SD_DIR="${TRIAEVUM_SWITCH_SD_DIR}"
        TRIAEVUM_SWITCH_PRODUCT_MM3D=1
        # RomFS PT-BR: o português fica no arquivo do espanhol europeu
        # (eus.gmsg); os rótulos do dekui (tela única) seguem ele.
        TRIAEVUM_MM3D_SPANISH_ARCHIVE_PTBR=1)
else()
    message(FATAL_ERROR
        "TRIAEVUM_SWITCH_PRODUCT=${TRIAEVUM_SWITCH_PRODUCT}: use oot3d ou mm3d")
endif()

# Tela única do MM3D (titles/mm3d/adapter/mm3d_window_session.h): a janela
# compila a cola do dekui/Restoration e aceita --mm3d-single-screen. Padrão:
# ligado no produto mm3d, desligado no oot3d (os objetos do OoT3D não mudam).
# A janela de PC do MM3D liga com -DTRIAEVUM_MM3D_SINGLE_SCREEN=ON.
if(TRIAEVUM_SWITCH_PRODUCT STREQUAL "mm3d")
    set(_triaevum_mm3d_single_screen_default ON)
else()
    set(_triaevum_mm3d_single_screen_default OFF)
endif()
option(TRIAEVUM_MM3D_SINGLE_SCREEN
    "Compila a tela única do MM3D (mm3d-dekui + Project Restoration)"
    ${_triaevum_mm3d_single_screen_default})
