# The lab tools are linked into the frontend. Run offline jobs in a fresh
# process of the same executable so a failed image never kills the UI.
option(NCARD_LAB "Integrate the N-Card workbench" ON)
option(NCARD_LAB_SERVICE "Enable experimental EeviCart hardware access" OFF)
set(NCARD_PAYLOAD_DIR "" CACHE PATH "Directory with nrioTool.nds, BootLab.nds, XuluDisk.nds, xmenu.dat and xulumenu.dsi")
set(NRIO_SOURCE "" CACHE PATH "Optional nrioTool source checkout for the FAT rebuilder")
if(NCARD_LAB)
    set(lab "${CMAKE_SOURCE_DIR}/tools/ncard")
    target_sources(melonDS PRIVATE NCardLab.cpp NCardLabTools.cpp NCardPorts.cpp
        "${lab}/format/runtime.c" "${lab}/format/updater.c" "${lab}/format/payload.c")
    if(WIN32)
        target_link_libraries(melonDS PRIVATE setupapi advapi32)
    endif()
    target_include_directories(melonDS PRIVATE "${lab}")
    set_source_files_properties("${lab}/image.c" PROPERTIES INCLUDE_DIRECTORIES "${lab}/format")
    target_compile_definitions(melonDS PRIVATE NCARD_LAB)
    if(NCARD_LAB_SERVICE)
        target_compile_definitions(core PUBLIC NCARD_EEVI_SERVICE)
    endif()
    function(ncard_entry file symbol)
        target_sources(melonDS PRIVATE "${file}")
        set_source_files_properties("${file}" PROPERTIES
            COMPILE_DEFINITIONS "main=${symbol}"
            COMPILE_OPTIONS "$<IF:$<CXX_COMPILER_ID:MSVC>,/UNDEBUG,-UNDEBUG>"
            SKIP_AUTOGEN ON)
    endfunction()
    ncard_entry("${lab}/image.c" ncImage)
    ncard_entry("${lab}/firmware.cpp" ncFirmware)
    ncard_entry("${lab}/scenario.cpp" ncFault)
    ncard_entry("${lab}/map-check.cpp" ncMap)
    ncard_entry("${lab}/retail-save.cpp" ncSave)
    ncard_entry("${lab}/export.cpp" ncVolume)
    ncard_entry("${lab}/eevi-probe.cpp" ncProbe)
    if(NRIO_SOURCE)
        find_package(ZLIB REQUIRED)
        target_link_libraries(melonDS PRIVATE ZLIB::ZLIB)
        target_include_directories(melonDS PRIVATE "${NRIO_SOURCE}/arm9/source")
        set(audit "${NRIO_SOURCE}/arm9/source/diagnostics/fat-audit.c")
        target_sources(melonDS PRIVATE "${audit}")
        if(WIN32)
            set_source_files_properties("${audit}" PROPERTIES COMPILE_DEFINITIONS "fsync=_commit")
        endif()
        ncard_entry("${NRIO_SOURCE}/tools/fat-rebuild.cpp" ncRebuild)
        target_compile_definitions(melonDS PRIVATE NCARD_FAT_REBUILD)
    endif()
    if(NCARD_PAYLOAD_DIR)
        set(qrc "<RCC><qresource prefix=\"/ncard\">")
        foreach(name nrioTool.nds BootLab.nds XuluDisk.nds xmenu.dat xulumenu.dsi)
            set(input "${NCARD_PAYLOAD_DIR}/${name}")
            if(NOT EXISTS "${input}")
                message(FATAL_ERROR "Missing N-Card asset ${input}")
            endif()
            string(REPLACE "&" "&amp;" input "${input}")
            string(APPEND qrc "<file alias=\"${name}\">${input}</file>")
        endforeach()
        string(APPEND qrc "</qresource></RCC>")
        file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/ncard.qrc" CONTENT "${qrc}" @ONLY)
        target_sources(melonDS PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/ncard.qrc")
    endif()
endif()

# Optional Explorer backend. WinFsp is resolved at mount time only. Keep the
# ordinary emulator and all other lab tools usable without a driver install.
if(NCARD_LAB AND WIN32 AND MINGW AND CMAKE_SIZEOF_VOID_P EQUAL 8 AND NRIO_SOURCE)
    find_path(WINFSP_FUSE_INCLUDE winfsp_fuse.h PATH_SUFFIXES fuse)
    if(WINFSP_FUSE_INCLUDE)
        set(drive "${lab}/drive")
        set(nrio "${NRIO_SOURCE}/arm9/nrio-driver")
        add_library(ncard_drive STATIC
            "${drive}/transport.c" "${drive}/bridge.cpp" "${drive}/windows.cpp"
            "${nrio}/ftl/block_tables.c" "${nrio}/ftl/flush.c" "${nrio}/ftl/init.c"
            "${nrio}/ftl/mapping.c" "${nrio}/ftl/page_metadata.c"
            "${nrio}/ftl/sector_read.c" "${nrio}/ftl/state.c" "${nrio}/ftl/write.c"
            "${nrio}/nand/ecc.c" "${nrio}/nand/page.c" "${nrio}/nand/page_ops.c"
            "${nrio}/nand/util.c")
        target_include_directories(ncard_drive PRIVATE "${drive}" "${nrio}"
            "${WINFSP_FUSE_INCLUDE}" "${CMAKE_SOURCE_DIR}/src")
        target_link_libraries(ncard_drive PRIVATE core shell32)
        target_link_libraries(melonDS PRIVATE ncard_drive)
        target_compile_definitions(melonDS PRIVATE NCARD_EXPLORER)
    endif()
endif()
