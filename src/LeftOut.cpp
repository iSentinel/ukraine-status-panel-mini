// Stands in for the library functions that the firmware leaves out
// (tools/leave_out_unused.py lists them and says why). Nothing calls it.
extern "C" void* uspLeftOut() { return nullptr; }
