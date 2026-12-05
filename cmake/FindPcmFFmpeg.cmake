# Locates FFmpeg (libavcodec + libavutil) and creates PcmFFmpeg::avcodec / ::avutil.
#
# Works with:
#   * vcpkg (toolchain puts installed/<triplet> on CMAKE_PREFIX_PATH)
#   * a prebuilt "shared" FFmpeg package, e.g. BtbN lgpl-shared builds:
#       cmake -DPCM_FFMPEG_ROOT=C:/libs/ffmpeg-n8.1-latest-win64-lgpl-shared-8.1 ...
#
# Sets PCM_FFMPEG_BIN_DIR (DLL folder, used when packaging).

set(_hints)
if(PCM_FFMPEG_ROOT)
    list(APPEND _hints "${PCM_FFMPEG_ROOT}")
endif()
if(DEFINED ENV{FFMPEG_ROOT})
    list(APPEND _hints "$ENV{FFMPEG_ROOT}")
endif()

find_path(PCM_AVCODEC_INCLUDE_DIR libavcodec/avcodec.h HINTS ${_hints} PATH_SUFFIXES include)
find_library(PCM_AVCODEC_LIBRARY NAMES avcodec libavcodec HINTS ${_hints} PATH_SUFFIXES lib)
find_library(PCM_AVUTIL_LIBRARY NAMES avutil libavutil HINTS ${_hints} PATH_SUFFIXES lib)

include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(PcmFFmpeg
    REQUIRED_VARS PCM_AVCODEC_LIBRARY PCM_AVUTIL_LIBRARY PCM_AVCODEC_INCLUDE_DIR)

if(PcmFFmpeg_FOUND)
    foreach(lib avcodec avutil)
        string(TOUPPER ${lib} LIBU)
        if(NOT TARGET PcmFFmpeg::${lib})
            add_library(PcmFFmpeg::${lib} UNKNOWN IMPORTED)
            set_target_properties(PcmFFmpeg::${lib} PROPERTIES
                IMPORTED_LOCATION "${PCM_${LIBU}_LIBRARY}"
                INTERFACE_INCLUDE_DIRECTORIES "${PCM_AVCODEC_INCLUDE_DIR}")
        endif()
    endforeach()
    get_filename_component(_libdir "${PCM_AVCODEC_LIBRARY}" DIRECTORY)
    get_filename_component(PCM_FFMPEG_BIN_DIR "${_libdir}/../bin" ABSOLUTE)
    message(STATUS "FFmpeg: ${PCM_AVCODEC_LIBRARY} (DLLs in ${PCM_FFMPEG_BIN_DIR})")
endif()
mark_as_advanced(PCM_AVCODEC_INCLUDE_DIR PCM_AVCODEC_LIBRARY PCM_AVUTIL_LIBRARY)
