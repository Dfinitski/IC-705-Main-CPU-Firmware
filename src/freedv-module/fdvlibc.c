/* Freestanding runtime for FDVRX.BIN: memory, a first-fit heap in a private
 * arena, integer division helpers, and the float libm subset codec2 uses. */
#include <stddef.h>
#include <stdint.h>

/* Word at a time when both ends are aligned (codec2 moves kilobytes per frame);
   plain integer registers only, these may run in any context. */
typedef uint32_t __attribute__((may_alias)) word_t;
void *memcpy(void *d, const void *s, size_t n) {
    uint8_t *a=d; const uint8_t *b=s;
    if (!(((uintptr_t)a|(uintptr_t)b)&3)) for (; n>=4; n-=4, a+=4, b+=4) *(word_t*)a=*(const word_t*)b;
    while(n--) *a++=*b++;
    return d;
}
void *memmove(void *d, const void *s, size_t n) {
    uint8_t *a=d; const uint8_t *b=s;
    if (a<b) {
        if (!(((uintptr_t)a|(uintptr_t)b)&3)) for (; n>=4; n-=4, a+=4, b+=4) *(word_t*)a=*(const word_t*)b;
        while(n--) *a++=*b++;
    } else {
        a+=n; b+=n;
        if (!(((uintptr_t)a|(uintptr_t)b)&3)) for (; n>=4; n-=4) { a-=4; b-=4; *(word_t*)a=*(const word_t*)b; }
        while(n--) *--a=*--b;
    }
    return d;
}
void *memset(void *d, int c, size_t n) {
    uint8_t *a=d;
    if (!((uintptr_t)a&3)) { word_t w=(uint8_t)c*0x01010101u; for (; n>=4; n-=4, a+=4) *(word_t*)a=w; }
    while(n--) *a++=(uint8_t)c;
    return d;
}
int memcmp(const void *x, const void *y, size_t n) { const uint8_t *a=x,*b=y; for(;n;--n,++a,++b) if(*a!=*b) return *a-*b; return 0; }
int strcmp(const char *a, const char *b) { while(*a && *a==*b) ++a,++b; return (uint8_t)*a-(uint8_t)*b; }
int strncmp(const char *a, const char *b, size_t n) { for(;n;--n,++a,++b){ if(*a!=*b) return (uint8_t)*a-(uint8_t)*b; if(!*a) break; } return 0; }
size_t strlen(const char *s) { size_t n=0; while(s[n]) ++n; return n; }
char *strcpy(char *d, const char *s) { char *r=d; while((*d++=*s++)); return r; }
char *strncpy(char *d, const char *s, size_t n) { size_t i=0; for(;i<n&&s[i];++i) d[i]=s[i]; for(;i<n;++i) d[i]=0; return d; }
char *strcat(char *d, const char *s) { strcpy(d+strlen(d),s); return d; }
#ifdef __arm__
void __aeabi_memcpy(void *d,const void *s,size_t n){memcpy(d,s,n);}
void __aeabi_memcpy4(void *d,const void *s,size_t n){memcpy(d,s,n);}
void __aeabi_memcpy8(void *d,const void *s,size_t n){memcpy(d,s,n);}
void __aeabi_memmove(void *d,const void *s,size_t n){memmove(d,s,n);}
void __aeabi_memmove4(void *d,const void *s,size_t n){memmove(d,s,n);}
void __aeabi_memmove8(void *d,const void *s,size_t n){memmove(d,s,n);}
void __aeabi_memset(void *d,size_t n,int c){memset(d,c,n);}
void __aeabi_memset4(void *d,size_t n,int c){memset(d,c,n);}
void __aeabi_memset8(void *d,size_t n,int c){memset(d,c,n);}
void __aeabi_memclr(void *d,size_t n){memset(d,0,n);}
void __aeabi_memclr4(void *d,size_t n){memset(d,0,n);}
void __aeabi_memclr8(void *d,size_t n){memset(d,0,n);}
#endif

/* ---- heap: first fit, address-ordered free list, coalescing ---- */
#ifndef FDV_ARENA
#define FDV_ARENA (112*1024)
#endif

