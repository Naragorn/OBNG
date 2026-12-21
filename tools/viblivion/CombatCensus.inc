// Private Classic benchmark only. Include inside StepHooks.cpp's anonymous namespace.
// CombatController.cpp globals and the installed debug display at 0x0061EBF8/FE agree.
LogFn censusLog = nullptr;

void RecordCrowd() {
    struct Interval {
        long long start, end;
        unsigned first, last;
        int pc, total;
    };
    static Interval current = {};
    static unsigned step = 0;
    LARGE_INTEGER tick;
    QueryPerformanceCounter(&tick);
    const int pc = *reinterpret_cast<const volatile int*>(0x00B3B90C);
    const int total = *reinterpret_cast<const volatile int*>(0x00B3B914);
    ++step;
    if (current.first && pc == current.pc && total == current.total && tick.QuadPart - current.start < 10000000) {
        current.end = tick.QuadPart;
        current.last = step;
        return;
    }
    if (current.first && censusLog) {
        censusLog("Crowd %lld %lld %u %u %d %d", current.start, current.end, current.first, current.last,
                  current.pc, current.total);
    }
    current = {tick.QuadPart, tick.QuadPart, step, step, pc, total};
}
