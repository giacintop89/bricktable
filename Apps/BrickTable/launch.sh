#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 giacintop89
APP_DIR=$(CDPATH= cd "$(dirname "$0")" && pwd) || exit 1
cd "$APP_DIR" || exit 1
export LD_LIBRARY_PATH="/usr/trimui/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export SDL_AUDIODRIVER="${SDL_AUDIODRIVER:-alsa}"

# Less heat, no crackles: keep the CPU clock in a narrow band while the synth runs and
# restore it on exit. A floor matters as much as the cap: waking from a very low clock is
# too slow for audio. BRICKTABLE_MAX_KHZ=0 leaves the clock alone.
MIN_KHZ="${BRICKTABLE_MIN_KHZ:-1008000}"
MAX_KHZ="${BRICKTABLE_MAX_KHZ:-1416000}"
CPUFREQ="${BRICKTABLE_CPUFREQ:-/sys/devices/system/cpu/cpufreq}"
SAVED="${BRICKTABLE_CPU_STATE:-/tmp/bricktable-cpu.state}"
# One log per session, in memory: writing to the card while the sound is late would make it later. It is copied here on exit.
LOG="${BRICKTABLE_LOG:-/tmp/bricktable.log}"
[ -s "$LOG" ] && cp "$LOG" "$APP_DIR/bricktable-prev.log" # that session was killed before it could
: > "$LOG" 2>/dev/null || { LOG=bricktable.log; : > "$LOG"; }
uname -a >> "$LOG"

put() { [ -w "$2" ] && echo "$1" > "$2" 2>/dev/null; }

# Highest supported clock of policy $1 not above $2, or $2 itself when the list is missing.
supported() {
    best=0
    for khz in $(cat "$1/scaling_available_frequencies" 2>/dev/null); do
        [ "$khz" -le "$2" ] && [ "$khz" -gt "$best" ] && best=$khz
    done
    [ "$best" -gt 0 ] || best=$2
    echo "$best"
}

restore_cpu() {
    [ -f "$SAVED" ] || return 0
    while read -r policy governor min max; do
        put "$max" "$policy/scaling_max_freq"
        put "$min" "$policy/scaling_min_freq"
        put "$governor" "$policy/scaling_governor"
    done < "$SAVED"
    rm -f "$SAVED"
}

cap_cpu() {
    case "$MAX_KHZ" in ''|0|*[!0-9]*) return 0;; esac
    restore_cpu # left over from a session that was killed
    for policy in "$CPUFREQ"/policy*; do
        [ -r "$policy/scaling_max_freq" ] || continue
        read -r governor < "$policy/scaling_governor"
        read -r min < "$policy/scaling_min_freq"
        read -r max < "$policy/scaling_max_freq"
        echo "$policy $governor $min $max" >> "$SAVED"
        high=$(supported "$policy" "$MAX_KHZ"); [ "$high" -lt "$max" ] || high=$max
        low=$(supported "$policy" "$MIN_KHZ"); [ "$low" -lt "$high" ] || low=$high
        # Lower the floor first: the kernel refuses a maximum below the minimum.
        put "$(cat "$policy/cpuinfo_min_freq" 2>/dev/null || echo "$min")" "$policy/scaling_min_freq"
        put "$high" "$policy/scaling_max_freq"
        put "$low" "$policy/scaling_min_freq"
        case "$governor" in performance|powersave|userspace)
            for g in ondemand schedutil conservative; do
                if grep -qw "$g" "$policy/scaling_available_governors" 2>/dev/null; then
                    put "$g" "$policy/scaling_governor"; break
                fi
            done;;
        esac
        echo "CPU $policy: was $governor $min-$max, now $(cat "$policy/scaling_governor") $(cat "$policy/scaling_min_freq")-$(cat "$policy/scaling_max_freq")" >> "$LOG"
    done
}

