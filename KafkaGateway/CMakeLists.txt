cmake_minimum_required(VERSION 3.10)

project(KafkaGateway)

set(CMAKE_CXX_STANDARD 17)

# Setup Libs Directory
set(LIBS_DIR "${CMAKE_SOURCE_DIR}/libs")
include_directories(${LIBS_DIR})

# ZeroMQ
# Try to find package, or use local
if(EXISTS "${LIBS_DIR}/zeromq")
    message(STATUS "Using local ZeroMQ in libs/zeromq")
    include_directories("${LIBS_DIR}/zeromq/include")
    link_directories("${LIBS_DIR}/zeromq/lib")
    set(ZeroMQ_LIBRARIES libzmq-v142-mt-4_3_5.lib) # Adjust name if needed based on what's in lib
    # Check what is in lib folder actually... I'll assume standard static/dynamic lib name or pattern
    # Better to glob or just attempt link
    file(GLOB ZMQ_LIBS "${LIBS_DIR}/zeromq/lib/*.lib")
else()
    find_package(ZeroMQ REQUIRED)
    set(ZMQ_LIBS ZeroMQ::ZeroMQ)
endif()

# nlohmann_json
# Header only in libs/
find_path(JSON_INCLUDE_DIR json.hpp PATHS "${LIBS_DIR}")
if(JSON_INCLUDE_DIR)
    message(STATUS "Found json.hpp in ${JSON_INCLUDE_DIR}")
    include_directories(${JSON_INCLUDE_DIR})
else()
    find_package(nlohmann_json REQUIRED)
endif()

# librdkafka
set(RDKAFKA_ROOT "C:/vcpkg/packages/librdkafka_x64-windows")

if (EXISTS "${RDKAFKA_ROOT}")
    message(STATUS "Using custom librdkafka path: ${RDKAFKA_ROOT}")
    include_directories("${RDKAFKA_ROOT}/include")
    link_directories("${RDKAFKA_ROOT}/lib")
    
    # manual find library to ensure we get the right name (rdkafka.lib or rdkafka++.lib)
    file(GLOB RDKAFKA_LIBS "${RDKAFKA_ROOT}/lib/*.lib")
    if (RDKAFKA_LIBS)
        message(STATUS "Found libraries: ${RDKAFKA_LIBS}")
        set(RDKAFKA_LIBRARIES ${RDKAFKA_LIBS})
    else()
        message(FATAL_ERROR "No .lib files found in ${RDKAFKA_ROOT}/lib")
    endif()
else()
    # Fallback to standard find (which failed before, but good to keep)
    find_package(RdKafka REQUIRED)
    set(RDKAFKA_LIBRARIES RdKafka::rdkafka)
endif()

add_executable(KafkaGateway src/main.cpp)

if(ZMQ_LIBS)
    target_link_libraries(KafkaGateway PRIVATE ${ZMQ_LIBS})
else()
     # Fallback if glob didn't work and we are local
     target_link_libraries(KafkaGateway PRIVATE libzmq) 
endif()

target_link_libraries(KafkaGateway PRIVATE ${RDKAFKA_LIBRARIES})
