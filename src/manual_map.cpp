// VANTA manual-map loader implementation (route C).
// PE parse + relocate + import-resolve + entry extraction.
// Kernel-allocation and import-resolution are injected callbacks.

#include "manual_map.h"

#include <cstring>

static const IMAGE_DOS_HEADER* Dos(const unsigned char* img) {
    return reinterpret_cast<const IMAGE_DOS_HEADER*>(img);
}
static const IMAGE_NT_HEADERS64* Nt(const unsigned char* img) {
    return reinterpret_cast<const IMAGE_NT_HEADERS64*>(
        img + Dos(img)->e_lfanew);
}

SIZE_T VANTA_PeImageSize(const unsigned char* img) {
    return Nt(img)->OptionalHeader.SizeOfImage;
}

bool VANTA_PeParseOk(const unsigned char* img, SIZE_T imgSize) {
    if (imgSize < sizeof(IMAGE_DOS_HEADER)) return false;
    if (Dos(img)->e_magic != IMAGE_DOS_SIGNATURE) return false;
    const IMAGE_NT_HEADERS64* nt = Nt(img);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return false;
    if (nt->FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64) return false;
    if (nt->OptionalHeader.SizeOfImage > imgSize * 64) return false; // sanity
    return true;
}

bool VANTA_ManualMapPe(const unsigned char* img, SIZE_T imgSize,
                       VANTA_AllocFn alloc, void* allocCtx,
                       VANTA_ResolveFn resolve, void* resolveCtx,
                       VANTA_MappedDriver* out) {
    if (!out || !alloc || !resolve) return false;
    if (!VANTA_PeParseOk(img, imgSize)) return false;

    const IMAGE_NT_HEADERS64* nt = Nt(img);
    const IMAGE_OPTIONAL_HEADER64* opt = &nt->OptionalHeader;
    const IMAGE_FILE_HEADER* fh = &nt->FileHeader;
    const IMAGE_SECTION_HEADER* secs = IMAGE_FIRST_SECTION(nt);

    // 1. allocate kernel memory
    void* base = alloc(opt->SizeOfImage, allocCtx);
    if (!base) return false;
    unsigned char* kBase = static_cast<unsigned char*>(base);
    std::memset(kBase, 0, opt->SizeOfImage);

    // 2. copy headers + sections
    std::memcpy(kBase, img, fh->SizeOfHeaders);
    for (int i = 0; i < fh->NumberOfSections; i++) {
        const IMAGE_SECTION_HEADER* s = &secs[i];
        if (s->SizeOfRawData == 0) continue;
        if (s->VirtualAddress + s->SizeOfRawData > opt->SizeOfImage) return false;
        std::memcpy(kBase + s->VirtualAddress, img + s->PointerToRawData, s->SizeOfRawData);
    }

    // 3. relocations
    const DWORD delta = static_cast<DWORD>(reinterpret_cast<unsigned long long>(base)
                                         - opt->ImageBase);
    if (delta != 0) {
        for (int i = 0; i < fh->NumberOfSections; i++) {
            const IMAGE_SECTION_HEADER* s = &secs[i];
            if (std::memcmp(s->Name, ".reloc", 6) != 0) continue;
            const unsigned char* r = kBase + s->VirtualAddress;
            const unsigned char* rEnd = r + s->SizeOfRawData;
            while (r + 8 <= rEnd) {
                DWORD pageRVA = *reinterpret_cast<const DWORD*>(r);
                r += 4;
                if (pageRVA == 0) break;
                const unsigned short* entries = reinterpret_cast<const unsigned short*>(r);
                DWORD type = (*entries >> 12) & 0xF;
                DWORD offset = (*entries & 0xFFF);
                while (type != 0) {
                    unsigned long long* patchAt = reinterpret_cast<unsigned long long*>(
                        kBase + pageRVA + offset);
                    *patchAt += delta;
                    r += 2;
                    type = (*entries >> 12) & 0xF;
                    offset = (*entries & 0xFFF);
                    entries++;
                }
            }
        }
    }

    // 4. imports: resolve kernel symbols via callback, patch IAT
    const IMAGE_DATA_DIRECTORY& impDir = opt->DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (impDir.VirtualAddress != 0) {
        const IMAGE_IMPORT_DESCRIPTOR* imp = reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR*>(
            kBase + impDir.VirtualAddress);
        for (; imp->Name != 0; imp++) {
            const char* moduleName = reinterpret_cast<const char*>(kBase + imp->Name);
            const IMAGE_THUNK_DATA64* thunk = reinterpret_cast<const IMAGE_THUNK_DATA64*>(
                kBase + (imp->FirstThunk ? imp->FirstThunk : imp->OriginalFirstThunk));
            for (; thunk->u1.AddressOfData != 0; thunk++) {
                const char* fnName = nullptr;
                char composed[256];
                if (thunk->u1.Ordinal & IMAGE_ORDINAL_FLAG64) {
                    std::snprintf(composed, sizeof(composed), "%s!#%llu",
                                  moduleName, (unsigned long long)(thunk->u1.Ordinal & 0xFFFF));
                    fnName = composed;
                } else {
                    const IMAGE_IMPORT_BY_NAME* ibn = reinterpret_cast<const IMAGE_IMPORT_BY_NAME*>(
                        kBase + thunk->u1.AddressOfData);
                    std::snprintf(composed, sizeof(composed), "%s!%s",
                                  moduleName, ibn->Name);
                    fnName = composed;
                }
                void* fn = resolve(fnName, resolveCtx);
                if (!fn) return false;
                thunk->u1.Function = reinterpret_cast<unsigned long long>(fn);
            }
        }
    }

    // 5. entry point
    out->base = base;
    out->size = opt->SizeOfImage;
    out->entry = kBase + opt->AddressOfEntryPoint;
    return true;
}