typedef struct hdr { uint32_t size; struct hdr *next; } hdr;   /* size includes header; 8-byte units */
static hdr *free_list;
static unsigned in_use, peak, inited, heap_total, live_n, peak_n;
#ifdef FDV_HOSTTEST
static uint8_t arena[FDV_ARENA] __attribute__((aligned(16)));
static const struct { uint8_t *a, *b; } regions[]={{arena,arena+FDV_ARENA}};
#elif defined(FDV_SIM32)
/* Host ILP32 simulation of the radio layout: the same four region sizes. */
#ifndef FDV_HEAP0
#error "pass -DFDV_HEAP0=<offset of __heap0 in the ARM image>"
#endif
static uint8_t r0[0x293C0-FDV_HEAP0] __attribute__((aligned(16))), r1[0x2C6A0-0x293D0] __attribute__((aligned(16))),
               r2[0x2EED0-0x2C6B0] __attribute__((aligned(16))), r3[0x41E00-0x2EEE0] __attribute__((aligned(16)));
static const struct { uint8_t *a, *b; } regions[]={{r0,r0+sizeof r0},{r1,r1+sizeof r1},{r2,r2+sizeof r2},{r3,r3+sizeof r3}};
#else
/* Four gaps around the station-owned words (see link.ld), address order. */
extern uint8_t __heap0[],__heap0_end[],__heap1[],__heap1_end[],__heap2[],__heap2_end[],__heap3[],__heap3_end[];
static const struct { uint8_t *a, *b; } regions[]={{__heap0,__heap0_end},{__heap1,__heap1_end},{__heap2,__heap2_end},{__heap3,__heap3_end}};
#endif
void fdv_heap_init(void) {
    hdr **tail=&free_list; heap_total=0;
    for (unsigned i=0;i<sizeof regions/sizeof regions[0];++i) {
        uintptr_t a=((uintptr_t)regions[i].a+15)&~(uintptr_t)15, b=(uintptr_t)regions[i].b&~(uintptr_t)15;
        if (b<=a+64) continue;
        hdr *h=(hdr*)a; h->size=(uint32_t)(b-a); *tail=h; tail=&h->next; heap_total+=h->size;
    }
    *tail=0;
    in_use=0; inited=1;
}
unsigned fdv_heap_total(void) { return heap_total; }
unsigned fdv_heap_peak(void) { return peak; }
unsigned fdv_heap_peak_n(void) { return peak_n; }
unsigned fdv_heap_used(void) { return in_use; }
unsigned fdv_malloc_fail, fdv_malloc_fail_size;
void *malloc(size_t n) {
    if (!inited) fdv_heap_init();
    uint32_t need=(uint32_t)((n+sizeof(hdr)+15)&~(size_t)15);
    for (hdr **pp=&free_list,*p; (p=*pp); pp=&p->next) {
        if (p->size<need) continue;
        if (p->size-need>=32) {
            hdr *rest=(hdr*)((uint8_t*)p+need);
            rest->size=p->size-need; rest->next=p->next;
            *pp=rest; p->size=need;
        } else *pp=p->next;
        in_use+=p->size; ++live_n; if (in_use>peak) { peak=in_use; peak_n=live_n; }
#ifdef FDV_TRACE
        { extern int fdv_trace(void*,unsigned,unsigned); fdv_trace(__builtin_return_address(0),(unsigned)n,in_use); }
#endif
        return (uint8_t*)p+sizeof(hdr);
    }
    ++fdv_malloc_fail; fdv_malloc_fail_size=(unsigned)n;
    return 0;
}
void free(void *ptr) {
    if (!ptr) return;
    hdr *b=(hdr*)((uint8_t*)ptr-sizeof(hdr));
    in_use-=b->size; --live_n;
    hdr *prev=0,*cur=free_list;
    while (cur && cur<b) { prev=cur; cur=cur->next; }
    b->next=cur;
    if (cur && (uint8_t*)b+b->size==(uint8_t*)cur) { b->size+=cur->size; b->next=cur->next; }
    if (prev) {
        prev->next=b;
        if ((uint8_t*)prev+prev->size==(uint8_t*)b) { prev->size+=b->size; prev->next=b->next; }
    } else free_list=b;
}
void *calloc(size_t a, size_t b) { void *p=malloc(a*b); if(p) memset(p,0,a*b); return p; }
void *realloc(void *p, size_t n) {
    void *q=malloc(n); if(!q) return 0;
    if(p) { size_t o=((hdr*)((uint8_t*)p-sizeof(hdr)))->size-sizeof(hdr); memcpy(q,p,o<n?o:n); free(p); }
    return q;
}

