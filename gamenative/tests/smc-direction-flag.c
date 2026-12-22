/*
 * Test for 0026: self-modifying code inside the running block must keep the direction flag.
 *
 * Code is placed on a writable and executable page (an RWX image section of this program, and
 * memory from VirtualAlloc) and run from there. It sets DF with `std` and runs `rep stosb` into
 * data on its own page. The first store faults because the page holds translated code, FEX
 * rebuilds the guest state and single-steps the store. If DF was still only in the JIT's register
 * cache, the rebuilt state has DF clear and the bytes are zeroed forward instead of backward.
 * Packed DLLs that wipe their import names this way (bassmix.dll in FTL: Faster Than Light) then
 * fail to load. The test also rewrites an immediate of the next instruction from inside a block.
 *
 * Build: i686-w64-mingw32-gcc -O2 -o smc-direction-flag32.exe smc-direction-flag.c
 *        x86_64-w64-mingw32-gcc -O2 -o smc-direction-flag64.exe smc-direction-flag.c
 * Exits 0 when every case passes and prints each failure otherwise.
 */
#include <windows.h>
#include <stdio.h>
#include <string.h>

#define PAGE 4096
#define IMAGE_PAGES 16

/* An RWX section in this image, like the unpack target of a packed DLL. */
__asm__(".section .smc,\"dwx\"\n"
        ".balign 4096\n"
        ".globl smc_image_pages\n"
        "smc_image_pages:\n"
        ".fill 65536,1,0xcc\n"
        ".text\n");
extern unsigned char smc_image_pages[] __asm__("smc_image_pages");

#if defined(__x86_64__)
/* push rdi; mov rdi, rcx; mov rcx, rdx; xor eax, eax; std; rep stosb; cld; pop rdi; ret */
static const unsigned char WipeBackward[] = {0x57, 0x48, 0x89, 0xcf, 0x48, 0x89, 0xd1, 0x31, 0xc0, 0xfd, 0xf3, 0xaa, 0xfc, 0x5f, 0xc3};
#else
/* push edi; mov edi, [esp+8]; mov ecx, [esp+12]; xor eax, eax; std; rep stosb; cld; pop edi; ret */
static const unsigned char WipeBackward[] = {0x57, 0x8b, 0x7c, 0x24, 0x08, 0x8b, 0x4c, 0x24, 0x0c, 0x31, 0xc0, 0xfd, 0xf3, 0xaa, 0xfc, 0x5f, 0xc3};
#endif
typedef void (*WipeFn)(unsigned char* Last, size_t Count);
typedef int (*RetFn)(void);

#define CODE_OFFSET 0x40
#define PATCH_OFFSET 0x80
#define DATA_OFFSET 0x200
#define DATA_SIZE 0x80
#define WIPE_END 0x40
#define WIPE_COUNT 0x20

static int Failures;

static void TestWipe(const char* Kind, unsigned char* Page) {
  unsigned char* Data = Page + DATA_OFFSET;
  memset(Data, 'A', DATA_SIZE);
  memcpy(Page + CODE_OFFSET, WipeBackward, sizeof(WipeBackward));
  FlushInstructionCache(GetCurrentProcess(), Page, PAGE);

  ((WipeFn)(Page + CODE_OFFSET))(Data + WIPE_END - 1, WIPE_COUNT);

  for (int i = 0; i < DATA_SIZE; i++) {
    const int Wiped = i >= WIPE_END - WIPE_COUNT && i < WIPE_END;
    const unsigned char Expected = Wiped ? 0 : 'A';
    if (Data[i] != Expected) {
      printf("FAIL %s backward wipe on page %p: byte %d is 0x%02x, expected 0x%02x\n", Kind, (void*)Page, i, Data[i], Expected);
      Failures++;
      return;
    }
  }
}

static void TestPatchNext(const char* Kind, unsigned char* Page) {
  unsigned char* Code = Page + PATCH_OFFSET;
#if defined(__x86_64__)
  /* mov byte [rip+1], 2; mov eax, 1; ret: the first store changes the immediate of the mov */
  const unsigned char Bytes[] = {0xc6, 0x05, 0x01, 0x00, 0x00, 0x00, 0x02, 0xb8, 0x01, 0x00, 0x00, 0x00, 0xc3};
  memcpy(Code, Bytes, sizeof(Bytes));
#else
  /* mov byte [Code+8], 2; mov eax, 1; ret */
  const unsigned char Bytes[] = {0xc6, 0x05, 0, 0, 0, 0, 0x02, 0xb8, 0x01, 0x00, 0x00, 0x00, 0xc3};
  memcpy(Code, Bytes, sizeof(Bytes));
  const DWORD Target = (DWORD)(ULONG_PTR)(Code + 8);
  memcpy(Code + 2, &Target, sizeof(Target));
#endif
  FlushInstructionCache(GetCurrentProcess(), Page, PAGE);

  const int Result = ((RetFn)Code)();
  if (Result != 2) {
    printf("FAIL %s patch of the next instruction on page %p: returned %d, expected 2\n", Kind, (void*)Page, Result);
    Failures++;
  }
}

int main(void) {
  for (int i = 0; i < IMAGE_PAGES; i += 2) {
    TestWipe("image section", smc_image_pages + i * PAGE);
    TestPatchNext("image section", smc_image_pages + (i + 1) * PAGE);
  }

  for (int i = 0; i < 8; i++) {
    unsigned char* Page = VirtualAlloc(NULL, 2 * PAGE, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!Page) {
      printf("FAIL VirtualAlloc: %lu\n", GetLastError());
      return 1;
    }
    TestWipe("VirtualAlloc", Page);
    TestPatchNext("VirtualAlloc", Page + PAGE);
    VirtualFree(Page, 0, MEM_RELEASE);
  }

  if (Failures) {
    printf("%d case(s) failed\n", Failures);
    return 1;
  }
  printf("all cases passed\n");
  return 0;
}
