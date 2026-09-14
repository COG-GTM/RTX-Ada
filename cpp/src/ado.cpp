// SPDX-License-Identifier: Apache-2.0
#include "ado/ado.hpp"

#include <ctime>
#include <fstream>
#include <ios>
#include <iterator>

namespace ado {

Time default_time() {
    std::tm tm{};
    tm.tm_year = 1901 - 1900;
    tm.tm_mon = 0;
    tm.tm_mday = 2;
    return std::chrono::system_clock::from_time_t(timegm(&tm));
}

NullableTime null_time() { return NullableTime{default_time(), true}; }

BlobRef create_blob(std::size_t size) {
    auto b = std::make_shared<Blob>();
    b->data.resize(size);
    return b;
}

BlobRef create_blob(std::vector<std::uint8_t> data) {
    auto b = std::make_shared<Blob>();
    b->data = std::move(data);
    return b;
}

BlobRef create_blob(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        throw std::ios_base::failure("cannot open blob file: " + path);
    }
    auto b = std::make_shared<Blob>();
    b->data.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    return b;
}

BlobRef null_blob() { return nullptr; }

}  // namespace ado