/* ---- misc libc ---- */
static uint32_t seed=1;
int rand(void) { seed=seed*1103515245u+12345u; return (int)((seed>>16)&0x7fff); }
void srand(unsigned s) { seed=s; }
int abs(int x) { return x<0?-x:x; }
#ifndef FDV_HOSTTEST
void abort(void) { for(;;); }
void exit(int c) { (void)c; for(;;); }
typedef struct FILE FILE;
FILE *stderr, *stdout;
int fprintf(FILE *f, const char *fmt, ...) { (void)f; (void)fmt; return 0; }
int printf(const char *fmt, ...) { (void)fmt; return 0; }
int fflush(FILE *f) { (void)f; return 0; }
size_t fwrite(const void *p,size_t a,size_t b,FILE *f){(void)p;(void)a;(void)f;return b;}
#endif

#ifdef __arm__
/* integer division (Cortex-A9 has no divide instruction) */
unsigned __aeabi_uidiv(unsigned n, unsigned d) {
    if (d==0) return 0;
    unsigned q=0, r=0;
    for (int i=31;i>=0;--i) { r=(r<<1)|((n>>i)&1); if (r>=d) { r-=d; q|=1u<<i; } }
    return q;
}
int __aeabi_idiv(int n, int d) {
    unsigned un=n<0?-(unsigned)n:(unsigned)n, ud=d<0?-(unsigned)d:(unsigned)d;
    unsigned q=__aeabi_uidiv(un,ud); return ((n<0)^(d<0))?-(int)q:(int)q;
}
__attribute__((pcs("aapcs"))) unsigned long long __aeabi_uidivmod(unsigned n, unsigned d) {
    unsigned q=__aeabi_uidiv(n,d); return (unsigned long long)(n-q*d)<<32 | q;
}
__attribute__((pcs("aapcs"))) unsigned long long __aeabi_idivmod(int n, int d) {
    int q=__aeabi_idiv(n,d); return (unsigned long long)(unsigned)(n-q*d)<<32 | (unsigned)q;
}
#endif

/* ---- libm ---- */
#ifndef FDV_HOST_LIBM
typedef union { float f; uint32_t u; } fu;
typedef union { double d; uint64_t u; } du;
float fabsf(float x) { fu v={x}; v.u&=0x7fffffffu; return v.f; }
double fabs(double x) { du v={x}; v.u&=~(1ull<<63); return v.d; }
/* Never write these with __builtin_sqrt*: with errno-setting math the compiler
   turns the builtin back into a call to sqrt()/sqrtf(), i.e. into itself. */
#if defined(__arm__)
float sqrtf(float x) { __asm__("vsqrt.f32 %0, %0" : "+t"(x)); return x; }
double sqrt(double x) { __asm__("vsqrt.f64 %P0, %P0" : "+w"(x)); return x; }
#elif defined(__SSE2__)
float sqrtf(float x) { __asm__("sqrtss %0, %0" : "+x"(x)); return x; }
double sqrt(double x) { __asm__("sqrtsd %0, %0" : "+x"(x)); return x; }
#else
#error no sqrt for this target
#endif
double floor(double x) {
    if (!(x<4503599627370496.0 && x>-4503599627370496.0)) return x;
    volatile double big=4503599627370496.0;
    double t = x>=0 ? (x+big)-big : -((-x+big)-big);   /* round to nearest integer */
    return t>x ? t-1.0 : t;
}
double ceil(double x) { return -floor(-x); }
double round(double x) { return x<0 ? -floor(-x+0.5) : floor(x+0.5); }
float floorf(float x) { return (float)floor(x); }
float ceilf(float x) { return (float)ceil(x); }
float roundf(float x) { return (float)round(x); }
float truncf(float x) { return x<0?ceilf(x):floorf(x); }
long lrintf(float x) { return (long)(int)roundf(x); }
long lrint(double x) { return (long)(int)round(x); }
float fmaxf(float a,float b){return a>b?a:b;} float fminf(float a,float b){return a<b?a:b;}
double fmax(double a,double b){return a>b?a:b;} double fmin(double a,double b){return a<b?a:b;}
double fmod(double a,double b){ double q=a/b; q=q<0?-floor(-q):floor(q); return a-q*b; }
float fmodf(float a,float b){ return (float)fmod(a,b); }

