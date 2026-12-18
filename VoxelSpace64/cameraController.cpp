#include "pch.h"
#include "cameraController.h"
#include "scene.h"
#include "voxelTerrain.h"
#include <cmath>
#include <stdexcept>
#include <algorithm>

namespace VS64
{
    void CameraController::ToggleMovementMode()
    {
        mode = mode == CameraMovementMode::WorldUp
            ? CameraMovementMode::CameraUp : CameraMovementMode::WorldUp;
    }

    void CameraController::ToggleTravelMode()
    {
        travelMode=travelMode==CameraTravelMode::Fly?CameraTravelMode::Walk:CameraTravelMode::Fly;
        m_positionRemainder={};m_groundReady=false;
    }
    void CameraController::SetWalkingTerrain(const VoxelTerrain* terrain)
    {
        m_walkingTerrain=terrain;
        m_groundLifetime=terrain?terrain->m_lifetime:std::weak_ptr<const unsigned char>{};
        m_groundReady=false;
    }

    void CameraController::Update(Camera& camera, const InputState& input, float deltaTime) const
    {
        if (!input.Focused())
            return;

        using namespace DirectX;
        auto& transform = camera.transform;
        transform.NormalizePosition();
        if (m_lastCamera != &camera || transform.position.x != m_lastPosition.x ||
            transform.position.y != m_lastPosition.y || transform.position.z != m_lastPosition.z || transform.chunk != m_lastChunk)
            m_positionRemainder = {};
        m_lastCamera = &camera;
        const auto mouse = input.MouseDelta();
        transform.rotation.y = XMScalarModAngle(transform.rotation.y + mouse.x * mouseSensitivity);
        const float pitchLimit = XM_PIDIV2 - 0.01f;
        transform.rotation.x = std::clamp(
            transform.rotation.x + mouse.y * mouseSensitivity * (invertMouseY ? -1.0f : 1.0f),
            -pitchLimit, pitchLimit);

        const float right = static_cast<float>(input.KeyDown(bindings.right)) - input.KeyDown(bindings.left);
        const float forward = static_cast<float>(input.KeyDown(bindings.forward)) - input.KeyDown(bindings.backward);
        const bool walking=travelMode==CameraTravelMode::Walk;
        const float up = walking?0.0f:static_cast<float>(input.KeyDown(bindings.up)) - input.KeyDown(bindings.down);
        const auto rotation = mode == CameraMovementMode::WorldUp
            ? XMMatrixRotationY(transform.rotation.y)
            : XMMatrixRotationRollPitchYaw(transform.rotation.x, transform.rotation.y, transform.rotation.z);
        auto direction = XMVector3TransformNormal(XMVectorSet(right, up, forward, 0.0f), rotation);
        if(walking)direction=XMVectorSetY(direction,0);
        XMFLOAT3 movement{};
        if (XMVectorGetX(XMVector3LengthSq(direction)) > 0.0f)
        {
            const float speed = (walking?walkSpeed:moveSpeed) * (input.KeyDown(bindings.boost) ? boostMultiplier : 1.0f);
            // Bound the walking query sweep after a long stalled frame.
            const float dt=walking?std::min(deltaTime,.25f):deltaTime;
            XMStoreFloat3(&movement, XMVectorScale(XMVector3Normalize(direction), speed * dt));
        }
        auto advance=[](Transform& target,XMFLOAT3& remainder,const XMFLOAT3& delta) {
            auto axis=[](float& position,float& rem,float step) {
                const double exact=double(rem)+step;
                const float next=float(double(position)+exact);
                rem=float(exact-(double(next)-position));position=next;
            };
            axis(target.position.x,remainder.x,delta.x);axis(target.position.y,remainder.y,delta.y);axis(target.position.z,remainder.z,delta.z);
            const WorldPosition before{target.chunk,target.position};target.NormalizePosition();
            const auto lost=before.Difference({target.chunk,target.position});remainder.x+=float(lost.x);remainder.z+=float(lost.z);
        };
        m_groundReady=false;
        if(!walking) advance(transform,m_positionRemainder,movement);
        else if(m_walkingTerrain && !m_groundLifetime.expired())
        {
            if(!std::isfinite(eyeHeight) || eyeHeight<=0 || !std::isfinite(walkSpeed) || walkSpeed<0 ||
                !std::isfinite(maxWalkSlopeDegrees) || maxWalkSlopeDegrees<0 || maxWalkSlopeDegrees>=90)
                throw std::invalid_argument("Invalid walking controller settings.");
            const auto start=transform.GetWorldPosition();
            auto ground=m_walkingTerrain->sampleGround(start);
            if(ground)
            {
                m_groundReady=true;
                auto candidate=transform;auto remainder=m_positionRemainder;remainder.y=0;
                advance(candidate,remainder,movement);
                const auto finish=candidate.GetWorldPosition();const auto delta=finish.Difference(start);
                const double distance=std::hypot(delta.x,delta.z);
                const size_t steps=std::max(size_t(1),size_t(std::ceil(distance/.25)));
                const float radians=maxWalkSlopeDegrees*XM_PI/180;
                const float minimumNormal=std::cos(radians),maximumGrade=std::tan(radians);
                WorldPosition accepted=start; bool blocked=false;
                for(size_t step=1;step<=steps;++step)
                {
                    WorldPosition probe=start;
                    if(step==steps)probe=finish;
                    else {probe.local.x+=float(delta.x*step/steps);probe.local.z+=float(delta.z*step/steps);probe.Normalize();}
                    auto next=m_walkingTerrain->sampleGround(probe);
                    if(!next) {blocked=true;break;}
                    const auto segment=probe.Difference(accepted);
                    const double horizontal=std::hypot(segment.x,segment.z);
                    const double rise=double(next->position.local.y)-ground->position.local.y;
                    const double uphill=-next->normal.x*segment.x-next->normal.z*segment.z;
                    if(limitWalkSlope && ((next->normal.y<minimumNormal && uphill>1.e-9) ||
                        (horizontal>0 && rise>horizontal*maximumGrade+1.e-4))) {blocked=true;break;}
                    accepted=probe;ground=next;
                }
                accepted.local.y=ground->position.local.y+eyeHeight;
                transform.SetWorldPosition(accepted);
                m_positionRemainder=blocked?XMFLOAT3{}:remainder;
            }
            else m_positionRemainder={};
        }
        m_lastPosition = transform.position;
        m_lastChunk = transform.chunk;
    }
}
