// SPDX-License-Identifier: MIT
// Made by tools/make_shaders.py from particle.vert and particle.frag.

#pragma once

namespace om {

inline constexpr char particleVertexMsl[] = R"msl(
#pragma clang diagnostic ignored "-Wmissing-prototypes"
#pragma clang diagnostic ignored "-Wmissing-braces"

#include <metal_stdlib>
#include <simd/simd.h>

using namespace metal;

template<typename T, uint Num>
struct spvUnsafeArray
{
    T elements[Num ? Num : 1];
    
    thread T& operator [] (size_t pos) thread
    {
        return elements[pos];
    }
    constexpr const thread T& operator [] (size_t pos) const thread
    {
        return elements[pos];
    }
    
    device T& operator [] (size_t pos) device
    {
        return elements[pos];
    }
    constexpr const device T& operator [] (size_t pos) const device
    {
        return elements[pos];
    }
    
    constexpr const constant T& operator [] (size_t pos) const constant
    {
        return elements[pos];
    }
    
    threadgroup T& operator [] (size_t pos) threadgroup
    {
        return elements[pos];
    }
    constexpr const threadgroup T& operator [] (size_t pos) const threadgroup
    {
        return elements[pos];
    }
};

struct _32
{
    float4 _m0;
    float4 _m1;
    float4 _m2;
};

constant spvUnsafeArray<float2, 6> _19 = spvUnsafeArray<float2, 6>({ float2(-1.0), float2(1.0, -1.0), float2(1.0), float2(-1.0), float2(1.0), float2(-1.0, 1.0) });

struct main0_out
{
    float2 m_9 [[user(locn0)]];
    float4 m_31 [[user(locn1)]];
    float4 gl_Position [[position]];
};

vertex main0_out main0(constant _32& _34 [[buffer(0)]], uint gl_VertexIndex [[vertex_id]])
{
    main0_out out = {};
    out.m_9 = _19[int(gl_VertexIndex)];
    out.m_31 = _34._m1;
    float2 _59 = (((_34._m0.xy + (out.m_9 * _34._m0.z)) / _34._m2.xy) * 2.0) - float2(1.0);
    out.gl_Position = float4(_59.x, -_59.y, 0.0, 1.0);
    return out;
}

)msl";

inline constexpr char particleFragmentMsl[] = R"msl(
#include <metal_stdlib>
#include <simd/simd.h>

using namespace metal;

struct main0_out
{
    float4 m_36 [[color(0)]];
};

struct main0_in
{
    float2 m_13 [[user(locn0)]];
    float4 m_23 [[user(locn1)]];
};

fragment main0_out main0(main0_in in [[stage_in]])
{
    main0_out out = {};
    float _17 = fast::max(0.0, 1.0 - length(in.m_13));
    out.m_36 = float4((((in.m_23.xyz * _17) * _17) + float3(powr(_17, 6.0))) * in.m_23.w, 1.0);
    return out;
}

)msl";

}
