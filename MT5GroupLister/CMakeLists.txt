cmake_minimum_required(VERSION 3.10)
project(MT5GroupLister)

set(CMAKE_CXX_STANDARD 17)
add_definitions(-DZMQ_STATIC)

# Set SDK paths
set(MT5_SDK_PATH "${CMAKE_SOURCE_DIR}/../MetaTrader5SDK")
set(MT5_INCLUDE_PATH "${MT5_SDK_PATH}/Include")
set(MT5_LIB_PATH "${MT5_SDK_PATH}/Libs")

# Set ZeroMQ paths
set(ZMQ_PATH "${CMAKE_SOURCE_DIR}/libs/zeromq")
set(ZMQ_INCLUDE_PATH "${ZMQ_PATH}/include")
set(ZMQ_LIB_PATH "${ZMQ_PATH}/lib")
set(ZMQ_BIN_PATH "${ZMQ_PATH}/bin")

include_directories(${MT5_INCLUDE_PATH} ${ZMQ_INCLUDE_PATH} src)
link_directories(${MT5_LIB_PATH} ${ZMQ_LIB_PATH})

# libpqxx & libpq
set(LIBPQXX_ROOT "C:/tools/vcpkg/packages/libpqxx_x64-windows")

if (EXISTS "${LIBPQXX_ROOT}")
    message(STATUS "Using custom libpqxx path: ${LIBPQXX_ROOT}")
    include_directories("${LIBPQXX_ROOT}/include")
    link_directories("${LIBPQXX_ROOT}/lib")
    
    file(GLOB LIBPQXX_LIBS "${LIBPQXX_ROOT}/lib/*.lib")
    if (LIBPQXX_LIBS)
        message(STATUS "Found libpqxx libraries: ${LIBPQXX_LIBS}")
        set(LIBPQXX_LIBRARIES ${LIBPQXX_LIBS})
    else()
        message(FATAL_ERROR "No .lib files found in ${LIBPQXX_ROOT}/lib")
    endif()
    
    # libpq (Postgres C lib) usually in the same place or 'lib/libpq.lib'
    file(GLOB LIBPQ_LIB "${LIBPQXX_ROOT}/lib/libpq.lib")
    if(LIBPQ_LIB)
         list(APPEND LIBPQXX_LIBRARIES ${LIBPQ_LIB})
    endif()
else()
    # Fallback or error
    message(FATAL_ERROR "libpqxx not found at ${LIBPQXX_ROOT}")
endif()

# Remove sqlite3.c from sources
add_executable(MT5GroupLister src/main.cpp)

# Link against the Manager API library and ZeroMQ
# Assuming libzmq.lib is the name. It might be libzmq-v143-mt-4_3_5.lib etc.
# We will try to find it or just link 'libzmq'
# Link against the Manager API library, ZeroMQ, and Postgres libs
target_link_libraries(MT5GroupLister mt5apimanager64 libzmq Ws2_32 Iphlpapi ${LIBPQXX_LIBRARIES})

# Copy all DLLs to output directory
file(GLOB MT5_DLLS "${MT5_LIB_PATH}/*.dll")
file(GLOB ZMQ_DLLS "${ZMQ_BIN_PATH}/*.dll")
file(GLOB PQ_DLLS "${LIBPQXX_ROOT}/bin/*.dll")

foreach(DLL ${MT5_DLLS} ${ZMQ_DLLS} ${PQ_DLLS})
    add_custom_command(TARGET MT5GroupLister POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${DLL}"
        $<TARGET_FILE_DIR:MT5GroupLister>)
endforeach()
