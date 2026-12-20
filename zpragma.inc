// The stack is at the top of main memory, below the banks at 0xC000.
#pragma output REGISTER_SP = 0xBFE0
#pragma output CLIB_MALLOC_HEAP_SIZE = 0
#pragma output CLIB_STDIO_HEAP_SIZE = 0
#pragma output CLIB_EXIT_STACK_SIZE = 1
// The variables go in 0x6000-0x7FFF (the second half of bank 5), so main
// memory keeps 0x8000-0xBFE0 for code and the stack. The ULA is off.
#pragma output CRT_ORG_BSS = 0x6000
