# libgcc 의 소수 계산 목적 파일만 꺼내 하나로 묶는다: softfloat_itcm.sh <gcc> <결과 .itcm.o>
set -e
CC="$1"; OUT="$(pwd)/$2"
LIB="$("$CC" -mthumb -mcpu=arm946e-s+nofp -print-libgcc-file-name)"
mkdir -p build/softfloat
cd build/softfloat
"${CC%gcc}ar" x "$LIB" _arm_addsubsf3.o _arm_muldivsf3.o _arm_cmpsf2.o _arm_fixsfsi.o
"$CC" -mthumb -mcpu=arm946e-s+nofp -nostdlib -r -o "$OUT" _arm_addsubsf3.o _arm_muldivsf3.o _arm_cmpsf2.o _arm_fixsfsi.o
# 비교 함수는 source/fpu.c 의 짧은 것으로 바꿔 쓴다: 같은 이름이 있으면 그쪽이 이긴다
"${CC%gcc}objcopy" -W __aeabi_fcmplt -W __aeabi_fcmple -W __aeabi_fcmpgt -W __aeabi_fcmpge -W __aeabi_fcmpeq "$OUT"
