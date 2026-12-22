// SPDX-License-Identifier: MIT
#pragma once

#include <array>
#include <FEXCore/fextl/string.h>
#include <winternl.h>

namespace FEX::Windows {
inline fextl::string GetExecutableFilePath() {
  std::array<WCHAR, PATH_MAX> Buf;
  UNICODE_STRING PathW {.Length = 0, .MaximumLength = Buf.size() * sizeof(WCHAR), .Buffer = Buf.data()};

  if (LdrGetDllFullName(nullptr, &PathW)) {
    return {};
  }

  STRING PathA;
  RtlUnicodeStringToAnsiString(&PathA, &PathW, TRUE);
  fextl::string Path(PathA.Buffer);
  RtlFreeAnsiString(&PathA);

  return Path;
}

inline fextl::string GetSectionFilePath(uint64_t Address) {
  struct {
    MEMORY_SECTION_NAME Info;
    std::array<WCHAR, PATH_MAX> PathW;
  } Buffer;

  if (NtQueryVirtualMemory(NtCurrentProcess(), reinterpret_cast<void*>(Address), MemoryMappedFilenameInformation, &Buffer, sizeof(Buffer), NULL)) {
    return {};
  }

  // Called with ThreadCreationMutex held from the image map notification. Avoid RtlUnicodeStringToAnsiString, which
  // allocates from the process heap: a thread holding the heap lock can be waiting for ThreadCreationMutex in a memory
  // allocation notification.
  const auto& NameW = Buffer.Info.SectionFileName;
  ULONG Size = 0;
  if (RtlUnicodeToMultiByteSize(&Size, NameW.Buffer, NameW.Length)) {
    return {};
  }
  fextl::string Path(Size, '\0');
  ULONG Written = 0;
  if (RtlUnicodeToMultiByteN(Path.data(), Size, &Written, NameW.Buffer, NameW.Length)) {
    return {};
  }
  Path.resize(Written);

  return Path;
}

inline std::string_view BaseName(std::string_view Path) {
  return Path.substr(Path.find_last_of('\\') + 1);
}
} // namespace FEX::Windows
