struct VSOutput
{
    float4 position : SV_Position;
    float4 color : COLOR;
};

VSOutput VSMain(uint vertexID : SV_VertexID)
{
    static const float2 positions[3] =
    {
        float2(0.0f, 0.65f),
        float2(0.65f, -0.45f),
        float2(-0.65f, -0.45f)
    };

    static const float4 colors[3] =
    {
        float4(0.95f, 0.30f, 0.25f, 1.0f),
        float4(0.20f, 0.85f, 0.45f, 1.0f),
        float4(0.20f, 0.55f, 0.95f, 1.0f)
    };

    VSOutput output;
    output.position = float4(positions[vertexID], 0.0f, 1.0f);
    output.color = colors[vertexID];
    return output;
}

float4 PSMain(VSOutput input) : SV_Target
{
    return input.color;
}
