# download_verified(<url> <file> <sha256>)
# Downloads <url> to <file> unless a file with the expected SHA256 is already there.
# Downloads are kept in third_party/ (outside build/), so cleaning the build
# directory does not force a new download.
function(download_verified url file sha256)
    if(EXISTS ${file})
        file(SHA256 ${file} actual)
        if(actual STREQUAL sha256)
            return()
        endif()
    endif()

    get_filename_component(name ${file} NAME)
    message(STATUS "Downloading ${name}")

    # no EXPECTED_HASH here: on a network error CMake would stop with its own message,
    # but we want to show the certificate hint; the hash is checked below
    file(DOWNLOAD ${url} ${file} STATUS status TLS_VERIFY ON)
    list(GET status 0 code)
    if(NOT code EQUAL 0)
        file(REMOVE ${file})
        message(FATAL_ERROR
            "Failed to download ${name}: ${status}\n"
            "For error 60 (SSL certificate) pass a CA bundle file, e.g. from the Git installation:\n"
            "  -DCMAKE_TLS_CAINFO=<Git>/mingw64/etc/ssl/certs/ca-bundle.crt")
    endif()

    file(SHA256 ${file} actual)
    if(NOT actual STREQUAL sha256)
        file(REMOVE ${file})
        message(FATAL_ERROR "SHA256 mismatch for ${name}: ${actual}")
    endif()
endfunction()