# After RetroArch the firmware leaves two of the four cores off until the next boot. The sound wants one that
# interrupts and drawing leave alone: all of them are on while the synth runs, then they go back as they were.
CPUS="${BRICKTABLE_CPUS:-/sys/devices/system/cpu}"
WOKEN=
wake_cores() {
    for core in "$CPUS"/cpu[0-9]*/online; do
        [ "$(cat "$core" 2>/dev/null)" = 0 ] || continue
        put 1 "$core" && WOKEN="$WOKEN $core"
    done
    echo "Cores: $(cat "$CPUS/online" 2>/dev/null), woken:${WOKEN:- none}" >> "$LOG"
}
rest_cores() { for core in $WOKEN; do put 0 "$core"; done; WOKEN=; }

# The kernel writes its messages on a slow serial line with interrupts off, about 9 ms each: unplugging a keyboard was
# enough to interrupt the sound. They stay out of the line, not out of the log below, and the interrupt that asks for
# more sound leaves the first core, where all the others are.
PROC="${BRICKTABLE_PROC:-/proc}"
KERNEL="${BRICKTABLE_KERNEL_STATE:-/tmp/bricktable-kernel.state}"
restore_kernel() {
    [ -f "$KERNEL" ] || return 0
    while read -r file value; do put "$value" "$file"; done < "$KERNEL"
    rm -f "$KERNEL"
}
keep_and_put() { [ -w "$2" ] && echo "$2 $(cat "$2")" >> "$KERNEL" && put "$1" "$2"; }
quiet_kernel() {
    restore_kernel # left over from a session that was killed
    keep_and_put 1 "$PROC/sys/kernel/printk"
}
move_audio_interrupt() {
    irq=$(sed -n 's/^ *\([0-9]*\):.*dma-controller$/\1/p' "$PROC/interrupts" 2>/dev/null | head -n 1)
    [ -n "$irq" ] && [ "$(cat "$CPUS/cpu2/online" 2>/dev/null)" = 1 ] && keep_and_put 4 "$PROC/irq/$irq/smp_affinity"
    echo "Kernel console: $(cat "$PROC/sys/kernel/printk" 2>/dev/null). Audio interrupt ${irq:-not found}: cores $(cat "$PROC/irq/$irq/smp_affinity" 2>/dev/null)" >> "$LOG"
}

temperature() {
    for zone in /sys/class/thermal/thermal_zone*; do
        [ -r "$zone/temp" ] && echo "Temperature $1: $(cat "$zone/type" 2>/dev/null) $(cat "$zone/temp" 2>/dev/null)" >> "$LOG"
    done
}

# No standby while the synth is open: the firmware counts only the buttons of the console, not the
# notes that arrive over USB. stay_awake stops the idle timer; with stay_alive the power button
# turns the screen off without suspending. The firmware itself clears both before opening an app.
AWAKE="${BRICKTABLE_AWAKE_DIR:-/tmp}"
leave() {
    rm -f "$AWAKE/stay_awake" "$AWAKE/stay_alive"; restore_cpu; rest_cores; restore_kernel
    [ "$LOG" = bricktable.log ] || { cp "$LOG" "$APP_DIR/bricktable.log" && rm -f "$LOG"; }
}

CHILD=
trap '[ -n "$CHILD" ] && kill -TERM "$CHILD" 2>/dev/null' TERM INT HUP
trap leave EXIT
echo 1 > "$AWAKE/stay_awake"; echo 1 > "$AWAKE/stay_alive"
temperature start
quiet_kernel
wake_cores
move_audio_interrupt
cap_cpu
"${BRICKTABLE_BINARY:-./bricktable}" >> "$LOG" 2>&1 &
CHILD=$!
wait "$CHILD"; STATUS=$?
while kill -0 "$CHILD" 2>/dev/null; do wait "$CHILD"; STATUS=$?; done # a signal interrupts the first wait
temperature end
echo "Cores at exit: $(cat "$CPUS/online" 2>/dev/null)" >> "$LOG"
grep -i "dma-controller\|ohci" "$PROC/interrupts" >> "$LOG" 2>/dev/null
echo "--- kernel" >> "$LOG"; dmesg 2>/dev/null | tail -n 150 >> "$LOG"
exit "$STATUS"
