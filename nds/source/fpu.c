// 소수 계산 가운데 비교와 제곱근을 빠르게 (DS 에는 소수 장치가 없다). 값은 libgcc·libm 과 한 비트도 다르지 않다.
// 비교: libgcc 는 한 번 견주는 데 함수 세 겹을 거친다 (45박자쯤) → 한 겹 (15박자쯤). 랠리 한 장에 1ms 가까이 들었다
// 제곱근: libm 은 한 비트씩 구한다 (400박자쯤) → 제곱근 장치(64비트, 26박자)로 정수 제곱근을 구해 반올림한다
#if !defined(SPIKE_HOST)
#include <nds.h>
#define FN(name) __attribute__((naked, target("arm"), section(".itcm.text.fpu." #name), used)) int name(float a, float b)
// r0 < r1 인가. 둘 다 0 이면(부호가 달라도) 같다, NaN 이 끼면 거짓. 둘 다 음수면 비트 크기가 거꾸로다
#define BODY(A, B, ZERO, T, F, CT, CF) __asm__( \
    "orr r2, " A ", " B "\n movs r2, r2, lsl #1\n moveq r0, #" ZERO "\n bxeq lr\n" \
    "mov r3, #0xff000000\n cmp r3, " A ", lsl #1\n cmphs r3, " B ", lsl #1\n movlo r0, #0\n bxlo lr\n" \
    "ands r2, " A ", " B "\n bmi 1f\n cmp " A ", " B "\n mov" CT " r0, #" T "\n mov" CF " r0, #" F "\n bx lr\n" \
    "1: cmp " B ", " A "\n mov" CT " r0, #" T "\n mov" CF " r0, #" F "\n bx lr\n")
FN(__aeabi_fcmplt) { BODY("r0", "r1", "0", "1", "0", "lt", "ge"); }
FN(__aeabi_fcmpgt) { BODY("r1", "r0", "0", "1", "0", "lt", "ge"); }
FN(__aeabi_fcmple) { BODY("r0", "r1", "1", "1", "0", "le", "gt"); }
FN(__aeabi_fcmpge) { BODY("r1", "r0", "1", "1", "0", "le", "gt"); }
FN(__aeabi_fcmpeq) {
    __asm__("orr r2, r0, r1\n movs r2, r2, lsl #1\n moveq r0, #1\n bxeq lr\n"
            "mov r3, #0xff000000\n cmp r3, r0, lsl #1\n movlo r0, #0\n bxlo lr\n"
            "cmp r0, r1\n moveq r0, #1\n movne r0, #0\n bx lr\n");
}
__attribute__((target("arm"), section(".itcm.text.fpu.sqrtf"))) float sqrtf(float x) {
    union { float f; uint32_t u; } v = {x};
    int e = (int)(v.u >> 23);
    if (e == 0 || e >= 255) {      // 0·아주 작은 수·음수·무한·NaN
        if (!(v.u << 1) || v.u == 0x7F800000u) return x;      // ±0, +무한
        if (v.u >> 31 || e == 255) { v.u = 0x7FC00000u; return v.f; }
        int s = __builtin_clz(v.u) - 8; v.u <<= s; e = 1 - s;
    }
    uint32_t m = (v.u & 0x7FFFFF) | 0x800000;
    e -= 127;
    if (e & 1) { m <<= 1; e--; }      // x = m / 2^23 × 2^e, 짝수 e. m 은 2^23 이상 2^25 미만
    REG_SQRTCNT = SQRT_64;
    REG_SQRT_PARAM_L = 0; REG_SQRT_PARAM_H = m << 7;      // (m × 2^39) 의 제곱근 = √(m/2^23) × 2^31
    while (REG_SQRTCNT & SQRT_BUSY) ;
    const uint32_t r = REG_SQRT_RESULT;      // 2^31 이상 2^32 미만: 위 24비트가 답, 그 밑 한 비트로 반올림 (제곱근은 꼭 가운데에 떨어지지 않는다)
    v.u = ((uint32_t)((e >> 1) + 126) << 23) + (r >> 8) + (r >> 7 & 1);
    return v.f;
}
#endif