#define LN2 0.69314718055994530942
double exp(double x) {
    if (x>709.0) return __builtin_huge_val();
    if (x<-745.0) return 0.0;
    double k=floor(x*1.4426950408889634+0.5), r=x-k*LN2;
    /* e^r, |r|<=0.347: Taylor to r^13 (rel err < 1e-16) */
    double s=1.0, t=1.0;
    for (int i=1;i<=13;++i) { t*=r/i; s+=t; }
    int e=(int)k;
    while (e>1000) { s*=0x1p1000; e-=1000; }
    while (e<-1000) { s*=0x1p-1000; e+=1000; }
    du v; v.u=(uint64_t)(e+1023)<<52; return s*v.d;
}
float expf(float x) {
    if (x>88.7f) return __builtin_inff();
    if (x<-103.9f) return 0.0f;
    float k=floorf(x*1.44269504f+0.5f), r=x-k*0.693145752f-k*1.42860677e-06f;
    float p=1.0f+r*(1.0f+r*(0.5f+r*(0.166666672f+r*(0.0416666418f+r*(0.00833345205f+r*0.00138878648f)))));
    int e=(int)k;
    if (e<-126) { p*=0x1p-64f; e+=64; }
    fu v; v.u=(uint32_t)(e+127)<<23; return p*v.f;
}
double log(double x) {
    if (x<0) return __builtin_nan("");
    if (x==0) return -__builtin_huge_val();
    du v={x}; int e=(int)((v.u>>52)&0x7ff);
    if (e==0) { v.d*=0x1p54; e=(int)((v.u>>52)&0x7ff)-54; }
    e-=1023; v.u=(v.u&0x000fffffffffffffull)|0x3ff0000000000000ull;
    double m=v.d; if (m>1.4142135623730951) { m*=0.5; ++e; }
    double s=(m-1)/(m+1), s2=s*s, t=s, sum=0;
    for (int i=1;i<=25;i+=2) { sum+=t/i; t*=s2; }
    return 2*sum+e*LN2;
}
float logf(float x) {
    if (x<0) return __builtin_nanf("");
    if (x==0) return -__builtin_inff();
    fu v={x}; int e=(int)((v.u>>23)&0xff);
    if (e==0) { v.f*=0x1p25f; e=(int)((v.u>>23)&0xff)-25; }
    e-=127; v.u=(v.u&0x7fffff)|0x3f800000u;
    float m=v.f; if (m>1.41421356f) { m*=0.5f; ++e; }
    float s=(m-1)/(m+1), s2=s*s;
    float p=s*(2.0f+s2*(0.666666667f+s2*(0.4f+s2*(0.285714286f+s2*0.222222222f))));
    return p+e*0.693147181f;
}
double log10(double x) { return log(x)*0.43429448190325182765; }
float log10f(float x) { return logf(x)*0.434294482f; }
double log2(double x) { return log(x)*1.4426950408889634; }
float log2f(float x) { return logf(x)*1.44269504f; }
double exp2(double x) { return exp(x*LN2); }
float exp2f(float x) { return expf(x*0.693147181f); }
double pow(double a, double b) {
    if (b==0) return 1.0;
    if (a==0) return 0.0;
    if (a<0) { double r=exp(b*log(-a)); double h=floor(b*0.5); return floor(b)==b ? (h*2.0!=b?-r:r) : __builtin_nan(""); }
    return exp(b*log(a));
}
float powf(float a, float b) { return (float)pow(a,b); }

