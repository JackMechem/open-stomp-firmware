/* A shell for the pedal (tools/osshell.py build): its file, and the one function the pedal calls. */
#include "oss/shell.h"
#include SHELL_PATH

extern "C" __attribute__((section(".text.oss_entry"), used)) void oss_entry(oss_call *c) { oss_run(c); }
