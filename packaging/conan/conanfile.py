from conan import ConanFile
from conan.tools.files import copy
import os


class HyperjsonConan(ConanFile):
    name = "hyperjson"
    version = "1.0.0"
    description = "SIMD JSON for C++20"
    # license: set once the repository has a LICENSE file
    package_type = "header-library"
    settings = "os", "arch", "compiler", "build_type"
    exports_sources = "hyperjson*.hpp", "hyperjson_c.h"
    no_copy_source = True

    def package(self):
        copy(self, "hyperjson*.hpp", self.source_folder, os.path.join(self.package_folder, "include"))
        copy(self, "hyperjson_c.h", self.source_folder, os.path.join(self.package_folder, "include"))

    def package_id(self):
        self.info.clear()

    def package_info(self):
        self.cpp_info.bindirs = []
        self.cpp_info.libdirs = []
