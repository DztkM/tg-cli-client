# Boost from the official CMake release archive. Only the libraries listed in
# BOOST_INCLUDE_LIBRARIES (and their dependencies) are configured and built.
# Targets: Boost::json, Boost::program_options.

set(BOOST_VERSION 1.92.0)
set(BOOST_SHA256 9bed76128d4e46755dbe818487788c6fceb6f72b378f4daa49b7e1e600d9088d)
set(BOOST_URL "https://github.com/boostorg/boost/releases/download/boost-${BOOST_VERSION}/boost-${BOOST_VERSION}-cmake.tar.xz")

# the archive is about 100 MB, so it is kept in third_party/ and reused
set(BOOST_ARCHIVE ${CMAKE_SOURCE_DIR}/third_party/boost-${BOOST_VERSION}-cmake.tar.xz)
download_verified(${BOOST_URL} ${BOOST_ARCHIVE} ${BOOST_SHA256})

set(BOOST_INCLUDE_LIBRARIES json program_options)

include(FetchContent)
FetchContent_Declare(Boost
    URL ${BOOST_ARCHIVE}
    URL_HASH SHA256=${BOOST_SHA256}
    # SYSTEM: our warning flags do not apply to Boost headers
    # EXCLUDE_FROM_ALL: only the libraries we link against are built
    SYSTEM
    EXCLUDE_FROM_ALL)
FetchContent_MakeAvailable(Boost)
