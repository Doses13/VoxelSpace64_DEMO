// Run against the engine library; this test does not create a GPU device.
#include <DirectXMath.h>
#include <Windows.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <d3d12.h>
#include <filesystem>
#include <initializer_list>
#include <iostream>
#include <memory>
#include <random>
#include <stdexcept>
#include <vector>
#include <wrl/client.h>
#define private public
#include "VoxelSpace64/renderer.h"
#undef private

int main()
{
    try
    {
        std::mt19937 random(5321);
        size_t checks = 0;
        VS64::Renderer::HeightBounds bounds;
        for (const auto size : {DirectX::XMUINT2{1, 1}, {3, 5}, {17, 31}, {64, 64}})
        {
            std::vector<float> heights(size_t(size.x) * size.y);
            for (auto &h : heights)
                h = float(random() % 65536) / 128 - 256;
            // Reuse the same bounds object to check rebuilds and dimension changes.
            bounds.Build(heights, size.x, size.y);
            for (int i = 0; i < 2000; ++i)
            {
                auto coordinate = [&](UINT side) { return double(random() % (side * 100 + 1000)) / 100 - 5; };
                double x0 = coordinate(size.x), x1 = coordinate(size.x), z0 = coordinate(size.y),
                       z1 = coordinate(size.y);
                if (x0 > x1)
                    std::swap(x0, x1);
                if (z0 > z1)
                    std::swap(z0, z1);
                const auto range = bounds.Query(x0, z0, x1, z1);
                const UINT ax = UINT(std::clamp(std::floor(x0), 0.0, double(size.x - 1)));
                const UINT bx = UINT(std::clamp(std::ceil(x1), 0.0, double(size.x - 1)));
                const UINT az = UINT(std::clamp(std::floor(z0), 0.0, double(size.y - 1)));
                const UINT bz = UINT(std::clamp(std::ceil(z1), 0.0, double(size.y - 1)));
                for (UINT z = az; z <= bz; ++z)
                    for (UINT x = ax; x <= bx; ++x)
                    {
                        const float h = heights[size_t(z) * size.x + x];
                        if (range.x > h || range.y < h)
                            throw std::runtime_error("Non-conservative height bounds");
                    }
                ++checks;
                // Signed coordinates, seams, and regions spanning many repeats.
                const auto wrapped = bounds.QueryWrapped(x0, z0, x1, z1);
                for (int z = int(std::floor(z0)); z <= int(std::ceil(z1)); ++z)
                    for (int x = int(std::floor(x0)); x <= int(std::ceil(x1)); ++x)
                    {
                        const int sx = (x % int(size.x) + int(size.x)) % int(size.x);
                        const int sz = (z % int(size.y) + int(size.y)) % int(size.y);
                        const float h = heights[size_t(sz) * size.x + sx];
                        if (wrapped.x > h || wrapped.y < h)
                            throw std::runtime_error("Non-conservative wrapped height bounds");
                    }
                const auto repeated =
                    bounds.QueryWrapped(x0 - 3 * size.x, z0 - 2 * size.y, x1 + 5 * size.x, z1 + 4 * size.y);
                for (float h : heights)
                    if (repeated.x > h || repeated.y < h)
                        throw std::runtime_error("Repeated bounds missed source texels");
                checks += 2;
            }
        }
        std::cout << "PASS: " << checks << " conservative height queries, odd dimensions, borders, and rebuilds\n";
        return 0;
    }
    catch (const std::exception &e)
    {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
