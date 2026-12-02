cmake_minimum_required(VERSION 3.16)

# -----------------------------------------------------------------------------
# AVR cross-compilation setup (must come before project()).
# Override on the command line, e.g.:
#   cmake -B build -DAVR_MCU=atmega1284p -DCHIBI_BOARD=FREAKDUINO1284P \
#         -DARDUINO_CORE_DIR=/path/to/hardware/avr/1.8.6
# -----------------------------------------------------------------------------
if(NOT CMAKE_TOOLCHAIN_FILE)
    set(CMAKE_SYSTEM_NAME Generic)
    set(CMAKE_SYSTEM_PROCESSOR avr)
    set(CMAKE_C_COMPILER   avr-gcc)
    set(CMAKE_CXX_COMPILER avr-g++)
    set(CMAKE_AR           avr-ar CACHE FILEPATH "")
    set(CMAKE_RANLIB       avr-ranlib CACHE FILEPATH "")
    set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
endif()

project(chibiArduino LANGUAGES C CXX)

set(AVR_MCU     "atmega328p" CACHE STRING "Target AVR MCU (-mmcu)")
set(AVR_F_CPU   "8000000UL"  CACHE STRING "CPU clock frequency (F_CPU)")
set(ARDUINO_VERSION "10819"  CACHE STRING "ARDUINO version macro value")
set(CHIBI_BOARD "FREAKDUINO" CACHE STRING
    "Board macro selected in chibiUsrCfg.h (FREAKDUINO, FREAKUSB, FREAKUSB3, ILLUMINADO_RX, \
ILLUMINADO_RX2, ILLUMINADO_TX, SABOTEN, FREAKDUINO1284P, FREAKUSB1284P, ARASHI_ENET_GATEWAY, ...)")

# Arduino AVR core, e.g. ~/Library/Arduino15/packages/arduino/hardware/avr/<version>
set(ARDUINO_CORE_DIR "" CACHE PATH "Path to the Arduino AVR hardware package (contains cores/ and variants/)")
set(ARDUINO_VARIANT  "standard" CACHE STRING "Arduino variant directory name under variants/")

if(NOT ARDUINO_CORE_DIR)
    file(GLOB _cores "$ENV{HOME}/Library/Arduino15/packages/arduino/hardware/avr/*"
                     "$ENV{HOME}/.arduino15/packages/arduino/hardware/avr/*")
    if(_cores)
        list(SORT _cores)
        list(GET _cores -1 _core)
        set(ARDUINO_CORE_DIR "${_core}" CACHE PATH "" FORCE)
    else()
        message(FATAL_ERROR "Arduino AVR core not found. Pass -DARDUINO_CORE_DIR=<path to hardware/avr/<version>>")
    endif()
endif()
message(STATUS "Arduino core: ${ARDUINO_CORE_DIR}")

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 11)

add_compile_options(
    -mmcu=${AVR_MCU}
    -Os
    -ffunction-sections
    -fdata-sections
    -Wall
    $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions>
    $<$<COMPILE_LANGUAGE:CXX>:-fno-threadsafe-statics>
)
option(MRF24J40MA "Use the Microchip MRF24J40MA radio (OFF = Atmel AT86RF2xx)" ON)
if(MRF24J40MA)
    set(_mrf 1)
else()
    set(_mrf 0)
endif()

add_compile_definitions(
    MRF24J40MA=${_mrf}
    F_CPU=${AVR_F_CPU}
    ARDUINO=${ARDUINO_VERSION}
    ARDUINO_ARCH_AVR
    ${CHIBI_BOARD}=1
)

# -----------------------------------------------------------------------------
# chibiArduino library.
# chibi.cpp is a "unity" source: it #includes every src/*.c file itself,
# so only chibi.cpp is compiled here.
# -----------------------------------------------------------------------------
add_library(chibi STATIC chibi.cpp)

target_include_directories(chibi PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${ARDUINO_CORE_DIR}/cores/arduino
    ${ARDUINO_CORE_DIR}/variants/${ARDUINO_VARIANT}
    ${ARDUINO_CORE_DIR}/libraries/SPI/src
)
