# Prebuilt tdjson (TDLib) from the NuGet package tdlib.native.win-x64,
# exposed as the imported target "tdjson".

set(TDJSON_VERSION 1.8.71)
set(TDJSON_SHA256 4135db43a402731a03316fcf3bec24859b6cd41a9a91ad077762e847f7ef1f9c)
set(TDJSON_URL "https://api.nuget.org/v3-flatcontainer/tdlib.native.win-x64/${TDJSON_VERSION}/tdlib.native.win-x64.${TDJSON_VERSION}.nupkg")

set(TDJSON_ROOT ${CMAKE_SOURCE_DIR}/third_party/tdjson/${TDJSON_VERSION})
set(TDJSON_DIR ${TDJSON_ROOT}/runtimes/win-x64/native)

if(NOT EXISTS ${TDJSON_DIR}/tdjson.dll)
    set(archive ${CMAKE_SOURCE_DIR}/third_party/tdjson/tdlib.native.win-x64.${TDJSON_VERSION}.nupkg)
    download_verified(${TDJSON_URL} ${archive} ${TDJSON_SHA256})

    # nupkg is a plain zip, we only need the native libraries
    file(ARCHIVE_EXTRACT INPUT ${archive} DESTINATION ${TDJSON_ROOT}
        PATTERNS "runtimes/win-x64/native/*")
    file(REMOVE ${archive})
endif()

add_library(tdjson SHARED IMPORTED)
set_target_properties(tdjson PROPERTIES
    IMPORTED_LOCATION ${TDJSON_DIR}/tdjson.dll
    # the package has no import library for MinGW, but ld can link
    # directly against a .dll (C functions, x64 - no name decoration)
    IMPORTED_IMPLIB ${TDJSON_DIR}/tdjson.dll)

# tdjson.dll needs libssl, libcrypto and libz next to it
file(GLOB TDJSON_RUNTIME_DLLS ${TDJSON_DIR}/*.dll)
