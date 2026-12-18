#include "pch.h"
#include "voxelTerrain.h"

#include <wincodec.h>
#include <wrl/client.h>
#include <limits>
#include <cstdint>
#include <cmath>
#include <stdexcept>
#include <cstring>
#include <filesystem>

#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "ole32.lib")

namespace
{
	using Microsoft::WRL::ComPtr;

	// Balance COM initialization without changing an existing thread apartment.
	struct ImageCOM
	{
		HRESULT result = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
		~ImageCOM() { if (SUCCEEDED(result)) CoUninitialize(); }
		bool Ready() const { return SUCCEEDED(result) || result == RPC_E_CHANGED_MODE; }
	};

	bool OpenPNG(const std::string& png, UINT width, UINT height,
		ComPtr<IWICImagingFactory>& factory, ComPtr<IWICBitmapFrameDecode>& frame)
	{
		// The string path is UTF-8; WIC accepts a Windows UTF-16 filename.
		if (png.empty() || png.find('\0') != std::string::npos ||
			png.size() > static_cast<size_t>(std::numeric_limits<int>::max()))
			return false;
		const int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
			png.data(), static_cast<int>(png.size()), nullptr, 0);
		if (length == 0)
			return false;
		std::wstring filename(length, L'\0');
		if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, png.data(),
			static_cast<int>(png.size()), filename.data(), length) != length)
			return false;

		if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr,
			CLSCTX_INPROC_SERVER, IID_PPV_ARGS(factory.GetAddressOf()))))
			return false;
		ComPtr<IWICBitmapDecoder> decoder;
		if (FAILED(factory->CreateDecoderFromFilename(filename.c_str(), nullptr,
			GENERIC_READ, WICDecodeMetadataCacheOnLoad, decoder.GetAddressOf())))
			return false;
		GUID container{};
		if (FAILED(decoder->GetContainerFormat(&container)) ||
			!IsEqualGUID(container, GUID_ContainerFormatPng) ||
			FAILED(decoder->GetFrame(0, frame.GetAddressOf())))
			return false;
		UINT imageWidth = 0, imageHeight = 0;
		return SUCCEEDED(frame->GetSize(&imageWidth, &imageHeight)) &&
			(!width || imageWidth == width) && (!height || imageHeight == height);
	}

	bool ReadPNG(const std::string& path, bool numerical, UINT& width, UINT& height,
		std::vector<UINT8>& pixels)
	{
		ImageCOM com;
		ComPtr<IWICImagingFactory> factory;
		ComPtr<IWICBitmapFrameDecode> frame;
		if (!com.Ready() || !OpenPNG(path, 0, 0, factory, frame) ||
			FAILED(frame->GetSize(&width, &height))) return false;
		const uint64_t bytes = uint64_t(width) * height * (numerical ? 1 : 4);
		if (!width || !height || bytes > std::numeric_limits<UINT>::max()) return false;
		pixels.resize(static_cast<size_t>(bytes));
		if (numerical)
		{
			GUID format{};
			// Indexed bytes are IDs/data, not colors to convert through a palette.
			if (FAILED(frame->GetPixelFormat(&format)) ||
				(!IsEqualGUID(format, GUID_WICPixelFormat8bppGray) &&
				 !IsEqualGUID(format, GUID_WICPixelFormat8bppIndexed))) return false;
			return SUCCEEDED(frame->CopyPixels(nullptr, width, static_cast<UINT>(bytes), pixels.data()));
		}
		ComPtr<IWICFormatConverter> converter;
		return SUCCEEDED(factory->CreateFormatConverter(converter.GetAddressOf())) &&
			SUCCEEDED(converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppRGBA,
				WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)) &&
			SUCCEEDED(converter->CopyPixels(nullptr, width * 4, static_cast<UINT>(bytes), pixels.data()));
	}
}

VS64::VoxelTerrain::~VoxelTerrain()
{}

