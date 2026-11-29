#!/usr/bin/env bash
# One shader, one wave, one process. No automatic retries.
set -euo pipefail
if [[ $# != 5 ]]; then
 echo "Usage: bash tools/run_x940_isa_case.sh <radv-direct> <driver.so> off|dot4|dot8 <225..230> <32|64>" >&2; exit 2
fi
case "$3" in off|dot4|dot8) ;; *) exit 2;; esac
case "$4" in 225|226|227|228|229|230) ;; *) exit 2;; esac
case "$5" in 32|64) ;; *) exit 2;; esac
mode="$3"; suite=dot4; setting=0
if [[ "$mode" != off ]]; then setting="$mode"; fi
if [[ "$mode" == dot8 ]]; then suite=dot8; fi
dir=/data/local/tmp/x940-isa-v1
out="x940-isa-$mode-$4-w$5-$(date -u +%Y%m%dT%H%M%SZ)-$$"
mkdir -p "$out"
sha256sum "$1" "$2" > "$out/host-sha256.txt"
adb shell "mkdir -p $dir"
adb push "$1" "$dir/radv-direct"
adb push "$2" "$dir/vulkan.radeon.so"
adb shell "chmod 700 $dir/radv-direct"
adb shell "sha256sum $dir/radv-direct $dir/vulkan.radeon.so" > "$out/device-sha256.txt"
diff <(awk '{print $1}' "$out/host-sha256.txt") <(awk '{print $1}' "$out/device-sha256.txt")
adb shell getprop ro.build.fingerprint > "$out/build.txt"
adb shell uname -a > "$out/kernel.txt"
adb shell 'cat /sys/kernel/gpu/gpu_info 2>&1' > "$out/gpu-before.txt" || true
adb shell 'dmesg 2>&1 | tail -n 160' > "$out/dmesg-before.txt" || true
printf 'mode=%s\nid=%s\nwave=%s\n' "$mode" "$4" "$5" > "$out/case.txt"
set +e
adb shell "cd $dir && LD_LIBRARY_PATH=$dir MESA_SHADER_CACHE_DISABLE=1 RADV_XCLIPSE_ISA_PROBE=$setting RADV_XCLIPSE_COOPMAT_ALU=0 ./radv-direct $dir/vulkan.radeon.so $suite $4 $5" 2>&1 | tee "$out/report.txt"
rc=${PIPESTATUS[0]}
set -e
echo "$rc" > "$out/exit.txt"
adb shell 'cat /sys/kernel/gpu/gpu_info 2>&1' > "$out/gpu-after.txt" || true
adb shell 'dmesg 2>&1 | tail -n 160' > "$out/dmesg-after.txt" || true
verdict=INCONCLUSIVE
if [[ "$rc" == 0 ]] && grep -Eq "^PROBE_CHECK\\|id=$4\\|wave=$5\\|expected=$suite\\|checked=64\\|mismatch=0\\|wave_mismatch=0\\|distinguishing=[1-9][0-9]*" "$out/report.txt"; then
 if [[ "$mode" == off ]]; then verdict=BASELINE_PASS
 elif [[ "$mode" == dot4 ]] && grep -Eq "X940_ISA_WORD\\|mode=1\\|wave=$5\\|op=0x1[67]\\|" "$out/report.txt"; then verdict=NUMERIC_AND_ENCODING_PASS
 elif [[ "$mode" == dot8 ]] && grep -Eq "X940_ISA_WORD\\|mode=2\\|wave=$5\\|op=0x1[89]\\|" "$out/report.txt"; then verdict=NUMERIC_AND_ENCODING_PASS
 fi
fi
echo "$verdict" | tee "$out/verdict.txt"
python3 -m zipfile -c "$out.zip" "$out"
echo "Report: $out.zip"
if [[ "$verdict" == INCONCLUSIVE ]]; then echo "Stop here; inspect report before another GPU dispatch." >&2; exit 1; fi
