#pragma once

#include <PointData/storage/interface/PointDataAccess.h>
#include <biovault_bfloat16/biovault_bfloat16.h>

#include <cstdint>
#include <cstring>
#include <stdexcept>

namespace plugin_point_streaming
{
template<typename Value>
inline float decodeValue(const PointDataAccessView& view, const char* bytes)
{
    if (view.elementSizeBytes != sizeof(Value))
        throw std::runtime_error("Point-data access view has an inconsistent element size");
    Value value;
    std::memcpy(&value, bytes, sizeof(value));
    return static_cast<float>(value);
}

inline float readValue(const PointDataAccessView& view, const std::uint64_t row)
{
    const auto* bytes = view.rowData(row);
    switch (view.elementTypeIndex) {
    case 0: return decodeValue<float>(view, bytes);
    case 1: return decodeValue<biovault::bfloat16_t>(view, bytes);
    case 2: return decodeValue<std::int32_t>(view, bytes);
    case 3: return decodeValue<std::uint32_t>(view, bytes);
    case 4: return decodeValue<std::int16_t>(view, bytes);
    case 5: return decodeValue<std::uint16_t>(view, bytes);
    case 6: return decodeValue<std::int8_t>(view, bytes);
    case 7: return decodeValue<std::uint8_t>(view, bytes);
    default: throw std::invalid_argument("Unsupported point-data element type");
    }
}

} // namespace plugin_point_streaming
