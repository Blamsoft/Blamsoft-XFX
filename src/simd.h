/***************************************************************************
SIMD Compatibility for Visual Studio: v0.0.2
Author: Andrew Best (andrew@blamsoft.com)

Usage:
To include this file use:

#include "simd.h"

It will define float4x32, int4x32, and uint4x32 for Visual Studio.

Some syntax is not allowed, for example:

float4x32 num_vec = (float4x32){num1, num2, num3, num4};
needs to be:
float4x32 num_vec = {num1, num2, num3, num4};
Just have the numbers be the right type and this doesn't cause problems with llvm.

float4x32 new_vec = (float4x32){num1, num2, num3, num4} + other_vec;
Can't do that, or this:
float4x32 new_vec = {num1, num2, num3, num4} + other_vec;
Instead, need to declare num_vec first:
float4x32 num_vec = {num1, num2, num3, num4};
float4x32 new_vec = num_vec + other_vec;

These syntax problems occur because the new types are structs and certain
rules apply to structs. This results in more lines of code since each
declaration is on a new line. But it doesn't seem to result in slower code.
I think the compiler would separate these operations anyway.

Code written this way will work in both Visual Studio and llvm.

Explanation:
The llvm simd syntax is somewhat related to both structs and arrays. structs 
can have C style initializers as long as they don't have constructors. They 
can still have operator overloading. So the built in struct initialzer with 
operators gives something close to the simd syntax. Calls to __builtin_convertvector
are redefined as member function calls to the appropriate type conversion function. 
This results in the limitations of no static casts of the initializers and initializers
can't be used in expressions.

llvm performs implicit reinterpret casts when different types are used in an expression.
Visual Studio will not allow that with structs. I personally think that is good.
But you can still force a reinterpret cast to a different type.

float4x32 new_vec = float_vec + *(float4x32*)&int_vec;

***************************************************************************/
#if defined(__llvm__) || defined(__GNUC__)
typedef TJBox_Float32 float4x32 __attribute__((__vector_size__(16)));
typedef TJBox_Int32 int4x32 __attribute__((__vector_size__(16)));
typedef TJBox_UInt32 uint4x32 __attribute__((__vector_size__(16)));
#define BLAM_VECTOR 1
#endif

#if !defined(BLAM_VECTOR) && !defined(BLAM_SIMD)
#include <xmmintrin.h>
#include <emmintrin.h>
#define __builtin_convertvector(value, type) value.convert_to_##type()

union float_vec {
	__m128 vec;
	float arr[4];
};

struct float4x32 {
	float_vec value;

	inline float4x32 operator+(const float4x32& other) const {
		float4x32 res;
		res.value.vec = _mm_add_ps(value.vec, other.value.vec);
		return res;
    }

	inline float4x32 operator+=(const float4x32& other) {
        *this = *this + other;
        return *this;
    }

	inline float4x32 operator-(const float4x32& other) const {
		float4x32 res;
		res.value.vec = _mm_sub_ps(value.vec, other.value.vec);
		return res;
    }

	inline float4x32 operator-() const {
		float4x32 zeros = {0.0, 0.0, 0.0, 0.0};
		float4x32 res;
		res = zeros - *this;
		return res;
    }

	inline float4x32 operator-=(const float4x32& other) {
        *this = *this - other;
        return *this;
    }

	inline float4x32 operator*(const float4x32& other) const {
		float4x32 res;
		res.value.vec = _mm_mul_ps(value.vec, other.value.vec);
		return res;
    }

	inline float4x32 operator*=(const float4x32& other) {
        *this = *this * other;
        return *this;
    }

	inline float4x32 operator/(const float4x32& other) const {
		float4x32 res;
		res.value.vec = _mm_div_ps(value.vec, other.value.vec);
		return res;
    }

	inline float4x32 operator/=(const float4x32& other) {
        *this = *this / other;
        return *this;
    }

	//inline bool operator==(const float4x32& other) {
	//	return (a == other.a && b == other.b && c == other.c && d == other.d);
	//}

	inline float& operator[] (int x) {
		return value.arr[x];
    }

	struct int4x32 convert_to_int4x32(void);
	struct uint4x32 convert_to_uint4x32(void);
};

union int_vec {
	__declspec(align(16)) 
	int arr[4];
	__m128i vec;
};

struct int4x32 {
	int_vec value;

	inline int4x32 operator+(const int4x32& other) const {
		int4x32 res;
		res.value.vec = _mm_add_epi32(value.vec, other.value.vec);
		//int4x32 res = {value.arr[0]+other.value.arr[0], value.arr[1]+other.value.arr[1], value.arr[2]+other.value.arr[2], value.arr[3]+other.value.arr[3]};
		return res;
    }

