// ADO Databases -- Database Objects (C++ port of package ADO)
// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <chrono>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace ado {

using Int64 = long long;
static_assert(sizeof(Int64) == 8, "Int64 must be 64-bit");
using Unsigned64 = std::uint64_t;

// Ada: type Identifier is range -2**47 .. 2**47 - 1
using Identifier = Int64;
constexpr Identifier IDENTIFIER_FIRST = -(Identifier{1} << 47);
constexpr Identifier IDENTIFIER_LAST = (Identifier{1} << 47) - 1;
constexpr Identifier NO_IDENTIFIER = -1;

// Ada: type Entity_Type is range 0 .. 2**16 - 1
using EntityType = std::uint16_t;
constexpr EntityType NO_ENTITY_TYPE = 0;

struct ObjectId {
    Identifier id = NO_IDENTIFIER;
    EntityType kind = NO_ENTITY_TYPE;
};

using Time = std::chrono::system_clock::time_point;

// Ada: DEFAULT_TIME = 1901-01-02 00:00:00
Time default_time();

template <typename T>
struct Nullable {
    T value{};
    bool is_null = true;

    friend bool operator==(const Nullable& l, const Nullable& r) {
        if (l.is_null || r.is_null) return l.is_null == r.is_null;
        return l.value == r.value;
    }
    friend bool operator!=(const Nullable& l, const Nullable& r) { return !(l == r); }
};

using NullableBoolean = Nullable<bool>;
using NullableInteger = Nullable<int>;
using NullableString = Nullable<std::string>;
using NullableTime = Nullable<Time>;
using NullableEntityType = Nullable<EntityType>;

inline const NullableBoolean NULL_BOOLEAN{false, true};
inline const NullableInteger NULL_INTEGER{0, true};
inline const NullableString NULL_STRING{std::string{}, true};
inline const NullableEntityType NULL_ENTITY_TYPE{0, true};
NullableTime null_time();

// Blob: immutable byte buffer shared through a reference (Ada Blob_Ref).
struct Blob {
    std::vector<std::uint8_t> data;
    std::size_t len() const { return data.size(); }
};
using BlobRef = std::shared_ptr<const Blob>;

BlobRef create_blob(std::size_t size);
BlobRef create_blob(std::vector<std::uint8_t> data);
// Raises std::ios_base::failure if the file cannot be read.
BlobRef create_blob(const std::string& path);
BlobRef null_blob();
inline bool is_null(const BlobRef& b) { return b == nullptr; }

}  // namespace ado
