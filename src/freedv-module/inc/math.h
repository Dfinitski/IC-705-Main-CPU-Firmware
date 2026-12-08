#pragma once
#define M_PI 3.14159265358979323846
#define INFINITY __builtin_inff()
#define NAN __builtin_nanf("")
#define HUGE_VAL __builtin_huge_val()
float expf(float); float logf(float); float log10f(float); float sqrtf(float); float sinf(float); float cosf(float);
float tanhf(float); float atan2f(float,float); float floorf(float); float ceilf(float); float fabsf(float); float powf(float,float);
float roundf(float); float exp2f(float); float log2f(float); float fmaxf(float,float); float fminf(float,float); float atanf(float); float tanf(float);
double exp(double); double log(double); double log10(double); double sqrt(double); double sin(double); double cos(double);
double tanh(double); double atan2(double,double); double floor(double); double ceil(double); double fabs(double); double pow(double,double);
double round(double); long lrint(double); long lrintf(float); double fmax(double,double); double fmin(double,double); double atan(double);
#define isnan(x) __builtin_isnan(x)
#define isinf(x) __builtin_isinf(x)
float acosf(float); float asinf(float); double log2(double); double acos(double); double asin(double); double exp2(double); double modf(double,double*); float fmodf(float,float); double fmod(double,double); float truncf(float);
