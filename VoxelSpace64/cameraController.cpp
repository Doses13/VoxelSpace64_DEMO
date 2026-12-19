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

    void CameraController::StopWalking()
    {
        if(m_walkingTerrain && !m_groundLifetime.expired()) m_walkingTerrain->m_walker.active=false;
        m_groundReady=false;
    }

    void CameraController::ToggleTravelMode()
    {
        StopWalking();
        travelMode=travelMode==CameraTravelMode::Fly?CameraTravelMode::Walk:CameraTravelMode::Fly;
        m_positionRemainder={};m_groundReady=false;
    }
    void CameraController::SetWalkingTerrain(const VoxelTerrain* terrain)
    {
        StopWalking();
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
        {
            m_positionRemainder = {};
            m_groundReady=false;
        }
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
        const auto rotation = walking || mode == CameraMovementMode::WorldUp
            ? XMMatrixRotationY(transform.rotation.y)
            : XMMatrixRotationRollPitchYaw(transform.rotation.x, transform.rotation.y, transform.rotation.z);
        auto direction = XMVector3TransformNormal(XMVectorSet(right, up, forward, 0.0f), rotation);
        if(walking)direction=XMVectorSetY(direction,0);
        XMFLOAT3 movement{};
        if (XMVectorGetX(XMVector3LengthSq(direction)) > 0.0f)
        {
            const float speed = walking && input.KeyDown(bindings.down) ? crouchSpeed :
                (walking?walkSpeed:moveSpeed) * (input.KeyDown(bindings.boost) ? boostMultiplier : 1.0f);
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
        const bool wasReady=m_groundReady;
        m_groundReady=false;
        if(!walking) advance(transform,m_positionRemainder,movement);
        else if(m_walkingTerrain && !m_groundLifetime.expired())
        {
            if(!std::isfinite(eyeHeight) || eyeHeight<=0 || !std::isfinite(walkSpeed) || walkSpeed<0 ||
                !std::isfinite(maxWalkSlopeDegrees) || maxWalkSlopeDegrees<0 || maxWalkSlopeDegrees>=90)
                throw std::invalid_argument("Invalid walking controller settings.");
            const auto start=wasReady?m_walk.feet:transform.GetWorldPosition();
            auto ground=m_walkingTerrain->sampleGround(start);
            if(ground)
            {
                auto& state=m_walk;
                auto& player=m_walkingTerrain->m_walker;
                if(!wasReady)
                {
                    state={};
                    state.feet=start;
                    state.feet.local.y=ground->position.local.y;
                    state.height=eyeHeight;
                    player.count=0;
                    player.elapsed=0;
                }
                m_groundReady=true;
                const float dt=std::clamp(deltaTime,0.f,.25f);
                const bool crouching=input.KeyDown(bindings.down);
                float targetHeight=crouching?std::min(eyeHeight,crouchHeight):eyeHeight;
                const float grade=std::tan(maxWalkSlopeDegrees*XM_PI/180);
                float mobility=1;
                if(m_walkingTerrain->m_flora && state.grounded)
                {
                    const auto rel=state.feet.Difference(player.origin);
                    for(auto bush:player.shrubs)
                    {
                        if(std::abs(rel.y-bush.y)>bush.w+.5f) continue;
                        float distance=float(std::hypot(rel.x-bush.x,rel.z-bush.z));
                        mobility=std::min(mobility,.56f+.44f*distance/(bodyRadius+bush.w));
                    }
                }
                bool jump=input.KeyPressed(bindings.up) && state.grounded;
                const int steps=std::max(1,int(std::ceil(dt*120)));
                const float tick=dt/steps;
                float travelled=0;
                // Clip the stem to the player's vertical span, then take
                // the nearest horizontal point on the remaining segment.
                auto saturate01=[](float a){return std::clamp(a,0.f,1.f);};
                auto contact=[&](WorldPosition& feet,float height,bool resolve) {
                    bool hit=false;
                    if(!m_walkingTerrain->m_flora) return false;
                    auto rel=feet.Difference(player.origin);
                    for(const auto& stem:player.stems)
                    {
                        auto a=stem.a,b=stem.b;
                        if(a.y>b.y) std::swap(a,b);
                        float bottom=float(rel.y)+.05f-stem.radius;
                        float top=float(rel.y)+height+.12f+stem.radius;
                        if(a.y>top || b.y<bottom) continue;
                        float dy=b.y-a.y;
                        float lo=dy>0?saturate01((bottom-a.y)/dy):0;
                        float hi=dy>0?saturate01((top-a.y)/dy):1;
                        float dx=b.x-a.x,dz=b.z-a.z;
                        float x=float(rel.x)-a.x,z=float(rel.z)-a.z;
                        float t=std::clamp((x*dx+z*dz)/std::max(.000001f,dx*dx+dz*dz),lo,hi);
                        x-=t*dx;z-=t*dz;
                        float radius=bodyRadius+stem.radius;
                        if(x*x+z*z>=radius*radius-.00001f) continue;
                        if(!resolve) return true;
                        hit=true;
                        float len=std::hypot(x,z);
                        if(len<.0001f) {x=1;z=0;}
                        else {x/=len;z/=len;}
                        feet.local.x+=x*(radius-len);
                        feet.local.z+=z*(radius-len);
                        feet.Normalize();
                        rel=feet.Difference(player.origin);
                        float into=std::min(0.f,state.vx*x+state.vz*z);
                        state.vx-=into*x; state.vz-=into*z;
                    }
                    return hit;
                };
                for(int i=0;i<steps;++i)
                {
                    const float height=std::lerp(state.height,targetHeight,1-std::exp(-14*tick));
                    if(height<=state.height || !contact(state.feet,height,false)) state.height=height;
                    float response=1-std::exp(-(state.grounded?19.f:3.f)*tick);
                    float dx=dt>0?mobility*movement.x/dt:0,dz=dt>0?mobility*movement.z/dt:0;
                    state.vx=std::lerp(state.vx,dx,response);
                    state.vz=std::lerp(state.vz,dz,response);
                    if(jump)
                    {
                        state.vy=std::sqrt(2*gravity*jumpHeight);
                        state.grounded=false;
                        jump=false;
                    }
                    auto next=state.feet; // Keep visual offsets out of the collision sweep.
                    next.local.x+=state.vx*tick;
                    next.local.z+=state.vz*tick;
                    next.Normalize();
                    contact(next,state.height,true);
                    auto floor=m_walkingTerrain->sampleGround(next);
                    if(!floor) break;
                    float rise=floor->position.local.y-state.feet.local.y;
                    auto delta=next.Difference(state.feet);
                    float horizontal=float(std::hypot(delta.x,delta.z));
                    if(limitWalkSlope && rise>horizontal*grade+.0001f &&
                       (rise>stepHeight || floor->normal.y<std::cos(maxWalkSlopeDegrees*XM_PI/180)))
                    {
                        // Remove uphill motion and try the contour.
                        auto n=floor->normal;
                        float v=std::min(0.f,n.x*state.vx+n.z*state.vz)/std::max(.0001f,n.x*n.x+n.z*n.z);
                        state.vx-=n.x*v; state.vz-=n.z*v;
                        next=state.feet;
                        next.local.x+=state.vx*tick; next.local.z+=state.vz*tick;
                        next.Normalize();
                        contact(next,state.height,true);
                        floor=m_walkingTerrain->sampleGround(next);
                        if(!floor || floor->position.local.y>state.feet.local.y+grade*tick*std::hypot(state.vx,state.vz)+.0001f)
                        {
                            next=state.feet;
                            floor=ground;
                        }
                    }
                    float bed=floor->position.local.y;
                    float oldY=state.feet.local.y;
                    if(state.grounded && oldY-bed<=stepHeight)
                    {
                        next.local.y=bed;
                        state.suspension=std::clamp(state.suspension+oldY-bed,-.17f,.17f);
                    }
                    else
                    {
                        state.grounded=false;
                        next.local.y+=(state.vy-.5f*gravity*tick)*tick;
                        state.vy-=gravity*tick;
                        if(next.local.y>oldY && contact(next,state.height,false))
                        {
                            next.local.y=oldY;
                            state.vy=0;
                        }
                        if(next.local.y<=bed)
                        {
                            next.local.y=bed;
                            state.landing=std::min(.085f,-state.vy*.012f);
                            state.vy=0;
                            state.grounded=true;
                        }
                    }
                    delta=next.Difference(state.feet);
                    if(state.grounded) travelled+=float(std::hypot(delta.x,delta.z));
                    state.feet=next;
                    ground=floor;
                    state.suspension*=std::exp(-22*tick);
                    state.landing*=std::exp(-12*tick);
                }
                state.phase=std::fmod(state.phase+travelled*XM_PI/.78f,XM_2PI);
                state.stride=std::lerp(state.stride,std::min(1.f,travelled/std::max(.001f,dt*walkSpeed)),1-std::exp(-15*dt));
                auto view=state.feet;
                float sway=.007f*state.stride*std::sin(state.phase);
                view.local.x+=sway*std::cos(transform.rotation.y);
                view.local.z-=sway*std::sin(transform.rotation.y);
                view.local.y+=state.height+state.suspension-state.landing+
                    bobAmplitude*state.stride*std::sin(2*state.phase);
                transform.SetWorldPosition(view);
                player.active=true; // The renderer caches nearby source stems.
                player.elapsed+=dt;
                if(player.elapsed>=.07f)
                {
                    player.elapsed=std::fmod(player.elapsed,.07f);
                    for(size_t j=player.trail.size()-1;j>0;--j) player.trail[j]=player.trail[j-1];
                    player.trail[0]=player.count?player.feet:state.feet;
                    player.count=std::min(unsigned(player.trail.size()),player.count+1);
                }
                player.feet=state.feet;
                player.height=state.height;
            }
            else {m_positionRemainder={};m_walkingTerrain->m_walker.active=false;}
        }
        m_lastPosition = transform.position;
        m_lastChunk = transform.chunk;
    }
}
