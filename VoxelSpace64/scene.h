#pragma once

#include <DirectXMath.h>
#include <vector>
#include <memory>
#include <utility>
#include "renderer.h"
#include "worldPosition.h"

namespace VS64
{
	class SceneObject;

	struct Transform
	{
		DirectX::XMFLOAT3 position = { 0.0f, 0.0f, 0.0f };
		DirectX::XMFLOAT3 rotation = { 0.0f, 0.0f, 0.0f };
		DirectX::XMFLOAT3 scale = { 1.0f, 1.0f, 1.0f };
		ChunkCoordinate chunk{};
		WorldPosition GetWorldPosition() const
		{
			WorldPosition result{chunk,position}; result.Normalize(); return result;
		}
		void NormalizePosition()
		{
			const auto p=GetWorldPosition(); chunk=p.chunk; position=p.local;
		}
		void SetWorldPosition(WorldPosition value)
		{
			value.Normalize(); chunk=value.chunk; position=value.local;
		}
		void SetWorldPosition(double x,double y,double z)
		{
			if(!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)) throw std::invalid_argument("Position must be finite.");
			const double cx=std::floor(x/ChunkSize),cz=std::floor(z/ChunkSize);
			if(cx < -9223372036854775808.0 || cx >= 9223372036854775808.0 || cz < -9223372036854775808.0 || cz >= 9223372036854775808.0)
				throw std::out_of_range("Position exceeds the chunk address range.");
			SetWorldPosition({{int64_t(cx),int64_t(cz)},{float(x-cx*ChunkSize),float(y),float(z-cz*ChunkSize)}});
		}

		DirectX::XMMATRIX GetMatrix(const WorldPosition& origin = {}) const
		{
			using namespace DirectX;
			const auto relative=GetWorldPosition().RelativeTo(origin);
			XMMATRIX translationMatrix = XMMatrixTranslation(relative.x, relative.y, relative.z);
			XMMATRIX rotationMatrix = XMMatrixRotationRollPitchYaw(rotation.x, rotation.y, rotation.z);
			XMMATRIX scaleMatrix = XMMatrixScaling(scale.x, scale.y, scale.z);
			return scaleMatrix * rotationMatrix * translationMatrix;
		}
	};

	struct Vertex
	{
		DirectX::XMFLOAT3 position;
		DirectX::XMFLOAT3 color;
	};

	enum class MeshRenderMode
	{
		Triangles, // Groups of three vertices, filled.
		Wireframe, // Groups of three vertices, triangle edges only.
		Lines      // Groups of two vertices, independent line segments.
	};

	struct Mesh
	{
		std::vector<Vertex> vertices;
		MeshRenderMode renderMode = MeshRenderMode::Triangles;
	};

	class Scene
	{
	public:
		std::vector<std::unique_ptr<SceneObject>>& GetObjects() { return objects; }

		template<typename T, typename... Args>
		T& Create(Args&&... args)
		{
			auto object = std::make_unique<T>(
				std::forward<Args>(args)...
			);

			T& reference = *object;

			objects.push_back(std::move(object));

			return reference;
		}
	private:
		std::vector<std::unique_ptr<class SceneObject>> objects;
	};

	class SceneObject
	{
	public:
		virtual ~SceneObject() = default;

		bool active = true;
		Transform transform;
		ChunkCoordinate getCurrentChunk() const { return transform.GetWorldPosition().chunk; }

		virtual void Render(Renderer& renderer) const {}
	};

	// scene objects ----------------

	class MeshObject : public SceneObject
	{
	public:
		std::shared_ptr<Mesh> mesh;

		void Render(Renderer& renderer) const override
		{
			if (mesh)
				renderer.DrawMesh(*this);
		}
	};

	class Camera : public SceneObject
	{
	public:
		float fov = DirectX::XM_PIDIV4;
		float nearPlane = 0.1f;
		float farPlane = 1000.0f;

		DirectX::XMMATRIX GetViewMatrix() const;
		DirectX::XMMATRIX GetViewMatrix(const WorldPosition& origin) const;

		//DirectX::XMMATRIX LookAt(const DirectX::XMFLOAT3& target, const DirectX::XMFLOAT3& up = { 0, 1, 0 }) const;

		// Reverse-Z: nearPlane maps to depth 1, farPlane to depth 0.
		DirectX::XMMATRIX GetProjectionMatrix(float aspectRatio) const;
	};
}
