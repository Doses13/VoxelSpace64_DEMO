struct VertexInput
{
    float3 position : POSITION;
    float3 color : COLOR0;
    float4 matrixRow0 : INSTANCE_MATRIX0;
    float4 matrixRow1 : INSTANCE_MATRIX1;
    float4 matrixRow2 : INSTANCE_MATRIX2;
    float4 matrixRow3 : INSTANCE_MATRIX3;
};

struct VertexOutput
{
    float4 position : SV_POSITION;
    float3 color : COLOR0;
};

VertexOutput VSMain(VertexInput input)
{
    VertexOutput output;
    float4x4 worldViewProjection = float4x4(
        input.matrixRow0, input.matrixRow1,
        input.matrixRow2, input.matrixRow3
    );

    output.position = mul(
        float4(input.position, 1.0f),
        worldViewProjection
    );

    output.color = input.color;

    return output;
}
