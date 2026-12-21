#pragma once

#if defined(__has_include) && __has_include(<jni.h>)
#include <jni.h>
#else
#include <cstdint>

struct JNIEnv;
using jclass = void*;
using jobject = void*;
using jboolean = std::uint8_t;
using jint = std::int32_t;
using jlong = std::int64_t;
using jbyte = std::int8_t;
using jfloat = float;
using jdouble = double;
// The leading underscore mirrors the real <jni.h> tag name, which this
// fallback has to match so the two declarations are compatible when a
// real JNI header is present in another translation unit.
// NOLINTNEXTLINE(bugprone-reserved-identifier,cert-dcl37-c,cert-dcl51-cpp)
struct _jbyteArray;
using jbyteArray = _jbyteArray*;
// OD-2: the join surface passes strings (endpoint, token, request id).
// NOLINTNEXTLINE(bugprone-reserved-identifier,cert-dcl37-c,cert-dcl51-cpp)
struct _jstring;
using jstring = _jstring*;
inline constexpr jboolean JNI_FALSE = 0;
inline constexpr jboolean JNI_TRUE = 1;
#define JNIEXPORT
#define JNICALL
#endif