/* sin/cos: reduce by pi/2 in double, minimax-ish Taylor on |r|<=pi/4 */
static double sin_k(double r) { double r2=r*r; return r*(1-r2/6*(1-r2/20*(1-r2/42*(1-r2/72*(1-r2/110*(1-r2/156)))))); }
static double cos_k(double r) { double r2=r*r; return 1-r2/2*(1-r2/12*(1-r2/30*(1-r2/56*(1-r2/90*(1-r2/132*(1-r2/182)))))); }
static double reduce(double x, int *q) {
    double k=floor(x*0.63661977236758134308+0.5);
    double k4=k-4.0*floor(k*0.25); *q=(int)k4;
    return (x-k*1.57079632673412561417)-k*6.07710050650619224932e-11;
}
double sin(double x) { int q; double r=reduce(x,&q); switch(q){case 0:return sin_k(r);case 1:return cos_k(r);case 2:return -sin_k(r);default:return -cos_k(r);} }
double cos(double x) { int q; double r=reduce(x,&q); switch(q){case 0:return cos_k(r);case 1:return -sin_k(r);case 2:return -cos_k(r);default:return sin_k(r);} }
float sinf(float x) { return (float)sin(x); }
float cosf(float x) { return (float)cos(x); }
double tan(double x) { return sin(x)/cos(x); }
float tanf(float x) { return (float)tan(x); }
void sincosf(float x, float *s, float *c) { int q; double r=reduce(x,&q), a=sin_k(r), b=cos_k(r);
    switch(q){case 0:*s=a;*c=b;break;case 1:*s=b;*c=-a;break;case 2:*s=-a;*c=-b;break;default:*s=-b;*c=a;} }

/* atan: reduce to |t|<=tan(pi/12), series */
static double atan_k(double t) { double t2=t*t, s=0, p=t; for (int i=1;i<=21;i+=2) { s+=((i>>1)&1?-p:p)/i; p*=t2; } return s; }
double atan(double x) {
    int neg=x<0; if (neg) x=-x;
    int inv=x>1; if (inv) x=1/x;
    double off=0;
    if (x>0.2679491924311227) { x=(x*1.7320508075688772-1)/(x+1.7320508075688772); off=0.52359877559829887308; }
    double r=off+atan_k(x);
    if (inv) r=1.57079632679489661923-r;
    return neg?-r:r;
}
double atan2(double y, double x) {
    if (x>0) return atan(y/x);
    if (x<0) return y>=0 ? atan(y/x)+3.14159265358979323846 : atan(y/x)-3.14159265358979323846;
    if (y>0) return 1.57079632679489661923;
    if (y<0) return -1.57079632679489661923;
    return 0.0;
}
float atanf(float x) { return (float)atan(x); }
float atan2f(float y, float x) { return (float)atan2(y,x); }
double asin(double x) { return atan2(x, sqrt((1-x)*(1+x))); }
double acos(double x) { return atan2(sqrt((1-x)*(1+x)), x); }
float asinf(float x) { return (float)asin(x); }
float acosf(float x) { return (float)acos(x); }
double tanh(double x) { double e=exp(2*x); return (e-1)/(e+1); }
float tanhf(float x) { return (float)tanh(x); }

/* complex float helpers (AAPCS-VFP returns _Complex float in s0/s1) */
float crealf(float _Complex z) { return __real__ z; }
float cimagf(float _Complex z) { return __imag__ z; }
float cabsf(float _Complex z) { float a=__real__ z, b=__imag__ z; return sqrtf(a*a+b*b); }
float cargf(float _Complex z) { return atan2f(__imag__ z, __real__ z); }
float _Complex conjf(float _Complex z) { float _Complex r; __real__ r=__real__ z; __imag__ r=-__imag__ z; return r; }
float _Complex cexpf(float _Complex z) {
    float e=expf(__real__ z), s, c; sincosf(__imag__ z,&s,&c);
    float _Complex r; __real__ r=e*c; __imag__ r=e*s; return r;
}
/* compiler-rt complex multiply/divide helpers */
float _Complex __mulsc3(float a, float b, float c, float d) { float _Complex r; __real__ r=a*c-b*d; __imag__ r=a*d+b*c; return r; }
float _Complex __divsc3(float a, float b, float c, float d) {
    float den=c*c+d*d; float _Complex r; __real__ r=(a*c+b*d)/den; __imag__ r=(b*c-a*d)/den; return r;
}
#endif
