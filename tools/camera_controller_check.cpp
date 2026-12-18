// Run from the repository root with the Release x64 engine library.
#define NOMINMAX
#include <Windows.h>
#include <DirectXMath.h>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include "VoxelSpace64/cameraController.h"
#include "VoxelSpace64/scene.h"

void require(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}

int main()
{
    try
    {
        WNDCLASSW wc{};
        wc.lpfnWndProc=DefWindowProcW; wc.hInstance=GetModuleHandleW(nullptr);
        wc.lpszClassName=L"VS64CameraControllerCheck";
        RegisterClassW(&wc);
        HWND window=CreateWindowW(wc.lpszClassName,L"Camera check",WS_OVERLAPPEDWINDOW,
            0,0,64,64,nullptr,nullptr,wc.hInstance,nullptr);
        VS64::InputSystem input; require(input.Initialize(window),"input initialization");
        LRESULT result=0;
        input.ProcessWindowMessage(WM_SETFOCUS,0,0,result);
        VS64::MeshObject object;
        object.transform.position={-1024.25f,7,2048.5f};
        require(object.getCurrentChunk()==VS64::ChunkCoordinate{-2,2},"negative chunk lookup before normalization");
        object.transform.NormalizePosition();
        require(object.transform.position.x==1023.75f && object.transform.position.z==.5f,"local position normalization");
        const VS64::WorldPosition origin{{INT64_MAX-10,INT64_MIN+10},{100,4,200}};
        const VS64::WorldPosition nearby{{INT64_MAX-9,INT64_MIN+9},{100.125f,6,199.5f}};
        const auto difference=nearby.Difference(origin);
        require(difference.x==1024.125 && difference.y==2 && difference.z==-1024.5,"large integer chunk difference lost precision");
        struct Movement {VS64::Key key; DirectX::XMFLOAT3 axis;};
        const Movement movements[]{
            {VS64::Key::W,{0,0,1}}, {VS64::Key::A,{-1,0,0}},
            {VS64::Key::S,{0,0,-1}}, {VS64::Key::D,{1,0,0}},
            {VS64::Key::Space,{0,1,0}}, {VS64::Key::Shift,{0,-1,0}}};
        for(auto mode:{VS64::CameraMovementMode::WorldUp,VS64::CameraMovementMode::CameraUp})
        for(int fps:{20000,1000,60})
        for(const auto& movement:movements)
        {
            VS64::Camera camera;
            // User's saved spawn: sideways steps at high FPS were below an X float ULP.
            const DirectX::XMFLOAT3 start{-50076.9609f,2.34503388f,14895.7188f};
            camera.transform.position=start;
            camera.transform.rotation={.118001424f,1.69021535f,.31f};
            VS64::CameraController controller; controller.mode=mode; controller.moveSpeed=100;
            input.ProcessWindowMessage(WM_KEYDOWN,static_cast<WPARAM>(movement.key),0,result);
            input.BeginFrame();
            for(int frame=0;frame<fps;++frame) controller.Update(camera,input.State(),1.f/fps);
            using namespace DirectX;
            const auto rotation=mode==VS64::CameraMovementMode::WorldUp ? XMMatrixRotationY(camera.transform.rotation.y)
                : XMMatrixRotationRollPitchYaw(camera.transform.rotation.x,camera.transform.rotation.y,camera.transform.rotation.z);
            XMFLOAT3 expected;
            XMStoreFloat3(&expected,XMVectorScale(XMVector3TransformNormal(XMLoadFloat3(&movement.axis),rotation),100));
            const auto actual=camera.transform.GetWorldPosition().Difference({{},start});
            if(std::abs(actual.x-expected.x)>.02 ||
                std::abs(actual.y-expected.y)>.02 ||
                std::abs(actual.z-expected.z)>.02)
            {
                std::cerr<<"fps="<<fps<<", key="<<int(movement.key)<<", actual delta="
                    <<actual.x<<','<<actual.y<<','<<actual.z
                    <<", expected="<<expected.x<<','<<expected.y<<','<<expected.z<<'\n';
                throw std::runtime_error("camera movement was lost or changed with frame rate");
            }
            // A spawn restore/teleport must discard fractional movement from the old position.
            controller.Update(camera,input.State(),1.f/20000);
            camera.transform.SetWorldPosition(1,2,3);
            controller.Update(camera,input.State(),0);
            require(camera.transform.position.x==1 && camera.transform.position.y==2 && camera.transform.position.z==3,
                "teleport retained old fractional movement");
            input.ProcessWindowMessage(WM_KEYUP,static_cast<WPARAM>(movement.key),0,result);
            input.BeginFrame();
        }
        // Submillimeter steps across zero must accumulate despite canonical
        // negative positions having local coordinates near 1024.
        VS64::Camera crossing; VS64::CameraController slow; slow.moveSpeed=.001f;
        input.ProcessWindowMessage(WM_KEYDOWN,static_cast<WPARAM>(VS64::Key::A),0,result); input.BeginFrame();
        for(int n=0;n<20000;++n) slow.Update(crossing,input.State(),1.f/20000);
        const auto traveled=crossing.transform.GetWorldPosition().Difference({});
        require(std::abs(traveled.x+.001)<.0001,"tiny negative-boundary motion disappeared");
        require(crossing.getCurrentChunk()==VS64::ChunkCoordinate{-1,0},"negative-boundary chunk not updated");
        input.Shutdown(); DestroyWindow(window);
        std::cout<<"PASS: all six movement directions at 60/1000/20000 FPS, both camera modes, saved far-origin spawn, external teleports\n";
        return 0;
    }
    catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
}
