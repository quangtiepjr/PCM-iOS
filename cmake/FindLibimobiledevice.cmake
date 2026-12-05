# Locates libimobiledevice + libplist + libusbmuxd (+ libimobiledevice-glue)
# and creates Libimobiledevice::imobiledevice.
#
# Order of preference:
#   1. vcpkg "unofficial" CONFIG packages
#   2. find_path/find_library (vcpkg, MSYS2 mingw64 prefix, or LIBIMOBILEDEVICE_ROOT)

set(_imd_hints)
if(LIBIMOBILEDEVICE_ROOT)
    list(APPEND _imd_hints "${LIBIMOBILEDEVICE_ROOT}")
endif()

find_package(unofficial-libimobiledevice CONFIG QUIET)
find_package(unofficial-libplist CONFIG QUIET)

if(TARGET unofficial::libimobiledevice::libimobiledevice)
    add_library(Libimobiledevice::imobiledevice INTERFACE IMPORTED)
    target_link_libraries(Libimobiledevice::imobiledevice INTERFACE unofficial::libimobiledevice::libimobiledevice)
    if(TARGET unofficial::libplist::libplist)
        target_link_libraries(Libimobiledevice::imobiledevice INTERFACE unofficial::libplist::libplist)
    endif()
    set(Libimobiledevice_FOUND TRUE)
    message(STATUS "libimobiledevice: vcpkg CONFIG package")
else()
    find_path(LIBIMOBILEDEVICE_INCLUDE_DIR libimobiledevice/libimobiledevice.h HINTS ${_imd_hints} PATH_SUFFIXES include)
    find_path(LIBPLIST_INCLUDE_DIR plist/plist.h HINTS ${_imd_hints} PATH_SUFFIXES include)
    find_library(LIBIMOBILEDEVICE_LIBRARY
        NAMES imobiledevice-1.0 libimobiledevice-1.0 imobiledevice libimobiledevice HINTS ${_imd_hints} PATH_SUFFIXES lib)
    find_library(LIBPLIST_LIBRARY NAMES plist-2.0 libplist-2.0 plist libplist HINTS ${_imd_hints} PATH_SUFFIXES lib)
    find_library(LIBUSBMUXD_LIBRARY NAMES usbmuxd-2.0 libusbmuxd-2.0 usbmuxd libusbmuxd HINTS ${_imd_hints} PATH_SUFFIXES lib)
    find_library(LIBIMD_GLUE_LIBRARY
        NAMES imobiledevice-glue-1.0 libimobiledevice-glue-1.0 imobiledevice-glue HINTS ${_imd_hints} PATH_SUFFIXES lib)

    include(FindPackageHandleStandardArgs)
    find_package_handle_standard_args(Libimobiledevice
        REQUIRED_VARS LIBIMOBILEDEVICE_LIBRARY LIBPLIST_LIBRARY LIBIMOBILEDEVICE_INCLUDE_DIR LIBPLIST_INCLUDE_DIR)
    if(Libimobiledevice_FOUND)
        add_library(Libimobiledevice::imobiledevice INTERFACE IMPORTED)
        set(_libs ${LIBIMOBILEDEVICE_LIBRARY} ${LIBPLIST_LIBRARY})
        if(LIBUSBMUXD_LIBRARY)
            list(APPEND _libs ${LIBUSBMUXD_LIBRARY})
        endif()
        if(LIBIMD_GLUE_LIBRARY)
            list(APPEND _libs ${LIBIMD_GLUE_LIBRARY})
        endif()
        target_link_libraries(Libimobiledevice::imobiledevice INTERFACE ${_libs})
        target_include_directories(Libimobiledevice::imobiledevice INTERFACE
            ${LIBIMOBILEDEVICE_INCLUDE_DIR} ${LIBPLIST_INCLUDE_DIR})
        message(STATUS "libimobiledevice: ${LIBIMOBILEDEVICE_LIBRARY}")
    endif()
endif()

# libimobiledevice_version() appeared in 1.4.0.
if(Libimobiledevice_FOUND)
    include(CheckCXXSourceCompiles)
    set(CMAKE_REQUIRED_LIBRARIES Libimobiledevice::imobiledevice)
    check_cxx_source_compiles([[
        #include <libimobiledevice/libimobiledevice.h>
        int main() { return libimobiledevice_version() != nullptr ? 0 : 1; }
    ]] PCM_HAVE_IMD_VERSION)
    unset(CMAKE_REQUIRED_LIBRARIES)
    if(PCM_HAVE_IMD_VERSION)
        target_compile_definitions(Libimobiledevice::imobiledevice INTERFACE PCM_HAVE_IMD_VERSION)
    endif()
endif()
