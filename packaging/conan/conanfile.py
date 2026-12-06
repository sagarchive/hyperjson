from conan import ConanFile
from conan.tools.files import copy
import os


class HyperjsonConan(ConanFile):
    name = "hyperjson"
    version = "1.0.0"
    description = "SIMD JSON for C++20"
    license = "MIT"
    url = "https://github.com/sagarchive/hyperjson"
    package_type = "header-library"
    settings = "os", "arch", "compiler", "build_type"
    exports_sources = "include/*", "LICENSE"
    no_copy_source = True

    def package(self):
        copy(self, "*", os.path.join(self.source_folder, "include"), os.path.join(self.package_folder, "include"))
        copy(self, "LICENSE", self.source_folder, os.path.join(self.package_folder, "licenses"))

    def package_id(self):
        self.info.clear()

    def package_info(self):
        self.cpp_info.bindirs = []
        self.cpp_info.libdirs = []
