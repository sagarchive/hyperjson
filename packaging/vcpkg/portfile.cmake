# Port skeleton: set REPO / REF / SHA512 to the release being packaged before submitting.
vcpkg_from_github(OUT_SOURCE_PATH SOURCE_PATH REPO OWNER/hyperjson REF "v${VERSION}" SHA512 0)
file(INSTALL
    "${SOURCE_PATH}/hyperjson.hpp" "${SOURCE_PATH}/hyperjson_parallel.hpp" "${SOURCE_PATH}/hyperjson_write.hpp"
    "${SOURCE_PATH}/hyperjson_dom.hpp" "${SOURCE_PATH}/hyperjson_mut.hpp" "${SOURCE_PATH}/hyperjson_edit.hpp"
    "${SOURCE_PATH}/hyperjson_stream.hpp" "${SOURCE_PATH}/hyperjson_serde.hpp" "${SOURCE_PATH}/hyperjson_c.h"
    DESTINATION "${CURRENT_PACKAGES_DIR}/include")
# The repository has no LICENSE file yet; add one, then: vcpkg_install_copyright(FILE_LIST "${SOURCE_PATH}/LICENSE")
set(VCPKG_POLICY_EMPTY_INCLUDE_FOLDER enabled)
