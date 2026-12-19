#pragma once

#include "input.h"
#include <DirectXMath.h>
#include "worldPosition.h"
#include <memory>

namespace VS64
{
    class Camera;
    class VoxelTerrain;
    enum class CameraTravelMode {Fly,Walk};

    enum class CameraMovementMode
    {
        WorldUp, // Horizontal WASD; up/down follows the world's Y axis.
        CameraUp // All movement follows the camera's complete orientation.
    };

    struct CameraBindings
    {
        Key forward = Key::W;
        Key backward = Key::S;
        Key left = Key::A;
        Key right = Key::D;
        Key up = Key::Space;
        Key down = Key::Shift;
        Key boost = Key::Control;
    };

    class CameraController
    {
    public:
        CameraMovementMode mode = CameraMovementMode::WorldUp;
        CameraBindings bindings;
        float moveSpeed = 2.0f; // World units per second.
        float boostMultiplier = 3.0f;
        float mouseSensitivity = 0.002f; // Radians per mouse count.
        bool invertMouseY = false;
        CameraTravelMode travelMode=CameraTravelMode::Fly;
        float walkSpeed=1.4f;
        float eyeHeight=2.0f;
        float crouchHeight=1.1f, crouchSpeed=.85f;
        float jumpHeight=.48f, gravity=9.81f;
        float bodyRadius=.30f, stepHeight=.35f, bobAmplitude=.009f;
        bool limitWalkSlope=true;
        float maxWalkSlopeDegrees=45.0f;

        // The game chooses the camera, input, delta time, and when to run this.
        void Update(Camera& camera, const InputState& input, float deltaTime) const;
        void ToggleMovementMode();
        void ToggleTravelMode();
        void SetWalkingTerrain(const VoxelTerrain* terrain);
        bool IsGroundReady() const {return m_groundReady;}

    private:
        // Retain movements smaller than a float position's precision far from
        // the origin. External position changes start a fresh accumulation.
        mutable const Camera* m_lastCamera = nullptr;
        mutable DirectX::XMFLOAT3 m_lastPosition{}, m_positionRemainder{};
        mutable ChunkCoordinate m_lastChunk{};
        const VoxelTerrain* m_walkingTerrain=nullptr;
        std::weak_ptr<const unsigned char> m_groundLifetime;
        struct WalkState
        {
            WorldPosition feet{};
            float vx=0,vz=0,vy=0,height=0,phase=0,stride=0,landing=0,suspension=0;
            bool grounded=true;
        };
        mutable WalkState m_walk;
        mutable bool m_groundReady=false;
        void StopWalking();
    };
}
