# stb_image (public domain), a single header pinned to a commit. Target: stb::image.

set(STB_COMMIT 6b5799bae8a1fe3792691ef4b72ae26434c3e799)
set(STB_IMAGE_SHA256 dfc2aadda6295f67f677587773f25e5bf8c8ad427ed0db7c518525c91e72e020)
set(STB_IMAGE_URL "https://raw.githubusercontent.com/nothings/stb/${STB_COMMIT}/stb_image.h")

set(STB_DIR ${CMAKE_SOURCE_DIR}/third_party/stb)
download_verified(${STB_IMAGE_URL} ${STB_DIR}/stb_image.h ${STB_IMAGE_SHA256})

add_library(stb_image INTERFACE)
# SYSTEM: the warnings of the implementation are not ours
target_include_directories(stb_image SYSTEM INTERFACE ${STB_DIR})
add_library(stb::image ALIAS stb_image)