bool VS64::VoxelTerrain::loadMap(const std::string& mapName, const std::string& directory)
{
	if (mapName.empty() || mapName.find('\0') != std::string::npos || directory.find('\0') != std::string::npos)
		return false;
	try
	{
		namespace fs = std::filesystem;
		const fs::path name(std::u8string(mapName.begin(), mapName.end()));
		if (name.has_parent_path() || name == "." || name == "..") return false;
		const auto folder = fs::path(std::u8string(directory.begin(), directory.end())) / name;
		auto file = [&](const char* filename) {
			const auto utf8 = (folder / filename).u8string();
			return std::string(utf8.begin(), utf8.end());
		};
		ImageCOM com;
		ComPtr<IWICImagingFactory> factory;
		ComPtr<IWICBitmapFrameDecode> frame;
		UINT width = 0, height = 0;
		if (!com.Ready() || !OpenPNG(file("height.png"), 0, 0, factory, frame) ||
			FAILED(frame->GetSize(&width, &height))) return false;

		// Stage the whole set so a missing or mismatched file cannot leave a
		// mixture of the previous map and the new map in this terrain.
		VoxelTerrain loaded;
		loaded.setSize(width, height);
		if (!loaded.setHeightmapFromPNG(file("height.png")) || !loaded.setColormapFromPNG(file("color.png")))
			return false;
		const bool selection = fs::exists(folder / "detail_selection.png");
		const bool detailHeight = fs::exists(folder / "detail_height_atlas.png");
		const bool detailColor = fs::exists(folder / "detail_color_atlas.png");
		const bool alpha = fs::exists(folder / "detail_alpha_atlas.png");
		if (selection || detailHeight || detailColor || alpha)
		{
			if (!selection || !detailHeight || !detailColor ||
				!loaded.setDetailSelectionFromPNG(file("detail_selection.png")) ||
				!loaded.setDetailHeightmapFromPNG(file("detail_height_atlas.png")) ||
				!loaded.setDetailColormapFromPNG(file("detail_color_atlas.png")) ||
				(alpha && !loaded.setDetailAlphamapFromPNG(file("detail_alpha_atlas.png")))) return false;
		}
		m_width = loaded.m_width; m_height = loaded.m_height;
		m_heightmap = std::move(loaded.m_heightmap);
		m_colormap = std::move(loaded.m_colormap);
		m_detailSelection = std::move(loaded.m_detailSelection);
		m_detailHeightmap = std::move(loaded.m_detailHeightmap);
		m_detailColormap = std::move(loaded.m_detailColormap);
		m_detailAlpha = std::move(loaded.m_detailAlpha);
		m_detailWidth = loaded.m_detailWidth; m_detailHeight = loaded.m_detailHeight;
		++m_mapsRevision; ++m_detailRevision;
		return true;
	}
	catch (const std::filesystem::filesystem_error&)
	{
		return false;
	}
}

void VS64::VoxelTerrain::setSize(UINT width, UINT height)
{
	if (width != m_width || height != m_height)
	{
		m_heightmap.clear();
		m_colormap.clear();
		m_detailSelection.clear();
		++m_detailRevision;
		++m_mapsRevision;
	}
	m_width = width;
	m_height = height;
}

bool VS64::VoxelTerrain::setHeightmapFromPNG(std::string png)
{
	const uint64_t count = uint64_t(m_width) * m_height;
	if (m_width == 0 || m_height == 0 || count > std::numeric_limits<UINT>::max())
		return false;

	ImageCOM com;
	ComPtr<IWICImagingFactory> factory;
	ComPtr<IWICBitmapFrameDecode> frame;
	if (!com.Ready() || !OpenPNG(png, m_width, m_height, factory, frame))
		return false;
	GUID format{};
	// Height is numerical data: do not silently convert RGB or 16-bit heights.
	if (FAILED(frame->GetPixelFormat(&format)) ||
		!IsEqualGUID(format, GUID_WICPixelFormat8bppGray))
		return false;

	m_heightmap.resize(static_cast<size_t>(count));
	if (FAILED(frame->CopyPixels(nullptr, m_width, static_cast<UINT>(count), m_heightmap.data())))
	{
		m_heightmap.clear();
		++m_mapsRevision;
		return false;
	}
	++m_mapsRevision;
	return true;
}

