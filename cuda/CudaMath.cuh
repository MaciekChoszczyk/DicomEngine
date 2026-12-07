#pragma once
#include <cuda_runtime.h>
#include <glm/mat4x4.hpp>
#include <cmath>

__device__ inline float3 operator+(float3 a, float3 b) { return make_float3(a.x + b.x, a.y + b.y, a.z + b.z); }
__device__ inline float3 operator-(float3 a, float3 b) { return make_float3(a.x - b.x, a.y - b.y, a.z - b.z); }
__device__ inline float3 operator*(float3 a, float3 b) { return make_float3(a.x * b.x, a.y * b.y, a.z * b.z); }
__device__ inline float3 operator/(float3 a, float3 b) { return make_float3(a.x / b.x, a.y / b.y, a.z / b.z); }
__device__ inline float3 operator*(float s, float3 a) { return make_float3(s * a.x, s * a.y, s * a.z); }
__device__ inline float3 operator*(float3 a, float s) { return make_float3(a.x * s, a.y * s, a.z * s); }

__device__ inline float dot3(float3 a, float3 b) {
	return a.x * b.x + a.y * b.y + a.z * b.z;
}

__device__ inline float3 normalize3(float3 v) {
	float invLen = rsqrtf(dot3(v, v) + 1e-12f);
	return v * invLen;
}

__device__ inline float3 fminf3(float3 a, float3 b) {
	return make_float3(fminf(a.x, b.x), fminf(a.y, b.y), fminf(a.z, b.z));
}

__device__ inline float3 fmaxf3(float3 a, float3 b) {
	return make_float3(fmaxf(a.x, b.x), fmaxf(a.y, b.y), fmaxf(a.z, b.z));
}

__device__ inline float clampf(float x, float lo, float hi) {
	return fminf(fmaxf(x, lo), hi);
}

__device__ inline float4 mulMat4(const glm::mat4& m, float4 v) {
	return make_float4(
		m[0].x * v.x + m[1].x * v.y + m[2].x * v.z + m[3].x * v.w,
		m[0].y * v.x + m[1].y * v.y + m[2].y * v.z + m[3].y * v.w,
		m[0].z * v.x + m[1].z * v.y + m[2].z * v.z + m[3].z * v.w,
		m[0].w * v.x + m[1].w * v.y + m[2].w * v.z + m[3].w * v.w
	);
}

__device__ inline float3 cross3(float3 a, float3 b) {
	return make_float3(
		a.y * b.z - a.z * b.y,
		a.z * b.x - a.x * b.z,
		a.x * b.y - a.y * b.x
	);
}

__device__ inline float length3(float3 v) {
	return sqrtf(dot3(v, v));
}

__device__ inline float3 lerp3(float3 a, float3 b, float t) {
	return a + (b - a) * t;
}

__device__ inline float fmaxf_elem(float3 v) {
	return fmaxf(v.x, fmaxf(v.y, v.z));
}

__device__ inline float3 powf3(float3 v, float exp) {
	return make_float3(powf(v.x, exp), powf(v.y, exp), powf(v.z, exp));
}

__device__ inline float3 operator/(float3 a, float s) { return make_float3(a.x / s, a.y / s, a.z / s); }