#pragma once
// Structural equality of a hyperjson tree and a yyjson tree, for the differential fuzz targets.
#include "hyperjson/hyperjson_dom.hpp"
#include "yyjson.h"
#include <cmath>
namespace fuzz {
inline bool same(const hyperjson::Value& v, yyjson_val* y) {
    using hyperjson::Type;
    switch (v.type()) {
        case Type::Null: return yyjson_is_null(y);
        case Type::Bool: return yyjson_is_bool(y) && yyjson_get_bool(y) == v.as_bool();
        case Type::Int64: { int64_t i = 0; v.get_int64(i); return yyjson_is_sint(y) ? yyjson_get_sint(y) == i : (yyjson_is_uint(y) && i >= 0 && yyjson_get_uint(y) == uint64_t(i)); }
        case Type::UInt64: { uint64_t u = 0; v.get_uint64(u); return yyjson_is_uint(y) && yyjson_get_uint(y) == u; }
        case Type::Double: {
            const double d = v.as_double();
            if (yyjson_is_real(y)) { const double e = yyjson_get_real(y); return (std::isnan(d) && std::isnan(e)) || std::memcmp(&d, &e, 8) == 0; }
            return d == 0 && yyjson_is_int(y) && yyjson_get_int(y) == 0;  // "-0"
        }
        case Type::String: return yyjson_is_str(y) && std::string_view(yyjson_get_str(y), yyjson_get_len(y)) == v.as_string();
        case Type::Array: {
            if (!yyjson_is_arr(y) || yyjson_arr_size(y) != v.size()) return false;
            yyjson_arr_iter it = yyjson_arr_iter_with(y);
            for (hyperjson::Value e : v.array()) if (!same(e, yyjson_arr_iter_next(&it))) return false;
            return true;
        }
        case Type::Object: {
            if (!yyjson_is_obj(y) || yyjson_obj_size(y) != v.size()) return false;
            yyjson_obj_iter it = yyjson_obj_iter_with(y);
            for (hyperjson::Member m : v.object()) {
                yyjson_val* k = yyjson_obj_iter_next(&it);
                if (std::string_view(yyjson_get_str(k), yyjson_get_len(k)) != m.key || !same(m.value, yyjson_obj_iter_get_val(k))) return false;
            }
            return true;
        }
    }
    return false;
}
}  // namespace fuzz
