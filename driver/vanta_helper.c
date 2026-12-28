/* VANTA helper driver (vuln-bootstrap). Minimal kernel primitive provider:
 *   IOCTL_VANTA_HELPER_ALLOC - allocate NonPagedPool, return kernel VA.
 *   IOCTL_VANTA_HELPER_CALL  - invoke a kernel function pointer in kernel
 *                              context under SEH, return its status.
 * Self-signed; loads under test-signing (SB off). Used to give the manual-mapped
 * main driver a kernel-alloc + kernel-entry primitive for free.
 */

#include <ntddk.h>
#include "vanta_ioctl.h"

#define HELPER_DEVICE_NAME L"\\Device\\VantaHelper"
#define HELPER_LINK_NAME   L"\\??\\VantaHelper"

static NTSTATUS HelperSimple(PDEVICE_OBJECT d, PIRP irp) {
    (void)d;
    irp->IoStatus.Status = STATUS_SUCCESS;
    irp->IoStatus.Information = 0;
    IoCompleteRequest(irp, IO_NO_INCREMENT);
    return STATUS_SUCCESS;
}

static NTSTATUS HelperDispatch(PDEVICE_OBJECT DeviceObject, PIRP Irp) {
    PIO_STACK_LOCATION loc = IoGetCurrentIrpStackLocation(Irp);
    ULONG info = loc->Parameters.DeviceIoControl.IoControlCode;
    NTSTATUS st = STATUS_INVALID_DEVICE_REQUEST;
    ULONG outLen = 0;

    __try {
    switch (info) {
    case IOCTL_VANTA_HELPER_ALLOC: {
        if (loc->Parameters.DeviceIoControl.InputBufferLength < sizeof(VANTA_HELPER_ALLOC_IN)) break;
        if (loc->Parameters.DeviceIoControl.OutputBufferLength < sizeof(VANTA_HELPER_ALLOC_OUT)) break;
        PVANTA_HELPER_ALLOC_IN in = (PVANTA_HELPER_ALLOC_IN)Irp->AssociatedIrp.SystemBuffer;
        PVANTA_HELPER_ALLOC_OUT out = (PVANTA_HELPER_ALLOC_OUT)Irp->AssociatedIrp.SystemBuffer;
        void* p = ExAllocatePoolWithTag(NonPagedPool, (SIZE_T)in->size, 'VANT');
        if (!p) { st = STATUS_INSUFFICIENT_RESOURCES; break; }
        out->va = (unsigned long long)p;
        st = STATUS_SUCCESS;
        outLen = sizeof(VANTA_HELPER_ALLOC_OUT);
        break;
    }
    case IOCTL_VANTA_HELPER_CALL: {
        if (loc->Parameters.DeviceIoControl.InputBufferLength < sizeof(VANTA_HELPER_CALL_IN)) break;
        if (loc->Parameters.DeviceIoControl.OutputBufferLength < sizeof(VANTA_HELPER_CALL_OUT)) break;
        PVANTA_HELPER_CALL_IN in = (PVANTA_HELPER_CALL_IN)Irp->AssociatedIrp.SystemBuffer;
        PVANTA_HELPER_CALL_OUT out = (PVANTA_HELPER_CALL_OUT)Irp->AssociatedIrp.SystemBuffer;
        typedef long (*Fn)(unsigned long long, unsigned long long);
        if (in->fn == 0) {
            out->status = (long)STATUS_INVALID_PARAMETER;
        } else {
            __try {
                out->status = (long)((Fn)in->fn)(in->arg1, in->arg2);
            } __except (EXCEPTION_EXECUTE_HANDLER) {
                out->status = (long)GetExceptionCode();
            }
        }
        st = STATUS_SUCCESS;
        outLen = sizeof(VANTA_HELPER_CALL_OUT);
        break;
    }
    case IOCTL_VANTA_HELPER_BASE: {
        if (loc->Parameters.DeviceIoControl.OutputBufferLength < sizeof(unsigned long long)) break;
        unsigned long long* out = (unsigned long long*)Irp->AssociatedIrp.SystemBuffer;
        *out = 0;
        __try {
            ULONG retLen = 0;
            NTSTATUS s = ZwQuerySystemInformation(11, NULL, 0, &retLen);
            if (s == STATUS_INFO_LENGTH_MISMATCH && retLen > 0) {
                PUCHAR buf = (PUCHAR)ExAllocatePoolWithTag(NonPagedPool, retLen, 'VANT');
                if (buf) {
                    if (ZwQuerySystemInformation(11, buf, retLen, &retLen) == STATUS_SUCCESS) {
                        ULONG count = *(PULONG)buf;
                        PUCHAR p0 = buf + 4;
                        const ULONG STRIDE = 0x128;
                        for (ULONG i = 0; i < count; i++) {
                            PUCHAR e = p0 + i * STRIDE;
                            // name: first printable run >= 6
                            CHAR name[64]; ULONG nl = 0;
                            for (ULONG o = 0; o + 6 < STRIDE && nl < 63; o++) {
                                UCHAR c = e[o];
                                if (c >= 0x20 && c < 0x7F) name[nl++] = (CHAR)c;
                                else break;
                            }
                            name[nl] = 0;
                            // base: kernel-range QWORD
                            unsigned long long base = 0;
                            for (ULONG o = 0; o + 8 <= STRIDE; o += 8) {
                                unsigned long long v = *(unsigned long long*)(e + o);
                                if (v >= 0xFFFF000000000000ULL) { base = v; break; }
                            }
                            if (nl && base) {
                                // case-insensitive contains "ntoskrnl"
                                UCHAR low[64]; for (ULONG k = 0; k < nl; k++) low[k] = (UCHAR)tolower((int)name[k]);
                                low[nl] = 0;
                                if (strstr((CHAR*)low, "ntoskrnl")) { *out = base; break; }
                            }
                        }
                    }
                    ExFreePoolWithTag(buf, 'VANT');
                }
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            *out = 0;
        }
        st = STATUS_SUCCESS;
        outLen = sizeof(unsigned long long);
        break;
    }
    default:
        break;
    }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        st = STATUS_ACCESS_VIOLATION;
        outLen = 0;
    }

    Irp->IoStatus.Status = st;
    Irp->IoStatus.Information = outLen;
    IoCompleteRequest(Irp, IO_NO_INCREMENT);
    return st;
}

static void HelperUnload(PDRIVER_OBJECT DriverObject) {
    UNICODE_STRING link = RTL_CONSTANT_STRING(HELPER_LINK_NAME);
    IoDeleteSymbolicLink(&link);
    if (DriverObject->DeviceObject) IoDeleteDevice(DriverObject->DeviceObject);
}

NTSTATUS DriverEntry(PDRIVER_OBJECT DriverObject, PUNICODE_STRING RegistryPath) {
    NTSTATUS st;
    UNICODE_STRING name = RTL_CONSTANT_STRING(HELPER_DEVICE_NAME);
    UNICODE_STRING link = RTL_CONSTANT_STRING(HELPER_LINK_NAME);
    PDEVICE_OBJECT dev = NULL;

    (void)RegistryPath;
    st = IoCreateDevice(DriverObject, 0, &name, FILE_DEVICE_UNKNOWN, 0, FALSE, &dev);
    if (!NT_SUCCESS(st)) return st;
    dev->Flags |= DO_BUFFERED_IO;

    st = IoCreateSymbolicLink(&link, &name);
    if (!NT_SUCCESS(st)) { IoDeleteDevice(dev); return st; }

    DriverObject->MajorFunction[IRP_MJ_CREATE] = HelperSimple;
    DriverObject->MajorFunction[IRP_MJ_CLOSE] = HelperSimple;
    DriverObject->MajorFunction[IRP_MJ_DEVICE_CONTROL] = HelperDispatch;
    DriverObject->DriverUnload = HelperUnload;
    return STATUS_SUCCESS;
}