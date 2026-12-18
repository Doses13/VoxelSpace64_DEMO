#pragma once
#include <DirectXMath.h>
#include <cstdint>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace VS64
{
    inline constexpr double ChunkSize = 1024.0;
    struct ChunkCoordinate
    {
        int64_t x = 0, z = 0;
        bool operator==(const ChunkCoordinate&) const = default;
    };
    struct Double3 { double x = 0, y = 0, z = 0; };
    struct WorldPosition
    {
        ChunkCoordinate chunk;
        DirectX::XMFLOAT3 local{};

        void Normalize()
        {
            auto axis=[](float& local, int64_t& chunk) {
                if (!std::isfinite(local)) throw std::invalid_argument("Position must be finite.");
                const double shift=std::floor(double(local)/ChunkSize);
                // Check before converting or adding, including near int64 limits.
                if (shift < -9223372036854775808.0 || shift >= 9223372036854775808.0)
                    throw std::out_of_range("Position exceeds the chunk address range.");
                const auto delta=int64_t(shift);
                if ((delta>0 && chunk>INT64_MAX-delta) || (delta<0 && chunk<INT64_MIN-delta))
                    throw std::out_of_range("Position exceeds the chunk address range.");
                chunk+=delta; local=float(double(local)-shift*ChunkSize);
                // A tiny negative local may round up to 1024 on conversion.
                if (local>=ChunkSize) {if(chunk==INT64_MAX) throw std::out_of_range("Chunk overflow."); ++chunk; local=0;}
            };
            if (!std::isfinite(local.y)) throw std::invalid_argument("Position must be finite.");
            axis(local.x,chunk.x); axis(local.z,chunk.z);
        }
        Double3 Difference(const WorldPosition& origin) const
        {
            // Subtract nearby integer addresses before conversion; this preserves
            // precision even when both addresses are far beyond double's integers.
            auto delta=[](int64_t a,int64_t b) {
                return a>=b ? double(uint64_t(a)-uint64_t(b)) : -double(uint64_t(b)-uint64_t(a));
            };
            return {delta(chunk.x,origin.chunk.x)*ChunkSize+double(local.x)-origin.local.x,
                double(local.y)-origin.local.y,
                delta(chunk.z,origin.chunk.z)*ChunkSize+double(local.z)-origin.local.z};
        }
        DirectX::XMFLOAT3 RelativeTo(const WorldPosition& origin) const
        {
            const auto d=Difference(origin); return {float(d.x),float(d.y),float(d.z)};
        }
    };
}
