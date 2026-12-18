#include "pch.h"
#include "scene.h"

DirectX::XMMATRIX VS64::Camera::GetViewMatrix() const
{
    return GetViewMatrix({});
}

DirectX::XMMATRIX VS64::Camera::GetViewMatrix(const WorldPosition& origin) const
{
    using namespace DirectX;

    XMMATRIX rotation = XMMatrixRotationRollPitchYaw(
        transform.rotation.x,
        transform.rotation.y,
        transform.rotation.z
    );

    const auto position=transform.GetWorldPosition().RelativeTo(origin);
    XMMATRIX translation = XMMatrixTranslation(position.x,position.y,position.z);

    XMMATRIX cameraWorld = rotation * translation;

    return XMMatrixInverse(nullptr, cameraWorld);
}

DirectX::XMMATRIX VS64::Camera::GetProjectionMatrix(
    float aspectRatio
) const
{
    return DirectX::XMMatrixPerspectiveFovLH(
        fov,
        aspectRatio,
        farPlane,
        nearPlane
    );
}
