/* VANTA kernel driver skeleton (Phase 2).
 *
 * Read-only memory reader for an external cheat.
 * Design constraints (PLAN.md section 4):
 *   - read-only: no writes to any process, no hooks, no kernel threads
 *   - manual-map friendly: DriverEntry is the image entry point
 *   - unique device/link names, no generic strings
 *
 * STATUS: written, UNCOMPILED. WDK required to build (see ledger).
 * IOCTL contract mirrors recon reader's DriverReader stub.
 */

/* Raw cl /kernel build aliases: the WDK msbuild system normally defines
 * these; a plain cl invocation does not. Kept in source so they survive
 * the CLI /D reserved-name handling. */
#if defined(_M_X64)
#ifndef _AMD64_
#define _AMD64_
#endif
#ifndef _KERNEL_MODE
#define _KERNEL_MODE
#endif
#endif

#include <ntifs.h> /* KAPC_STATE for KeStackAttachProcess; sets _NTIFS_INCLUDED_ so wdm.h typedefs stay consistent */
#include <ntddk.h>
#include "vanta_ioctl.h"

#define VANTA_DEVICE_NAME L"\\Device\\VantaMem"
#define VANTA_LINK_NAME   L"\\??\\VantaMem"

/* Simple success handler for CREATE/CLOSE. */
static NTSTATUS VantaSimple(PDEVICE_OBJECT DeviceObject, PIRP Irp)
{
    UNREFERENCED_PARAMETER(DeviceObject);
    Irp->IoStatus.Status = STATUS_SUCCESS;
    Irp->IoStatus.Information = 0;
    IoCompleteRequest(Irp, IO_NO_INCREMENT);
    return STATUS_SUCCESS;
}

/*
 * IOCTL_VANTA_READ:
 *   input  : VANTA_READ_IO.in  { pid, addr, size }
 *   output : VANTA_READ_IO.data[ size ]  (bytes copied from target)
 * Reads target memory into our buffer. Target memory is never written.
 */
static NTSTATUS VantaReadOne(PVANTA_READ_IO io, ULONG outCap)
{
    PEPROCESS proc = NULL;
    NTSTATUS st;
    KAPC_STATE apc;

    if (io->in.size == 0 || io->in.size > VANTA_MAX_READ)
        return STATUS_INVALID_PARAMETER;
    if (outCap < (ULONG)(FIELD_OFFSET(VANTA_READ_IO, data) + io->in.size))
        return STATUS_BUFFER_TOO_SMALL;

    st = PsLookupProcessByProcessId((HANDLE)(ULONG_PTR)io->in.pid, &proc);
    if (!NT_SUCCESS(st))
        return st;

    KeStackAttachProcess(proc, &apc);
    __try {
        RtlCopyMemory(io->data, (PVOID)io->in.addr, io->in.size);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        KeUnstackDetachProcess(&apc);
        ObDereferenceObject(proc);
        return GetExceptionCode();
    }
    KeUnstackDetachProcess(&apc);
    ObDereferenceObject(proc);

    return STATUS_SUCCESS;
}

