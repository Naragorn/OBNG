#!/usr/bin/env bash
# One line on how fast the machine is allowed to run: the power profile, the CPU's governor, its energy preference
# and whether boost is on. Every run keeps it as the first line of its machine-load.txt (tools/shadow-run.sh,
# tools/obvr-alone-run.sh): a flight in the profile "power-saver" is slower than one in "performance" with no other
# program on the machine, and nothing else in a run's folder says so (found 2026-12-15).
cpu=/sys/devices/system/cpu
printf 'speed profile=%s governor=%s epp=%s boost=%s\n' \
	"$(powerprofilesctl get 2>/dev/null || echo unknown)" \
	"$(cat $cpu/cpu0/cpufreq/scaling_governor 2>/dev/null || echo unknown)" \
	"$(cat $cpu/cpu0/cpufreq/energy_performance_preference 2>/dev/null || echo unknown)" \
	"$(cat $cpu/cpufreq/boost 2>/dev/null || echo unknown)"
