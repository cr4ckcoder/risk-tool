cmake_minimum_required(VERSION 3.10)

project(DataProcessor)

set(CMAKE_CXX_STANDARD 17)

# Setup Libs Directory
set(LIBS_DIR "${CMAKE_SOURCE_DIR}/libs")
include_directories(${LIBS_DIR})

# nlohmann_json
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
    
    file(GLOB RDKAFKA_LIBS "${RDKAFKA_ROOT}/lib/*.lib")
    if (RDKAFKA_LIBS)
        message(STATUS "Found libraries: ${RDKAFKA_LIBS}")
        set(RDKAFKA_LIBRARIES ${RDKAFKA_LIBS})
    else()
        message(FATAL_ERROR "No .lib files found in ${RDKAFKA_ROOT}/lib")
    endif()
else()
    find_package(RdKafka REQUIRED)
    set(RDKAFKA_LIBRARIES RdKafka::rdkafka)
endif()

# Source files
file(GLOB_RECURSE SOURCES "src/*.cpp")

add_executable(DataProcessor ${SOURCES})

# libpqxx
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
    
    # Also need libpq (Postgres C lib) which is usually a dependency of libpqxx
    # vcpkg usually puts it in the same lib folder or a dependency folder. 
    # For simplicity, let's assume it's linked or we need to find it similarly.
    # Often named libpq.lib
    file(GLOB LIBPQ_LIBS "${LIBPQXX_ROOT}/lib/libpq.lib")
    if(LIBPQ_LIBS)
         list(APPEND LIBPQXX_LIBRARIES ${LIBPQ_LIBS})
    endif()

else()
    find_package(libpqxx REQUIRED)
    set(LIBPQXX_LIBRARIES libpqxx::pqxx)
endif()

target_link_libraries(DataProcessor PRIVATE ${RDKAFKA_LIBRARIES} ${LIBPQXX_LIBRARIES})
