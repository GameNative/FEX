/*
 * Manual test for 0025: loads and frees DLLs on 4 threads while 4 other threads grow and shrink the
 * process heap. With EnableCodeCachingWIP (or EnableCodeMap) on, the image map notification used to
 * allocate from the process heap while holding the lock that the heap growth notification takes,
 * and this program hung.
 *
 * Build (x64): x86_64-w64-mingw32-gcc -O2 -o heap-loader-stress.exe heap-loader-stress.c
 * Run under FEX with FEX_ENABLECODECACHINGWIP=1. Exits 0 after the run time (default 30 s, or the
 * first argument in seconds); a hang is the failure. Exits 1 if a DLL fails to load.
 */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>

static const wchar_t* const Dlls[] = {
  L"dnsapi.dll", L"iphlpapi.dll", L"nsi.dll",      L"ws2_32.dll", L"winhttp.dll",
  L"crypt32.dll", L"secur32.dll", L"setupapi.dll", L"shell32.dll", L"ole32.dll",
};

static volatile LONG Stop;
static volatile LONG Failed;
static volatile LONG64 Loads;
static volatile LONG64 Allocs;

static DWORD WINAPI LoaderThread(void* Arg) {
  unsigned Index = (unsigned)(ULONG_PTR)Arg;
  while (!Stop) {
    const wchar_t* Name = Dlls[Index++ % (sizeof(Dlls) / sizeof(Dlls[0]))];
    HMODULE Module = LoadLibraryW(Name);
    if (!Module) {
      fwprintf(stderr, L"LoadLibrary %ls failed: %lu\n", Name, GetLastError());
      InterlockedExchange(&Failed, 1);
      InterlockedExchange(&Stop, 1);
      break;
    }
    FreeLibrary(Module);
    InterlockedIncrement64(&Loads);
  }
  return 0;
}

static DWORD WINAPI HeapThread(void* Arg) {
  HANDLE Heap = GetProcessHeap();
  unsigned Seed = (unsigned)(ULONG_PTR)Arg * 2654435761u;
  void* Blocks[8] = {0};
  while (!Stop) {
    for (int i = 0; i < 8; i++) {
      Seed = Seed * 1103515245u + 12345u;
      SIZE_T Size = (SIZE_T)(1 + (Seed >> 16) % 8) << 20;
      Blocks[i] = HeapAlloc(Heap, 0, Size);
      if (Blocks[i]) {
        ((volatile char*)Blocks[i])[0] = 1;
        ((volatile char*)Blocks[i])[Size - 1] = 1;
      }
      InterlockedIncrement64(&Allocs);
    }
    for (int i = 0; i < 8; i++) {
      if (Blocks[i]) {
        HeapFree(Heap, 0, Blocks[i]);
        Blocks[i] = NULL;
      }
    }
  }
  return 0;
}

int main(int argc, char** argv) {
  DWORD Seconds = argc > 1 ? (DWORD)atoi(argv[1]) : 30;
  HANDLE Threads[8];
  for (int i = 0; i < 4; i++) {
    Threads[i] = CreateThread(NULL, 0, LoaderThread, (void*)(ULONG_PTR)(i * 3), 0, NULL);
    Threads[4 + i] = CreateThread(NULL, 0, HeapThread, (void*)(ULONG_PTR)(i + 1), 0, NULL);
  }

  for (DWORD Elapsed = 0; Elapsed < Seconds && !Stop; Elapsed++) {
    Sleep(1000);
    printf("%lus: %lld loads, %lld heap allocations\n", Elapsed + 1, (long long)Loads, (long long)Allocs);
    fflush(stdout);
  }
  InterlockedExchange(&Stop, 1);
  WaitForMultipleObjects(8, Threads, TRUE, INFINITE);

  printf("%s: %lld loads, %lld heap allocations\n", Failed ? "FAILED" : "OK", (long long)Loads, (long long)Allocs);
  return Failed ? 1 : 0;
}
