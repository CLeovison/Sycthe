#ifndef SYCTHE_NATIVE_H
#define SYCTHE_NATIVE_H

// Embed the runtime in the compiler so compiling from another directory needs no source tree.
#define RUNTIME(...) fputs(#__VA_ARGS__ "\n", out)

static void emit_numbers(FILE *out)
{
    fputs("#include <float.h>\n",out);
    RUNTIME(
        typedef long long I;
        typedef unsigned long long U;
        static U umax(unsigned bits) { return UINT64_MAX >> (64-bits); }
        static I limit_i(I x,unsigned bits) {
            I hi=(I)(umax(bits)>>1);
            if(x < -hi-1 || x>hi) fail("integer overflow");
            return x;
        }
        static U limit_u(U x,unsigned bits) {
            if(x>umax(bits)) fail("integer overflow");
            return x;
        }
        static U to_u(I x,unsigned bits) {
            if(x<0) fail("negative unsigned conversion");
            return limit_u((U)x,bits);
        }
        static I to_i(U x,unsigned bits) {
            if(x>(umax(bits)>>1)) fail("integer overflow");
            return (I)x;
        }
        static I signed_op(char op,I a,I b,unsigned bits) {
            I r=0;
            switch(op) {
                case '+': if(__builtin_add_overflow(a,b,&r)) fail("integer overflow");break;
                case '-': if(__builtin_sub_overflow(a,b,&r)) fail("integer overflow");break;
                case '*': if(__builtin_mul_overflow(a,b,&r)) fail("integer overflow");break;
                default:
                    if(!b) fail("division by zero");
                    if(a==INT64_MIN && b==-1) {
                        if(op=='/') fail("integer overflow");
                        return 0;
                    }
                    r=op=='/'?a/b:a%b;
            }
            return limit_i(r,bits);
        }
        static U unsigned_op(char op,U a,U b,unsigned bits) {
            U r=0;
            switch(op) {
                case '+': if(__builtin_add_overflow(a,b,&r)) fail("integer overflow");break;
                case '-': if(__builtin_sub_overflow(a,b,&r)) fail("integer overflow");break;
                case '*': if(__builtin_mul_overflow(a,b,&r)) fail("integer overflow");break;
                default: if(!b) fail("division by zero");r=op=='/'?a/b:a%b;
            }
            return limit_u(r,bits);
        }
    );
    RUNTIME(
        static I fixed_op(char op,I a,I b) {
            if(op=='*') return check(a*b/10000);
            if(op=='/') return check(a*10000/divisor(b));
            return check(op=='+'?a+b:a-b);
        }
        static I real_i(long double x,unsigned bits) {
            long double edge=(U)1<<(bits-1);
            if(!(x>=-edge && x<edge)) fail("integer conversion out of range");
            return (I)x;
        }
        static U real_u(long double x,unsigned bits) {
            long double edge=(long double)((U)1<<(bits-1))*2;
            if(!(x>=0 && x<edge)) fail("integer conversion out of range");
            return (U)x;
        }
        static float narrow_float(long double x) {
            if(x>FLT_MAX || x< -FLT_MAX) fail("float overflow");
            return (float)x;
        }
    );
}

static void emit_arena(FILE *out)
{
    fputs("#ifdef _WIN32\n#define WIN32_LEAN_AND_MEAN\n#include <windows.h>\n"
          "static void *pages(size_t n){return VirtualAlloc(NULL,n,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);}\n"
          "#else\n#include <sys/mman.h>\n"
          "static void *pages(size_t n){void *p=mmap(NULL,n,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);"
          "return p==MAP_FAILED?NULL:p;}\n#endif\n",out);
    RUNTIME(
        static void *allocate_values(I count,size_t size) {
            static unsigned char *base;
            static size_t pos;
            const size_t capacity=64u*1024*1024;
            size_t start=(pos+15u)&~(size_t)15;
            if(count<0 || (U)count>(capacity-start)/size) fail("collection arena exhausted");
            if(!base) base=pages(capacity);
            if(!base) fail("could not allocate collection arena");
            pos=start+count*size;
            return base+start;
        }
        static I index_check(I i,I n) {
            if(i<0 || i>=n) fail("index out of range");
            return i;
        }
        typedef struct {void *data; I len,capacity;} Sequence;
        static Sequence view(Sequence a,I lo,I hi,int omitted,size_t size) {
            if(omitted) hi=a.len;
            if(lo<0 || lo>hi || hi>a.len) fail("slice bounds out of range");
            if(lo) a.data=(unsigned char *)a.data+lo*size;
            a.len=hi-lo;
            a.capacity-=lo;
            return a;
        }
    );
}
#undef RUNTIME
#endif
