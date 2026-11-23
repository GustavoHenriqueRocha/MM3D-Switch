#pragma once

// Pasta do produto no cartão SD do Switch: config/, logs/, shadercache/,
// textures/, savedata/, game/, lab/, boot-status.txt.
//
// Um NRO por jogo, cada um na sua pasta. O padrão é a do OoT3D, que nunca
// muda (sdmc:/switch/oot3dre); o produto do MM3D compila com
// -DTRIAEVUM_SWITCH_SD_DIR="/switch/mm3dre" (CMake/oot3d/switch_product.cmake,
// TRIAEVUM_SWITCH_PRODUCT=mm3d). Os dois são literais: TRIAEVUM_SWITCH_SD_ROOT
// "/config/x" é concatenação de literal, vale em constexpr e em ifstream("...").
// Guarda em tests/switch/test_bug_guards.py.

#ifndef TRIAEVUM_SWITCH_SD_DIR
#define TRIAEVUM_SWITCH_SD_DIR "/switch/oot3dre"
#endif

#define TRIAEVUM_SWITCH_SD_ROOT "sdmc:" TRIAEVUM_SWITCH_SD_DIR
