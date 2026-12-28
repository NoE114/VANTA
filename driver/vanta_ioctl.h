/* VANTA shared IOCTL contract.
 * Used by: kernel driver (vanta_driver.c) and user-mode loader/reader.
 * Plain types only so the header compiles in kernel and user mode alike.
 */

#ifndef VANTA_IOCTL_H
#define VANTA_IOCTL_H

#ifdef _KERNEL_MODE
#include <ntddk.h>
#else
#include <windows.h>
#endif

typedef struct _VANTA_READ_IN {
    unsigned long  pid;   /* target process id          */
    unsigned long long addr;   /* virtual address in target    */
    unsigned long  size;   /* bytes to read (<= VANTA_MAX_READ) */
} VANTA_READ_IN, *PVANTA_READ_IN;

typedef struct _VANTA_READ_IO {
    VANTA_READ_IN  in;
    unsigned char  data[1];   /* output: copied bytes */
} VANTA_READ_IO, *PVANTA_READ_IO;

typedef struct _VANTA_INFO_OUT {
    unsigned char magic[4];   /* 'V','A','N','T' */
    unsigned char version;
    unsigned char reserved;
} VANTA_INFO_OUT, *PVANTA_INFO_OUT;

typedef struct _VANTA_BASE_OUT {
    unsigned long long base;  /* main module load address */
    unsigned long size;       /* SizeOfImage */
    unsigned long reserved;
} VANTA_BASE_OUT, *PVANTA_BASE_OUT;

#define VANTA_MAX_READ (1UL << 20)   /* 1 MiB per read */

#define IOCTL_VANTA_READ  CTL_CODE(FILE_DEVICE_UNKNOWN, 0x900, METHOD_BUFFERED, FILE_ANY_ACCESS)
#define IOCTL_VANTA_INFO  CTL_CODE(FILE_DEVICE_UNKNOWN, 0x901, METHOD_BUFFERED, FILE_ANY_ACCESS)
#define IOCTL_VANTA_BASE  CTL_CODE(FILE_DEVICE_UNKNOWN, 0x902, METHOD_BUFFERED, FILE_ANY_ACCESS)

/* Helper driver (vuln-bootstrap) IOCTLs: kernel alloc + kernel call. */
#define IOCTL_VANTA_HELPER_ALLOC CTL_CODE(FILE_DEVICE_UNKNOWN, 0x910, METHOD_BUFFERED, FILE_ANY_ACCESS)
#define IOCTL_VANTA_HELPER_CALL  CTL_CODE(FILE_DEVICE_UNKNOWN, 0x911, METHOD_BUFFERED, FILE_ANY_ACCESS)
#define IOCTL_VANTA_HELPER_BASE  CTL_CODE(FILE_DEVICE_UNKNOWN, 0x912, METHOD_BUFFERED, FILE_ANY_ACCESS)

typedef struct _VANTA_HELPER_ALLOC_IN { unsigned long long size; } VANTA_HELPER_ALLOC_IN, *PVANTA_HELPER_ALLOC_IN;
typedef struct _VANTA_HELPER_ALLOC_OUT { unsigned long long va; } VANTA_HELPER_ALLOC_OUT, *PVANTA_HELPER_ALLOC_OUT;
typedef struct _VANTA_HELPER_CALL_IN { unsigned long long fn; unsigned long long arg1; unsigned long long arg2; } VANTA_HELPER_CALL_IN, *PVANTA_HELPER_CALL_IN;
typedef struct _VANTA_HELPER_CALL_OUT { long status; } VANTA_HELPER_CALL_OUT, *PVANTA_HELPER_CALL_OUT;

#endif /* VANTA_IOCTL_H */