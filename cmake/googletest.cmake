# GoogleTest (with gMock) from the official release archive.
# Targets: GTest::gtest_main, GTest::gmock.

set(GTEST_VERSION 1.17.0)
set(GTEST_SHA256 65fab701d9829d38cb77c14acdc431d2108bfdbf8979e40eb8ae567edf10b27c)
set(GTEST_URL "https://github.com/google/googletest/releases/download/v${GTEST_VERSION}/googletest-${GTEST_VERSION}.tar.gz")

set(GTEST_ARCHIVE ${CMAKE_SOURCE_DIR}/third_party/googletest-${GTEST_VERSION}.tar.gz)
download_verified(${GTEST_URL} ${GTEST_ARCHIVE} ${GTEST_SHA256})

set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)

include(FetchContent)
FetchContent_Declare(googletest
	URL ${GTEST_ARCHIVE}
	URL_HASH SHA256=${GTEST_SHA256}
	SYSTEM
	EXCLUDE_FROM_ALL)
FetchContent_MakeAvailable(googletest)
