# Port skeleton: set REPO / REF / SHA512 to the release being packaged before submitting.
vcpkg_from_github(OUT_SOURCE_PATH SOURCE_PATH REPO sagarchive/hyperjson REF "v${VERSION}" SHA512 0)
file(INSTALL "${SOURCE_PATH}/include/hyperjson" DESTINATION "${CURRENT_PACKAGES_DIR}/include")
vcpkg_install_copyright(FILE_LIST "${SOURCE_PATH}/LICENSE")
