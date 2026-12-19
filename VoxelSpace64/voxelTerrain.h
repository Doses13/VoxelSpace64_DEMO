#pragma once

#include "scene.h"
#include <vector>
#include <string>
#include <cstdint>
#include <memory>
#include <utility>
#include <optional>
#include <array>

namespace VS64
{
    class TerrainGenerator;
    struct TerrainGroundSample
    {
        WorldPosition position;
        DirectX::XMFLOAT3 normal{0,1,0};
    };
	// Columns sweep an angular image, then resolve color and depth.
	enum class TerrainRenderMode { Splats, CooperativeColumns };
	class VoxelTerrain : public SceneObject
	{
	public:
		VoxelTerrain() = default;
		VoxelTerrain(const VoxelTerrain& copy) = delete;
		VoxelTerrain& operator=(const VoxelTerrain& move) = delete;
		~VoxelTerrain();

		// Load directory/mapName/{height,color,detail_*}.png; infer dimensions.
		// Paths are UTF-8. A failed load preserves the current maps and settings.
		bool loadMap(const std::string& mapName, const std::string& directory);
		// A generator overrides loaded maps. nullptr restores those maps.
		void setGenerator(std::shared_ptr<TerrainGenerator> generator) { m_generator = std::move(generator); }
		const std::shared_ptr<TerrainGenerator>& getGenerator() const { return m_generator; }
		// Interpolated bare ground, without grass/detail stamps or water flattening.
		// Missing/stale generated maps queue a request and return no sample.
		// Supports upright terrain, including yaw, scale and chunk translation.
		std::optional<TerrainGroundSample> sampleGround(WorldPosition position) const;
		// Water remains a display surface over the raw generated bed.
		void setSeaSurface(bool enabled) { m_seaSurface = enabled; }
		bool getSeaSurface() const { return m_seaSurface; }
		void setFlora(bool enabled) { m_flora = enabled; }
		bool getFlora() const { return m_flora; }
		// Same scatter and draw ranges, with every site using its source mesh.
		void setFloraReference(bool enabled) { m_floraReference = enabled; }
		bool getFloraReference() const { return m_floraReference; }
		void setFloraDetailScale(float scale) { m_floraDetailScale = scale; }
		float getFloraDetailScale() const { return m_floraDetailScale; }
		// The caller supplies time, so captures can freeze or replay a breeze.
		void setWindTime(float seconds) { m_windTime = seconds; }
		// One generated terrain defines the atmosphere for the scene.
		void setAtmosphere(bool enabled) { m_atmosphere = enabled; }
		bool getAtmosphere() const { return m_atmosphere; }
		void setWeatherTime(float seconds) { m_weatherTime = seconds; }
		void setTimeOfDay(float hours);
		float getTimeOfDay() const { return m_hours; }
		DirectX::XMFLOAT3 getSunDirection() const { return sunDirectionAt(m_hours); }
		static DirectX::XMFLOAT3 sunDirectionAt(float hours);
		static constexpr float EarthRadius = 6371000.f;
		// Generated terrain in local meters. Zero restores the flat projection.
		void setPlanetRadius(float meters);
		float getPlanetRadius() const { return m_radius; }
		// Changing modes reuses the resident maps and preserves both size settings.
		void setRenderMode(TerrainRenderMode mode);
		TerrainRenderMode getRenderMode() const { return m_renderMode; }
		void setSize(UINT width, UINT height);
		bool setHeightmapFromPNG(std::string png);
		bool setColormapFromPNG(std::string png);
		// Selection bytes address 64x64 tiles in the matching detail atlases.
		bool setDetailSelectionFromPNG(std::string png);
		bool setDetailHeightmapFromPNG(std::string png);
		bool setDetailColormapFromPNG(std::string png);
		// Optional override; otherwise the detail color PNG's alpha is used.
		bool setDetailAlphamapFromPNG(std::string png);
		void setLOD0Radius(float meters);
		float getLOD0Radius() const { return m_lod0Radius; }
		void setLODOverlap(float meters);
		float getLODOverlap() const { return m_lodOverlap; }
		// Defaults to the rendering camera; supply a player position if separate.
		void setLODOrigin(const DirectX::XMFLOAT3& position);
		void setLODWorldOrigin(WorldPosition position);
		void useCameraLODOrigin() { m_hasLODOrigin = false; }
		void setHeightScale(float metersPerStep);
		void setScale(float metersPerSample);
		// Repeat the entire base map and its detail selection in X/Z.
		void setTiling(bool enabled);
		bool getTiling() const { return m_tiling; }
		// World-space radius from the LOD origin. Zero uses only camera clipping.
		void setMaxRenderDistance(float meters);
		float getMaxRenderDistance() const { return m_maxRenderDistance; }
		// Target screen width; source-limited close-up splats can grow to cover
		// their texel footprint. Sampling stops at four centers per source texel.
		void setSplatSize(UINT8 pixels);
		UINT8 getSplatSize() const { return m_ssTargetSize; }
		void setColumnSize(UINT8 pixels);
		UINT8 getColumnSize() const { return m_columnSize; }
		// 1 = spacing from half to one splat width; smaller ratios request more overlap.
		void setSplatSpacingRatio(float ratio);
		void Render(Renderer& renderer) const override;

	private:
		friend class Renderer;
		friend class CameraController;
        struct Stem { DirectX::XMFLOAT3 a,b; float radius; };
        struct Walker
        {
            bool active=false;
            WorldPosition origin{},feet{};
            float height=0;
            std::vector<DirectX::XMFLOAT4> shrubs;
            std::vector<Stem> stems; // Relative to the last scatter readback.
            std::array<WorldPosition,10> trail{};
            unsigned count=0;
            float elapsed=0;
        };
        mutable Walker m_walker;
		std::shared_ptr<TerrainGenerator> m_generator;
		bool m_seaSurface = false;
		bool m_flora = false, m_floraReference = false;
		float m_floraDetailScale = 1.f;
		float m_windTime = 0;
		bool m_atmosphere = false;
		float m_weatherTime = 0;
		float m_hours = 15.f, m_radius = 0;
		// Lets the renderer discard GPU data safely when a scene object disappears.
		std::shared_ptr<const unsigned char> m_lifetime = std::make_shared<const unsigned char>(0);
		uint64_t m_mapsRevision = 1;
		std::vector<UINT8> m_heightmap;
		std::vector<UINT32> m_colormap;
		std::vector<UINT8> m_detailSelection, m_detailHeightmap, m_detailAlpha;
		std::vector<UINT32> m_detailColormap;
		UINT m_detailWidth = 0, m_detailHeight = 0;
		uint64_t m_detailRevision = 1;
		bool acceptsDetailAtlas(UINT width, UINT height) const;
		float m_lod0Radius = 4.0f; // Subsequent radii double in world meters.
		float m_lodOverlap = 1.0f; // Extend each outer LOD inward across the seam.
		DirectX::XMFLOAT3 m_lodOrigin{};
		ChunkCoordinate m_lodOriginChunk{};
		bool m_hasLODOrigin = false;

		UINT m_height = 0;
		UINT m_width = 0;

		float m_height_scale = 0.5;	// vertical amount in meters per pixel step
		float m_scale = 1;			// horizontal scale of map in meters per pixel

		UINT8 m_ssTargetSize = 8;	// splat width/minimum height
		UINT8 m_columnSize = 8;	// cooperative column target width
		float m_splatSpacingRatio = 0.8f;
		bool m_tiling = false;
		float m_maxRenderDistance = 0;
		TerrainRenderMode m_renderMode = TerrainRenderMode::CooperativeColumns;

	};
}
