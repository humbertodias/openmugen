// SPDX-License-Identifier: MIT
// Made by tools/make_shaders.py from model.vert and model.frag.

#pragma once

namespace om {

inline constexpr char modelVertexMsl[] = R"msl(
#include <metal_stdlib>
#include <simd/simd.h>

using namespace metal;

struct _17
{
    float4x4 _m0;
    float4x4 _m1;
};

struct main0_out
{
    float3 m_36 [[user(locn0)]];
    float2 m_53 [[user(locn1)]];
    float4 gl_Position [[position]];
};

struct main0_in
{
    float3 m_25 [[attribute(0)]];
    float3 m_48 [[attribute(1)]];
    float2 m_55 [[attribute(2)]];
};

vertex main0_out main0(main0_in in [[stage_in]], constant _17& _19 [[buffer(0)]])
{
    main0_out out = {};
    out.gl_Position = _19._m0 * float4(in.m_25, 1.0);
    out.m_36 = float3x3(_19._m1[0].xyz, _19._m1[1].xyz, _19._m1[2].xyz) * in.m_48;
    out.m_53 = in.m_55;
    return out;
}

)msl";

inline constexpr char modelFragmentMsl[] = R"msl(
#include <metal_stdlib>
#include <simd/simd.h>

using namespace metal;

struct _10
{
    float4 _m0;
    float4 _m1;
};

struct main0_out
{
    float4 m_85 [[color(0)]];
};

struct main0_in
{
    float3 m_70 [[user(locn0)]];
    float2 m_25 [[user(locn1)]];
};

fragment main0_out main0(main0_in in [[stage_in]], constant _10& _12 [[buffer(0)]], texture2d<float> _21 [[texture(0)]], sampler _21Smplr [[sampler(0)]])
{
    main0_out out = {};
    float4 _27 = _21.sample(_21Smplr, in.m_25);
    float4 _28 = _12._m0 * _27;
    bool _37 = _12._m1.y > 0.0;
    bool _47;
    if (_37)
    {
        _47 = _28.w < _12._m1.y;
    }
    else
    {
        _47 = _37;
    }
    if (_47)
    {
        discard_fragment();
    }
    float4 _106;
    if (_12._m1.z > 0.0)
    {
        float4 _101 = _28;
        _101.w = 1.0;
        _106 = _101;
    }
    else
    {
        _106 = _28;
    }
    float _107;
    if (_12._m1.x == 0.0)
    {
        _107 = 0.449999988079071044921875 + (0.550000011920928955078125 * fast::max(dot(fast::normalize(in.m_70), float3(-0.3980148732662200927734375, 0.696526050567626953125, 0.5970222949981689453125)), 0.0));
    }
    else
    {
        _107 = 1.0;
    }
    out.m_85 = float4((_106.xyz * _107) * _106.w, _106.w);
    return out;
}

)msl";

}
