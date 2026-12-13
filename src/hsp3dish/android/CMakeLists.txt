cmake_minimum_required(VERSION 3.22)
project(hsp3dish_android LANGUAGES C CXX)
set(ROOT "${CMAKE_CURRENT_LIST_DIR}/../../..")
set(JNI "${ROOT}/src/hsp3dish/gameplay/android/app/jni")
set(DISH "${ROOT}/src/hsp3dish")
set(HSP "${ROOT}/src/hsp3")
set(SDL_LIB "${CMAKE_CURRENT_LIST_DIR}/lib/arm64-v8a")
foreach(name SDL2 SDL2_image SDL2_ttf SDL2_mixer)
  add_library(${name} SHARED IMPORTED)
  set_target_properties(${name} PROPERTIES IMPORTED_LOCATION "${SDL_LIB}/lib${name}.so")
endforeach()
add_library(hsp3dish SHARED
  ${JNI}/hsp_native_app_glue.c
  ${JNI}/main.cpp
  ${JNI}/javafunc.cpp
  ${HSP}/dpmread.cpp ${HSP}/filepack.cpp ${HSP}/hsp3crypt.cpp ${HSP}/hsp3utfcnv.cpp
  ${HSP}/hsp3debug.cpp ${HSP}/hsp3int.cpp
  ${HSP}/hspvar_core.cpp ${HSP}/hspvar_double.cpp ${HSP}/hspvar_int.cpp
  ${HSP}/hspvar_label.cpp ${HSP}/hspvar_str.cpp ${HSP}/hspvar_struct.cpp
  ${HSP}/stack.cpp ${HSP}/strbuf.cpp ${HSP}/strnote.cpp
  ${HSP}/ndk/supio_ndk.cpp ${HSP}/ndk/hsp3ext_ndk.cpp
  ${DISH}/geometry.cpp ${DISH}/hsp3gr_dish.cpp ${DISH}/hspwnd_dish.cpp
  ${DISH}/hspwnd_obj.cpp ${DISH}/hspwnd_edit.cpp ${DISH}/random.cpp
  ${DISH}/essprite.cpp ${DISH}/texmes.cpp ${DISH}/sysreq.cpp
  ${DISH}/emscripten/hgtex.cpp ${DISH}/emscripten/hgiox.cpp
  ${DISH}/ndk/mmman.cpp ${DISH}/ndk/webtask_ndk.cpp
  ${DISH}/emscripten/stb_image.c
  ${DISH}/emscripten/fontsystem.cpp
  ${HSP}/hsp3.cpp ${HSP}/hsp3code.cpp
  ${DISH}/android/hsp3dish_android.cpp
  ${CMAKE_CURRENT_LIST_DIR}/z_dll_ndk.cpp
  ${CMAKE_CURRENT_LIST_DIR}/elona_dll_ndk.cpp
  ${CMAKE_CURRENT_LIST_DIR}/zlib/adler32.c ${CMAKE_CURRENT_LIST_DIR}/zlib/compress.c
  ${CMAKE_CURRENT_LIST_DIR}/zlib/crc32.c ${CMAKE_CURRENT_LIST_DIR}/zlib/deflate.c
  ${CMAKE_CURRENT_LIST_DIR}/zlib/inflate.c ${CMAKE_CURRENT_LIST_DIR}/zlib/inftrees.c
  ${CMAKE_CURRENT_LIST_DIR}/zlib/inffast.c ${CMAKE_CURRENT_LIST_DIR}/zlib/trees.c
  ${CMAKE_CURRENT_LIST_DIR}/zlib/uncompr.c ${CMAKE_CURRENT_LIST_DIR}/zlib/zutil.c)
target_compile_features(hsp3dish PRIVATE cxx_std_11)
target_compile_definitions(hsp3dish PRIVATE HSPNDK HSPDISH HSP_COM_UNSUPPORTED HSP64 HBPORT_COPYLOG)
target_compile_options(hsp3dish PRIVATE -Wno-write-strings -Wno-narrowing)
target_include_directories(hsp3dish PRIVATE "${ROOT}/src" "${DISH}" "${JNI}" "${DISH}/emscripten" "${CMAKE_CURRENT_LIST_DIR}/vendor/include")
target_link_libraries(hsp3dish PRIVATE SDL2 SDL2_image SDL2_ttf SDL2_mixer EGL GLESv1_CM android log jnigraphics OpenSLES m)
