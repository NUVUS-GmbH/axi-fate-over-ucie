# Locate exactly one SystemC installation and expose it as the INTERFACE
# IMPORTED target `nuvus_aou_systemc`. Every target of this project links
# SystemC only through it, so a single runtime is used.
#
# Resolution order (first match wins):
#   1. NUVUS_AOU_SYSTEMC_TARGET: name of an existing target provided by a parent
#      project (e.g. the SystemC target of a COSIDE or other EDA flow).
#   2. NUVUS_AOU_SYSTEMC_ROOT (cache) or the SYSTEMC_HOME environment variable:
#      an installation prefix with include/systemc.h and lib*/libsystemc.*.
#   3. find_package(SystemCLanguage CONFIG): Accellera CMake installation.
#   4. pkg-config module `systemc` (Homebrew, distribution packages).
#
# The resolved include directory and library are recorded in
# NUVUS_AOU_SYSTEMC_INCLUDE_DIR / NUVUS_AOU_SYSTEMC_LIBRARY so the installed
# package configuration binds consumers to the same SystemC build.

set(NUVUS_AOU_SYSTEMC_TARGET "" CACHE STRING "Existing CMake target providing SystemC (optional)")
set(NUVUS_AOU_SYSTEMC_ROOT "$ENV{SYSTEMC_HOME}" CACHE PATH "SystemC installation prefix (optional)")

set(NUVUS_AOU_SYSTEMC_MODE "")
set(NUVUS_AOU_SYSTEMC_INCLUDE_DIR "")
set(NUVUS_AOU_SYSTEMC_LIBRARY "")

if(NUVUS_AOU_SYSTEMC_TARGET)
  if(NOT TARGET ${NUVUS_AOU_SYSTEMC_TARGET})
    message(FATAL_ERROR "NUVUS_AOU_SYSTEMC_TARGET=${NUVUS_AOU_SYSTEMC_TARGET} is not a target")
  endif()
  set(NUVUS_AOU_SYSTEMC_MODE target)
elseif(NUVUS_AOU_SYSTEMC_ROOT)
  find_path(NUVUS_AOU_SYSTEMC_INCLUDE_DIR_FOUND systemc.h
    PATHS "${NUVUS_AOU_SYSTEMC_ROOT}/include" NO_DEFAULT_PATH)
  find_library(NUVUS_AOU_SYSTEMC_LIBRARY_FOUND NAMES systemc
    PATHS "${NUVUS_AOU_SYSTEMC_ROOT}"
    PATH_SUFFIXES lib lib64 lib-linux64 lib-linux lib-macosx64 lib-mingw64 lib-cygwin64
    NO_DEFAULT_PATH)
  if(NOT NUVUS_AOU_SYSTEMC_INCLUDE_DIR_FOUND OR NOT NUVUS_AOU_SYSTEMC_LIBRARY_FOUND)
    message(FATAL_ERROR "SystemC not found under NUVUS_AOU_SYSTEMC_ROOT=${NUVUS_AOU_SYSTEMC_ROOT}")
  endif()
  set(NUVUS_AOU_SYSTEMC_MODE paths)
  set(NUVUS_AOU_SYSTEMC_INCLUDE_DIR "${NUVUS_AOU_SYSTEMC_INCLUDE_DIR_FOUND}")
  set(NUVUS_AOU_SYSTEMC_LIBRARY "${NUVUS_AOU_SYSTEMC_LIBRARY_FOUND}")
else()
  find_package(SystemCLanguage CONFIG QUIET)
  if(TARGET SystemC::systemc)
    set(NUVUS_AOU_SYSTEMC_MODE target)
    set(NUVUS_AOU_SYSTEMC_TARGET SystemC::systemc)
  else()
    find_package(PkgConfig QUIET)
    if(PKG_CONFIG_FOUND)
      pkg_check_modules(NUVUS_PC_SYSTEMC QUIET systemc)
    endif()
    if(NOT NUVUS_PC_SYSTEMC_FOUND)
      message(FATAL_ERROR
        "SystemC not found. Set NUVUS_AOU_SYSTEMC_ROOT (or SYSTEMC_HOME) to the installation prefix, "
        "provide NUVUS_AOU_SYSTEMC_TARGET, install the Accellera CMake package, or a pkg-config 'systemc' module.")
    endif()
    find_library(NUVUS_AOU_SYSTEMC_LIBRARY_FOUND NAMES systemc
      PATHS ${NUVUS_PC_SYSTEMC_LIBRARY_DIRS} NO_DEFAULT_PATH)
    list(GET NUVUS_PC_SYSTEMC_INCLUDE_DIRS 0 _nuvus_sc_inc)
    set(NUVUS_AOU_SYSTEMC_MODE paths)
    set(NUVUS_AOU_SYSTEMC_INCLUDE_DIR "${_nuvus_sc_inc}")
    set(NUVUS_AOU_SYSTEMC_LIBRARY "${NUVUS_AOU_SYSTEMC_LIBRARY_FOUND}")
    set(NUVUS_AOU_SYSTEMC_VERSION "${NUVUS_PC_SYSTEMC_VERSION}")
  endif()
endif()

if(NOT TARGET nuvus_aou_systemc)
  add_library(nuvus_aou_systemc INTERFACE IMPORTED GLOBAL)
  if(NUVUS_AOU_SYSTEMC_MODE STREQUAL "target")
    set_property(TARGET nuvus_aou_systemc PROPERTY INTERFACE_LINK_LIBRARIES ${NUVUS_AOU_SYSTEMC_TARGET})
  else()
    set_property(TARGET nuvus_aou_systemc PROPERTY INTERFACE_INCLUDE_DIRECTORIES "${NUVUS_AOU_SYSTEMC_INCLUDE_DIR}")
    set_property(TARGET nuvus_aou_systemc PROPERTY INTERFACE_LINK_LIBRARIES "${NUVUS_AOU_SYSTEMC_LIBRARY}")
  endif()
endif()

message(STATUS "nuvus_aou: SystemC via ${NUVUS_AOU_SYSTEMC_MODE} "
  "${NUVUS_AOU_SYSTEMC_TARGET}${NUVUS_AOU_SYSTEMC_INCLUDE_DIR} ${NUVUS_AOU_SYSTEMC_LIBRARY} ${NUVUS_AOU_SYSTEMC_VERSION}")