static NTSTATUS VantaDispatch(PDEVICE_OBJECT DeviceObject, PIRP Irp)
{
    PIO_STACK_LOCATION loc = IoGetCurrentIrpStackLocation(Irp);
    ULONG info = loc->Parameters.DeviceIoControl.IoControlCode;
    NTSTATUS st = STATUS_INVALID_DEVICE_REQUEST;
    ULONG outLen = 0;

    switch (info) {
    case IOCTL_VANTA_READ: {
        if (loc->Parameters.DeviceIoControl.InputBufferLength < sizeof(VANTA_READ_IO))
            break;
        PVANTA_READ_IO io = (PVANTA_READ_IO)Irp->AssociatedIrp.SystemBuffer;
        st = VantaReadOne(io, loc->Parameters.DeviceIoControl.OutputBufferLength);
        if (NT_SUCCESS(st))
            outLen = (ULONG)(FIELD_OFFSET(VANTA_READ_IO, data) + io->in.size);
        break;
    }
    case IOCTL_VANTA_INFO: {
        static const VANTA_INFO_OUT out = { 'V', 'A', 'N', 'T', 1, 0 };
        if (loc->Parameters.DeviceIoControl.OutputBufferLength < sizeof(VANTA_INFO_OUT))
            break;
        RtlCopyMemory(Irp->AssociatedIrp.SystemBuffer, &out, sizeof(out));
        st = STATUS_SUCCESS;
        outLen = sizeof(out);
        break;
    }
    case IOCTL_VANTA_BASE: {
        /* Main module base via PEB walk. Offsets: PEB.Ldr=0x18,
         * Ldr.InMemoryOrderModuleList=0x18, entry.DllBase=0x30.
         * VERIFY live against psapi on an unprotected process (notepad). */
        if (loc->Parameters.DeviceIoControl.InputBufferLength < sizeof(ULONG))
            break;
        ULONG pid = *(PULONG)Irp->AssociatedIrp.SystemBuffer;
        if (loc->Parameters.DeviceIoControl.OutputBufferLength < sizeof(VANTA_BASE_OUT))
            break;
        PEPROCESS proc = NULL;
        st = PsLookupProcessByProcessId((HANDLE)(ULONG_PTR)pid, &proc);
        if (!NT_SUCCESS(st)) break;
        KAPC_STATE apc;
        KeStackAttachProcess(proc, &apc);
        __try {
            PPEB peb = PsGetProcessPeb(proc);
            if (!peb) {
                st = STATUS_OBJECT_NAME_NOT_FOUND;
            } else {
                unsigned long long ldr = *(unsigned long long*)((unsigned char*)peb + 0x18);
                unsigned long long flink = *(unsigned long long*)(ldr + 0x18);
                unsigned long long dllBase = *(unsigned long long*)(flink + 0x30);
                unsigned long sizeOfImage = *(unsigned long*)(flink + 0x40);
                VANTA_BASE_OUT* out = (VANTA_BASE_OUT*)Irp->AssociatedIrp.SystemBuffer;
                out->base = dllBase;
                out->size = sizeOfImage;
                out->reserved = 0;
                st = STATUS_SUCCESS;
                outLen = sizeof(VANTA_BASE_OUT);
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            st = GetExceptionCode();
        }
        KeUnstackDetachProcess(&apc);
        ObDereferenceObject(proc);
        break;
    }
    default:
        break;
    }

    Irp->IoStatus.Status = st;
    Irp->IoStatus.Information = outLen;
    IoCompleteRequest(Irp, IO_NO_INCREMENT);
    return st;
}

static void VantaUnload(PDRIVER_OBJECT DriverObject)
{
    UNICODE_STRING link = RTL_CONSTANT_STRING(VANTA_LINK_NAME);
    UNICODE_STRING name = RTL_CONSTANT_STRING(VANTA_DEVICE_NAME);

    PDEVICE_OBJECT dev = DriverObject->DeviceObject;
    IoDeleteSymbolicLink(&link);
    if (dev)
        IoDeleteDevice(dev);
    UNREFERENCED_PARAMETER(name);
}

NTSTATUS DriverEntry(
    _In_ PDRIVER_OBJECT DriverObject,
    _In_ PUNICODE_STRING RegistryPath
    )
{
    NTSTATUS st;
    UNICODE_STRING name = RTL_CONSTANT_STRING(VANTA_DEVICE_NAME);
    UNICODE_STRING link = RTL_CONSTANT_STRING(VANTA_LINK_NAME);
    PDEVICE_OBJECT dev = NULL;

    UNREFERENCED_PARAMETER(RegistryPath);

    st = IoCreateDevice(DriverObject, 0, &name, FILE_DEVICE_UNKNOWN, 0, FALSE, &dev);
    if (!NT_SUCCESS(st))
        return st;

    dev->Flags |= DO_BUFFERED_IO;

    st = IoCreateSymbolicLink(&link, &name);
    if (!NT_SUCCESS(st)) {
        IoDeleteDevice(dev);
        return st;
    }

    DriverObject->MajorFunction[IRP_MJ_CREATE] = VantaSimple;
    DriverObject->MajorFunction[IRP_MJ_CLOSE]  = VantaSimple;
    DriverObject->MajorFunction[IRP_MJ_DEVICE_CONTROL] = VantaDispatch;
    DriverObject->DriverUnload = VantaUnload;

    return STATUS_SUCCESS;
}