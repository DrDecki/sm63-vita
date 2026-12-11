// How the memory the system gives the game is split between the normal heap
// (malloc) and the linear heap (textures, sounds).
//
// libctru splits it in two halves, but the game mallocs little: the biggest
// thing is a room's collision masks (about 3 MB for the castle grounds). The
// textures are what runs out (the pause menu, Bowser), so the normal heap gets
// a fixed size and the linear heap gets everything else.
//
// This is libctru's __system_allocateHeaps (libctru/source/system/allocateHeaps.c)
// with only the sizes changed.
#include <3ds.h>
#include <3ds/allocator/mappable.h>

#define HEAP_SIZE (12 << 20)

extern char *fake_heap_start;
extern char *fake_heap_end;

u32 __ctru_heap;
u32 __ctru_linear_heap;
u32 __ctru_heap_size;
u32 __ctru_linear_heap_size;

void __system_allocateHeaps(void)
{
	Handle reslimit = 0;
	if (R_FAILED(svcGetResourceLimit(&reslimit, CUR_PROCESS_HANDLE)))
		svcBreak(USERBREAK_PANIC);
	s64 maxCommit = 0, currentCommit = 0;
	ResourceLimitType type = RESLIMIT_COMMIT;
	svcGetResourceLimitLimitValues(&maxCommit, reslimit, &type, 1);
	svcGetResourceLimitCurrentValues(&currentCommit, reslimit, &type, 1);
	svcCloseHandle(reslimit);
	u32 remaining = (u32)(maxCommit - currentCommit) & ~0xFFF;

	// never less than libctru would give, when there is little memory
	__ctru_heap_size = remaining / 2 < HEAP_SIZE ? (remaining - remaining / 2) & ~0xFFF : HEAP_SIZE;
	__ctru_linear_heap_size = remaining - __ctru_heap_size;

	if (R_FAILED(svcControlMemory(&__ctru_heap, OS_HEAP_AREA_BEGIN, 0x0, __ctru_heap_size, MEMOP_ALLOC,
	                              MEMPERM_READ | MEMPERM_WRITE)))
		svcBreak(USERBREAK_PANIC);
	if (R_FAILED(svcControlMemory(&__ctru_linear_heap, 0x0, 0x0, __ctru_linear_heap_size, MEMOP_ALLOC_LINEAR,
	                              MEMPERM_READ | MEMPERM_WRITE)))
		svcBreak(USERBREAK_PANIC);
	mappableInit(OS_MAP_AREA_BEGIN, OS_MAP_AREA_END);
	fake_heap_start = (char *)__ctru_heap;
	fake_heap_end = fake_heap_start + __ctru_heap_size;
}
