# Adds the device database to a target: the embedded SQL (generated at build time from src/devicedb) and SQLite.
#
# SQLite: if third_party/sqlite3/sqlite3.c exists (the official amalgamation) it is compiled into the target,
# otherwise the system SQLite (>= 3.37, for STRICT tables) is used.

function(e384commlib_add_device_db target root)
    set(schema "${root}/src/devicedb/schema.sql")
    file(GLOB devices CONFIGURE_DEPENDS "${root}/src/devicedb/devices/*.sql")
    list(SORT devices)
    string(REPLACE ";" "|" devices_arg "${devices}")
    set(embedded "${CMAKE_CURRENT_BINARY_DIR}/devicedb_embedded.cpp")

    add_custom_command(
        OUTPUT "${embedded}"
        COMMAND "${CMAKE_COMMAND}" "-DOUTPUT=${embedded}" "-DSCHEMA=${schema}" "-DDEVICES=${devices_arg}"
                -P "${root}/cmake/embed_device_db.cmake"
        DEPENDS "${schema}" ${devices} "${root}/cmake/embed_device_db.cmake"
        COMMENT "Embedding the device database"
        VERBATIM
    )
    target_sources(${target} PRIVATE "${embedded}")
    target_include_directories(${target} PRIVATE "${root}/src/devicedb")

    set(amalgamation "${root}/third_party/sqlite3/sqlite3.c")
    if(EXISTS "${amalgamation}")
        enable_language(C)
        target_sources(${target} PRIVATE "${amalgamation}")
        target_include_directories(${target} PRIVATE "${root}/third_party/sqlite3")
        set_source_files_properties("${amalgamation}" TARGET_DIRECTORY ${target} PROPERTIES
            COMPILE_DEFINITIONS "SQLITE_OMIT_LOAD_EXTENSION;SQLITE_DQS=0;SQLITE_DEFAULT_FOREIGN_KEYS=1")
    else()
        find_package(SQLite3 3.37)
        if(NOT SQLite3_FOUND)
            message(FATAL_ERROR "The device database needs SQLite >= 3.37: copy the official amalgamation "
                                "(sqlite3.c and sqlite3.h from https://sqlite.org/download.html) into "
                                "${root}/third_party/sqlite3, or install the system SQLite development package.")
        endif()
        target_link_libraries(${target} PRIVATE SQLite::SQLite3)
    endif()
endfunction()
