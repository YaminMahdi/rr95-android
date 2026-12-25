# Android builds compile the POSIX port into libmain.so, which SDL's activity loads. SDL3 comes
# from its release AAR through prefab; the other libraries are compiled in from pinned sources.
# Include this before posix.cmake: the dependencies must not see its Win32 headers.
set(RR95_ANDROID_DEPS "${PROJECT_SOURCE_DIR}/.tools/android" CACHE PATH "Sources unpacked by scripts/setup_android.py")
foreach(dependency xz fluidsynth gcem)
    if(NOT EXISTS "${RR95_ANDROID_DEPS}/${dependency}/.package-sha256")
        message(FATAL_ERROR "${dependency} is missing from ${RR95_ANDROID_DEPS}. Run: python scripts/setup_android.py")
    endif()
endforeach()

# Only SDL_main leaves the library, so the linker can drop and bind everything else directly.
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_C_VISIBILITY_PRESET hidden)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)
set(CMAKE_VISIBILITY_INLINES_HIDDEN ON)

function(rr95_dependency_option)
    foreach(assignment IN LISTS ARGN)
        string(REPLACE "=" ";" pair "${assignment}")
        list(GET pair 0 name)
        list(LENGTH pair length)
        set(value "")
        if(length GREATER 1)
            list(GET pair 1 value)
        endif()
        set(${name} "${value}" CACHE INTERNAL "")
    endforeach()
endfunction()

rr95_dependency_option(BUILD_SHARED_LIBS=OFF BUILD_TESTING=OFF)

# liblzma unpacks the bundled font file. Only its decoder is needed.
rr95_dependency_option(XZ_NLS=OFF XZ_DOC=OFF XZ_ENCODERS= XZ_THREADS=no XZ_LZIP_DECODER=OFF XZ_MICROLZMA_ENCODER=OFF
    XZ_MICROLZMA_DECODER=OFF XZ_TOOL_XZ=OFF XZ_TOOL_XZDEC=OFF XZ_TOOL_LZMADEC=OFF XZ_TOOL_LZMAINFO=OFF
    XZ_TOOL_SCRIPTS=OFF)
add_subdirectory("${RR95_ANDROID_DEPS}/xz" "${CMAKE_BINARY_DIR}/xz" EXCLUDE_FROM_ALL)
add_library(LibLZMA::LibLZMA INTERFACE IMPORTED)
target_include_directories(LibLZMA::LibLZMA INTERFACE "${RR95_ANDROID_DEPS}/xz/src/liblzma/api")
target_link_libraries(LibLZMA::LibLZMA INTERFACE liblzma)

# FluidSynth only renders into rr95's own mixer, so it needs no audio drivers or file codecs.
rr95_dependency_option(osal=cpp11 enable-floats=ON enable-aufile=OFF enable-dbus=OFF enable-ipv6=OFF enable-jack=OFF
    enable-ladspa=OFF enable-libsndfile=OFF enable-midishare=OFF enable-opensles=OFF enable-oboe=OFF
    enable-network=OFF enable-oss=OFF enable-sdl3=OFF enable-pulseaudio=OFF enable-pipewire=OFF enable-alsa=OFF
    enable-readline=OFF enable-threads=OFF enable-openmp=OFF enable-native-dls=OFF enable-signalsmith=OFF
    enable-systemd=OFF)
set(GCEM_INCLUDE_DIR "${RR95_ANDROID_DEPS}/gcem/include" CACHE INTERNAL "")
add_subdirectory("${RR95_ANDROID_DEPS}/fluidsynth" "${CMAKE_BINARY_DIR}/fluidsynth" EXCLUDE_FROM_ALL)