	inline int4x32 operator+=(const int4x32& other) {
        *this = *this + other;
        return *this;
    }

	inline int4x32 operator-(const int4x32& other) const {
		int4x32 res;
		res.value.vec = _mm_sub_epi32(value.vec, other.value.vec);
		//int4x32 res = {value.arr[0]-other.value.arr[0], value.arr[1]-other.value.arr[1], value.arr[2]-other.value.arr[2], value.arr[3]-other.value.arr[3]};
		return res;
    }

	inline int4x32 operator-=(const int4x32& other) {
        *this = *this - other;
        return *this;
    }

	inline int4x32 operator*(const int4x32& other) const {
		int4x32 res = {value.arr[0]*other.value.arr[0], value.arr[1]*other.value.arr[1], value.arr[2]*other.value.arr[2], value.arr[3]*other.value.arr[3]};
		return res;
    }

	inline int4x32 operator/(const int4x32& other) const {
		int4x32 res = {value.arr[0]/other.value.arr[0], value.arr[1]/other.value.arr[1], value.arr[2]/other.value.arr[2], value.arr[3]/other.value.arr[3]};
		return res;
    }

	inline int& operator[] (int x) {
		return value.arr[x];
	}

	struct float4x32 convert_to_float4x32(void);
	struct uint4x32 convert_to_uint4x32(void);
};

struct uint4x32 {
	unsigned int a;
	unsigned int b;
	unsigned int c;
	unsigned int d;

	inline uint4x32 operator+(const uint4x32& other) const {
        uint4x32 res = {a+other.a, b+other.b, c+other.c, d+other.d};
        return res;
    }

	inline uint4x32 operator-(const uint4x32& other) const {
        uint4x32 res = {a-other.a, b-other.b, c-other.c, d-other.d};
        return res;
    }

	inline uint4x32 operator*(const uint4x32& other) const {
        uint4x32 res = {a*other.a, b*other.b, c*other.c, d*other.d};
        return res;
    }

	inline uint4x32 operator/(const uint4x32& other) const {
        uint4x32 res = {a/other.a, b/other.b, c/other.c, d/other.d};
        return res;
    }

	inline unsigned int& operator[] (int x) {
		return *(((unsigned int*)&a)+x);
    }

	struct float4x32 convert_to_float4x32(void);
	struct int4x32 convert_to_int4x32(void);
};

// float4x32 conversions
inline int4x32 float4x32::convert_to_int4x32(void) {
	int4x32 res;
	res.value.vec = _mm_cvttps_epi32(value.vec);
	//int4x32 res = {(int)value.arr[0], (int)value.arr[1], (int)value.arr[2], (int)value.arr[3]};
	return res;
}
inline uint4x32 float4x32::convert_to_uint4x32(void) {
	uint4x32 res = {(unsigned int)value.arr[0], (unsigned int)value.arr[1], (unsigned int)value.arr[2], (unsigned int)value.arr[3]};
	return res;
}

// int4x32 conversions
inline float4x32 int4x32::convert_to_float4x32(void) {
	float4x32 res;
	res.value.vec = _mm_cvtepi32_ps(value.vec);
	//float4x32 res = {(float)value.arr[0], (float)value.arr[1], (float)value.arr[2], (float)value.arr[3]};
	return res;
}
inline uint4x32 int4x32::convert_to_uint4x32(void) {
	uint4x32 res = {(unsigned int)value.arr[0], (unsigned int)value.arr[1], (unsigned int)value.arr[2], (unsigned int)value.arr[3]};
	return res;
}

// uint4x32 conversions
inline float4x32 uint4x32::convert_to_float4x32(void) {
	float4x32 res = {(float)a, (float)b, (float)c, (float)d};
	return res;
}

inline int4x32 uint4x32::convert_to_int4x32(void) {
	int4x32 res = {(int)a, (int)b, (int)c, (int)d};
	return res;
}
#endif

#if (!defined(BLAM_SIMD))
#define BLAM_SIMD 1
const float4x32 zeros = {0.0, 0.0, 0.0, 0.0};
const float4x32 ones = {1.0, 1.0, 1.0, 1.0};
const float4x32 sixtyfours = {64.0, 64.0, 64.0, 64.0};
const float4x32 half = {0.5, 0.5, 0.5, 0.5};
const float4x32 quarter = {0.25, 0.25, 0.25, 0.25};
const float4x32 eighth = {0.125, 0.125, 0.125, 0.125};
const float4x32 twos = {2.0, 2.0, 2.0, 2.0};
#endif
