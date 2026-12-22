# libgcc 의 소수 계산 목적 파일만 꺼내 하나로 묶는다: softfloat_itcm.sh <gcc> <결과 .itcm.o>
set -e
CC="$1"; OUT="$(pwd)/$2"
LIB="$("$CC" -mthumb -mcpu=arm946e-s+nofp -print-libgcc-file-name)"
mkdir -p build/softfloat
cd build/softfloat
"${CC%gcc}ar" x "$LIB" _arm_addsubsf3.o _arm_muldivsf3.o _arm_cmpsf2.o _arm_fixsfsi.o
"$CC" -mthumb -mcpu=arm946e-s+nofp -nostdlib -r -o "$OUT" _arm_addsubsf3.o _arm_muldivsf3.o _arm_cmpsf2.o _arm_fixsfsi.o
