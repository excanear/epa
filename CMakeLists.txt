cmake_minimum_required(VERSION 3.13)
project(epa VERSION 0.1.0 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

add_compile_options(-Wall -Wextra)
add_compile_definitions(_GNU_SOURCE EPA_VERSION="${PROJECT_VERSION}")

# Everything but PID 1 itself, shared with the unit tests.
add_library(epa-lib STATIC
    core/src/config.c
    core/src/fact.c
    core/src/log.c
    core/src/module_registry.c
    core/src/process.c
    core/src/render.c
    core/src/sha256.c
    core/src/smbios.c
    core/src/source.c
    cli/src/args.c
    cli/src/line.c
    cli/src/pager.c
    cli/src/shell.c
    modules/firmware/info.c
    modules/hardware/cpu.c
    modules/hardware/disk.c
    modules/hardware/memory.c
    modules/hardware/pci.c
    modules/hardware/usb.c
    modules/report/json.c
    modules/system/info.c
)
target_include_directories(epa-lib PUBLIC
    core/include
    cli/include
)

add_executable(epa-init core/src/init.c)
target_link_libraries(epa-init PRIVATE epa-lib)
install(TARGETS epa-init RUNTIME DESTINATION bin)

if(EPA_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests/unit)
endif()
