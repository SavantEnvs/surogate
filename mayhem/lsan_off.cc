// Leak detection is off for every target (not the bug class fuzzed here); ASan and UBSan stay active.
extern "C" int __lsan_is_turned_off() { return 1; }