bool VS64::VoxelTerrain::setColormapFromPNG(std::string png)
{
	const uint64_t count = uint64_t(m_width) * m_height;
	if (m_width == 0 || m_height == 0 ||
		count > std::numeric_limits<UINT>::max() / sizeof(UINT32))
		return false;

	ImageCOM com;
	ComPtr<IWICImagingFactory> factory;
	ComPtr<IWICBitmapFrameDecode> frame;
	if (!com.Ready() || !OpenPNG(png, m_width, m_height, factory, frame))
		return false;
	ComPtr<IWICFormatConverter> converter;
	if (FAILED(factory->CreateFormatConverter(converter.GetAddressOf())) ||
		FAILED(converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppRGBA,
			WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom)))
		return false;

	m_colormap.resize(static_cast<size_t>(count));
	if (FAILED(converter->CopyPixels(nullptr, m_width * sizeof(UINT32),
		static_cast<UINT>(count * sizeof(UINT32)), reinterpret_cast<BYTE*>(m_colormap.data()))))
	{
		m_colormap.clear();
		++m_mapsRevision;
		return false;
	}
	++m_mapsRevision;
	return true;
}

void VS64::VoxelTerrain::setHeightScale(float metersPerStep)
{
	if (!std::isfinite(metersPerStep) || metersPerStep < 0.0f)
		throw std::invalid_argument("Height scale must be finite and nonnegative.");
	if (m_height_scale != metersPerStep)
	{
		m_height_scale = metersPerStep;
		++m_mapsRevision; // Uploaded heights are stored in meters.
	}
}

void VS64::VoxelTerrain::setScale(float metersPerSample)
{
	if (!std::isfinite(metersPerSample) || metersPerSample <= 0.0f)
		throw std::invalid_argument("Terrain spacing must be finite and positive.");
	m_scale = metersPerSample;
}

void VS64::VoxelTerrain::setSplatSize(UINT8 pixels)
{
	if (!pixels)
		throw std::invalid_argument("Splat size must be at least one pixel.");
	m_ssTargetSize = pixels;
}

void VS64::VoxelTerrain::setColumnSize(UINT8 pixels)
{
	if (!pixels)
		throw std::invalid_argument("Column size must be at least one pixel.");
	m_columnSize = pixels;
}

void VS64::VoxelTerrain::setTimeOfDay(float hours)
{
	if (!std::isfinite(hours)) throw std::invalid_argument("Invalid solar time.");
	m_hours=std::fmod(hours,24.f);
	if (m_hours<0) m_hours+=24.f;
}

DirectX::XMFLOAT3 VS64::VoxelTerrain::sunDirectionAt(float hours)
{
	// Equinoctial arc at 14 degrees latitude. Orient sunset toward the strand.
	const float angle=(hours-12)*DirectX::XM_PI/12;
	constexpr float west=-2.26f, tilt=14*DirectX::XM_PI/180;
	const float w=std::sin(angle),n=std::cos(angle)*std::sin(tilt);
	return {w*std::sin(west)+n*std::cos(west), std::cos(angle)*std::cos(tilt),
		w*std::cos(west)-n*std::sin(west)};
}

void VS64::VoxelTerrain::setPlanetRadius(float meters)
{
	if (!std::isfinite(meters) || meters<0) throw std::invalid_argument("Invalid planet radius.");
	m_radius=meters;
}

void VS64::VoxelTerrain::setRenderMode(TerrainRenderMode mode)
{
	if (mode!=TerrainRenderMode::Splats && mode!=TerrainRenderMode::CooperativeColumns)
		throw std::invalid_argument("Unknown terrain render mode.");
	m_renderMode=mode;
}

void VS64::VoxelTerrain::setTiling(bool enabled)
{
	if (m_tiling != enabled)
	{
		m_tiling = enabled;
		++m_mapsRevision; // Length and selection-edge bounds now wrap too.
	}
}

