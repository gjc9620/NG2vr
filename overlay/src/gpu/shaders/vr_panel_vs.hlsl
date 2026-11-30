// Head-locked menu plane, using the same tracked eye geometry as gameplay HUD.
struct Push { uint textureIndex, samplerIndex, gamma, padding; uint64_t plane; };
[[vk::push_constant]] ConstantBuffer<Push> pc;
void main(uint id : SV_VertexID, out float4 pos : SV_Position, out float2 uv : TEXCOORD0)
{
    const float2 corners[6] = {float2(0,0),float2(1,0),float2(0,1),
                               float2(0,1),float2(1,0),float2(1,1)};
    uv = corners[id];
    float3 p = float3(uv.x*2-1, 1-uv.y*2, 1);
    pos = float4(dot(vk::RawBufferLoad<float4>(pc.plane).xyz,p),
                -dot(vk::RawBufferLoad<float4>(pc.plane+16).xyz,p), 0,
                 dot(vk::RawBufferLoad<float4>(pc.plane+32).xyz,p));
}
