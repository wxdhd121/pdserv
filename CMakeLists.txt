# ##############################################################################
#
# Copyright 2010 - 2016  Richard Hacker (lerichi at gmx dot net) - 2024  Florian
# Pose <fp@igh.de>
#
# This file is part of the pdserv library.
#
# The pdserv library is free software: you can redistribute it and/or modify it
# under the terms of the GNU Lesser General Public License as published by the
# Free Software Foundation, either version 3 of the License, or (at your option)
# any later version.
#
# The pdserv library is distributed in the hope that it will be useful, but
# WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
# FITNESS FOR A PARTICULAR PURPOSE.  See the GNU Lesser General Public License
# for more details.
#
# You should have received a copy of the GNU Lesser General Public License along
# with the pdserv library. If not, see <http://www.gnu.org/licenses/>.
#
# ##############################################################################
#
# This is the main cmake file for building process data communications server
#
# The following options can be specified on the command line of cmake to change
# the installation paths (Defaults are in <>)
#
# -DCMAKE_INSTALL_PREFIX=</usr/local>
# -DCMAKE_INSTALL_SYSCONFDIR=<${CMAKE_INSTALL_PREFIX}/etc>
# -DCMAKE_INSTALL_INCLUDEDIR=<${CMAKE_INSTALL_PREFIX}/include>
# -DCMAKE_INSTALL_BINDIR=<${CMAKE_INSTALL_PREFIX}/bin>
# -DCMAKE_INSTALL_LIBDIR=<${CMAKE_INSTALL_PREFIX}/lib> -DPAM_SERVICE_DIR=<unset>
# # optional, for installing SASL pam service
#
# -DENABLE_EXAMPLE=<0>      # Compile examples -DENABLE_DOC=<1>          #
# Enable documentattion if Doxygen is found
#
# For debugging, use
#
# -DCMAKE_BUILD_TYPE=Debug|Release|RelWithDebInfo|MinSizeRel -DDEBUG=1 # prints
# debug messages in terminal -DENABLE_TEST=1         # Compile tests (Requires #
# -DCMAKE_BUILD_TYPE=Debug)
#
# The git commit hash is included in the library and updated on every `make`
# invocation. To supply your own hash, use
#
# -DVERSION_HASH=3.2.3.10.gc0ffee+
#
# ##############################################################################

cmake_minimum_required(VERSION 3.2)

#
# Release Instructions
#
# * Update semantic version below
# * Update NEWS file
# * commit
# * add tag x.x.x
#
project(
  pdserv
  VERSION 3.3.1
  LANGUAGES C CXX)

set(CMAKE_ALLOW_LOOSE_LOOP_CONSTRUCTS TRUE)

# create compile_commands.json
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_SOURCE_DIR}/cmake/Modules/")

include(GNUInstallDirs)
include(CMakeDependentOption)
include(InstallRequiredSystemLibraries)
include(CMakePackageConfigHelpers)

enable_testing()

# Set up pthreads
set(CMAKE_THREAD_PREFER_PTHREAD TRUE)
find_package(Threads REQUIRED)

# Require CommonC++
find_package(Log4cplus REQUIRED)
find_package(Yaml REQUIRED)
find_package(BerkeleyDB REQUIRED)
find_package(CyrusSASL REQUIRED)
find_package(GnuTLS)

if(UNIX)
  add_custom_target(tags ctags -R ${CMAKE_CURRENT_SOURCE_DIR})
  add_custom_target(ctags DEPENDS tags)
endif()

if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND NOT ${CMAKE_VERSION} VERSION_LESS
                                            "3")
  add_compile_options(-Wall -Wextra)
endif()

add_subdirectory(src)
find_package(Doxygen)

option(ENABLE_DOC "Generate documentation" ON)
if(DOXYGEN_FOUND AND ENABLE_DOC)
  add_subdirectory(doc)
endif()

string(COMPARE EQUAL "${CMAKE_BUILD_TYPE}" "Debug" DEBUGON)
cmake_dependent_option(ENABLE_TEST "Compile test subdirectory" ON "DEBUGON" OFF)
if(ENABLE_TEST)
  add_subdirectory(test)
endif()

option(ENABLE_EXAMPLE "Compile examples subdirectory" OFF)
if(ENABLE_EXAMPLE)
  add_subdirectory(example)
endif()

option(DEBUG "Debugging output" OFF)
set(PDS_DEBUG ${DEBUG})

if(DEBUG)
  string(LENGTH "${PROJECT_SOURCE_DIR}/src/" SRC_PATH_LENGTH)
endif(DEBUG)

configure_file("${PROJECT_SOURCE_DIR}/config.h.in"
               "${PROJECT_BINARY_DIR}/config.h")

configure_file("${PROJECT_SOURCE_DIR}/include/pdserv.h.in"
               "${PROJECT_BINARY_DIR}/include/pdserv.h")

install(FILES "${PROJECT_BINARY_DIR}/include/pdserv.h"
        DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}")

set(CONFFILE pdserv.conf)
if(NOT EXISTS ${CMAKE_INSTALL_FULL_SYSCONFDIR}/${CONFFILE})
  install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/${CONFFILE}"
          DESTINATION "${CMAKE_INSTALL_FULL_SYSCONFDIR}")
endif()

if(PAM_SERVICE_DIR)
  install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/pam/pdserv"
          DESTINATION "${PAM_SERVICE_DIR}")
endif()

# Custom release make target
if(EXISTS "${PROJECT_SOURCE_DIR}/scripts")
  configure_file("${PROJECT_SOURCE_DIR}/scripts/release.sh.in"
                 "${PROJECT_BINARY_DIR}/release.sh")
  add_custom_target(dist COMMAND sh ./release.sh)
endif()