void VS64::VoxelTerrain::setMaxRenderDistance(float meters)
{
	if (!std::isfinite(meters) || meters < 0)
		throw std::invalid_argument("Terrain render distance must be finite and nonnegative.");
	m_maxRenderDistance = meters;
}

void VS64::VoxelTerrain::Render(Renderer& renderer) const
{
	renderer.DrawTerrain(*this);
}

void VS64::VoxelTerrain::setSplatSpacingRatio(float ratio)
{
	if (!std::isfinite(ratio) || ratio < 0.125f || ratio > 1.0f)
		throw std::invalid_argument("Splat spacing ratio must be between 0.125 and 1.");
	m_splatSpacingRatio = ratio;
}

bool VS64::VoxelTerrain::acceptsDetailAtlas(UINT width, UINT height) const
{
	if (!width || !height || width % 64 || height % 64 ||
		uint64_t(width / 64) * (height / 64) > 256) return false;
	if (m_detailWidth && (width != m_detailWidth || height != m_detailHeight)) return false;
	const UINT tileCount = (width / 64) * (height / 64);
	for (auto id : m_detailSelection) if (id >= tileCount) return false;
	return true;
}

bool VS64::VoxelTerrain::setDetailSelectionFromPNG(std::string png)
{
	UINT width = 0, height = 0;
	std::vector<UINT8> bytes;
	if (!ReadPNG(png, true, width, height, bytes) || width != m_width || height != m_height) return false;
	const UINT count = (m_detailWidth / 64) * (m_detailHeight / 64);
	if (count) for (auto id : bytes) if (id >= count) return false;
	m_detailSelection = std::move(bytes);
	++m_detailRevision;
	return true;
}

bool VS64::VoxelTerrain::setDetailHeightmapFromPNG(std::string png)
{
	UINT width = 0, height = 0;
	std::vector<UINT8> bytes;
	if (!ReadPNG(png, true, width, height, bytes) || !acceptsDetailAtlas(width, height)) return false;
	m_detailHeightmap = std::move(bytes);
	m_detailWidth = width; m_detailHeight = height;
	++m_detailRevision;
	return true;
}

bool VS64::VoxelTerrain::setDetailColormapFromPNG(std::string png)
{
	UINT width = 0, height = 0;
	std::vector<UINT8> bytes;
	if (!ReadPNG(png, false, width, height, bytes) || !acceptsDetailAtlas(width, height)) return false;
	std::vector<UINT32> colors(bytes.size() / 4);
	std::memcpy(colors.data(), bytes.data(), bytes.size());
	m_detailColormap = std::move(colors);
	m_detailWidth = width; m_detailHeight = height;
	++m_detailRevision;
	return true;
}

bool VS64::VoxelTerrain::setDetailAlphamapFromPNG(std::string png)
{
	UINT width = 0, height = 0;
	std::vector<UINT8> bytes;
	if (!ReadPNG(png, true, width, height, bytes) || !acceptsDetailAtlas(width, height)) return false;
	m_detailAlpha = std::move(bytes);
	m_detailWidth = width; m_detailHeight = height;
	++m_detailRevision;
	return true;
}

void VS64::VoxelTerrain::setLOD0Radius(float meters)
{
	if (!std::isfinite(meters) || meters <= 0) throw std::invalid_argument("LOD 0 radius must be finite and positive.");
	m_lod0Radius = meters;
}

void VS64::VoxelTerrain::setLODOrigin(const DirectX::XMFLOAT3& position)
{
	if (!std::isfinite(position.x) || !std::isfinite(position.y) || !std::isfinite(position.z))
		throw std::invalid_argument("LOD origin must be finite.");
	setLODWorldOrigin({{},position});
}

void VS64::VoxelTerrain::setLODWorldOrigin(WorldPosition position)
{
	position.Normalize(); m_lodOrigin=position.local; m_lodOriginChunk=position.chunk;
	m_hasLODOrigin=true;
}

void VS64::VoxelTerrain::setLODOverlap(float meters)
{
	if (!std::isfinite(meters) || meters < 0) throw std::invalid_argument("LOD overlap must be finite and nonnegative.");
	m_lodOverlap = meters;
}

