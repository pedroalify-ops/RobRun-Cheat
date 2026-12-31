




#include <ntifs.h>

NTSYSAPI NTSTATUS PsLookupProcessByProcessId(HANDLE ProcessId, PEPROCESS *Process);
NTSYSAPI PVOID PsGetProcessPeb(PEPROCESS Process);
NTSYSAPI NTSTATUS MmCopyVirtualMemory(PEPROCESS SourceProcess, PVOID SourceAddress,
    PEPROCESS TargetProcess, PVOID TargetAddress, SIZE_T BufferSize,
    KPROCESSOR_MODE PreviousMode, PSIZE_T ReturnSize);

 
#define RR_IOCTL_READ    0x00220000u
#define RR_IOCTL_WRITE   0x00220004u
#define RR_IOCTL_GET_PEB 0x00220008u
#define RR_IOCTL_HIDE    0x0022000Cu

#define RR_MAX_XFER 0x100000u
#define RR_NAME_MAX 96

typedef struct _RR_REQ {
    ULONG  pid;
    ULONG  size;
    UINT64 addr;
} RR_REQ;




WCHAR g_rr_dev_name[RR_NAME_MAX] = L"\\Device\\RRDEVPLACEHOLDER";
WCHAR g_rr_sym_name[RR_NAME_MAX] = L"\\GLOBAL??\\RRDEVSYMPLACEHOLDER";

static PDEVICE_OBJECT g_rr_device = NULL;
static ULONG g_rr_hidden = 0;

static NTSTATUS rr_finish(PIRP irp, NTSTATUS status, ULONG_PTR info) {
    irp->IoStatus.Status = status;
    irp->IoStatus.Information = info;
    IofCompleteRequest(irp, IO_NO_INCREMENT);
    return status;
}

static VOID rr_hide_names(VOID) {
    UNICODE_STRING sym;
    if (g_rr_hidden) return;
    g_rr_hidden = 1;
    RtlInitUnicodeString(&sym, g_rr_sym_name);
    IoDeleteSymbolicLink(&sym);
    if (g_rr_device) {
        PDEVICE_OBJECT dev = g_rr_device;
        g_rr_device = NULL;
        
        
        
        IoDeleteDevice(dev);
    }
}

static NTSTATUS rr_dispatch(PDEVICE_OBJECT dev, PIRP irp) {
    PIO_STACK_LOCATION sl = IoGetCurrentIrpStackLocation(irp);
    NTSTATUS status = STATUS_INVALID_DEVICE_REQUEST;
    ULONG_PTR info = 0;

    UNREFERENCED_PARAMETER(dev);

    if (sl->MajorFunction == IRP_MJ_CREATE || sl->MajorFunction == IRP_MJ_CLOSE) {
        return rr_finish(irp, STATUS_SUCCESS, 0);
    }
    if (sl->MajorFunction != IRP_MJ_DEVICE_CONTROL) {
        return rr_finish(irp, status, 0);
    }

    {
        ULONG code = sl->Parameters.DeviceIoControl.IoControlCode;
        ULONG in_len = sl->Parameters.DeviceIoControl.InputBufferLength;
        ULONG out_len = sl->Parameters.DeviceIoControl.OutputBufferLength;
        PVOID buf = irp->AssociatedIrp.SystemBuffer;

        if (code == RR_IOCTL_HIDE) {
            rr_hide_names();
            status = STATUS_SUCCESS;
        } else if (code == RR_IOCTL_READ) {
            if (buf && in_len >= sizeof(RR_REQ) && out_len) {
                RR_REQ req;
                req.pid = ((RR_REQ*)buf)->pid;
                req.size = ((RR_REQ*)buf)->size;
                req.addr = ((RR_REQ*)buf)->addr;
                if (req.pid && req.size && req.size <= out_len && req.size <= RR_MAX_XFER) {
                    PEPROCESS proc = NULL;
                    status = PsLookupProcessByProcessId((HANDLE)(ULONG_PTR)req.pid, &proc);
                    if (NT_SUCCESS(status)) {
                        SIZE_T got = 0;
                        status = MmCopyVirtualMemory(proc, (PVOID)(ULONG_PTR)req.addr,
                            PsGetCurrentProcess(), buf, (SIZE_T)req.size, KernelMode, &got);
                        ObDereferenceObject(proc);
                        if (NT_SUCCESS(status)) info = (ULONG_PTR)req.size;
                    }
                } else {
                    status = STATUS_INVALID_PARAMETER;
                }
            } else {
                status = STATUS_INVALID_PARAMETER;
            }
        } else if (code == RR_IOCTL_WRITE) {
            if (buf && in_len >= sizeof(RR_REQ)) {
                RR_REQ req;
                req.pid = ((RR_REQ*)buf)->pid;
                req.size = ((RR_REQ*)buf)->size;
                req.addr = ((RR_REQ*)buf)->addr;
                if (req.pid && req.size && req.size <= RR_MAX_XFER && req.size <= in_len - sizeof(RR_REQ)) {
                    PEPROCESS proc = NULL;
                    status = PsLookupProcessByProcessId((HANDLE)(ULONG_PTR)req.pid, &proc);
                    if (NT_SUCCESS(status)) {
                        SIZE_T done = 0;
                        status = MmCopyVirtualMemory(PsGetCurrentProcess(),
                            (PUCHAR)buf + sizeof(RR_REQ), proc, (PVOID)(ULONG_PTR)req.addr,
                            (SIZE_T)req.size, KernelMode, &done);
                        ObDereferenceObject(proc);
                        if (NT_SUCCESS(status)) info = (ULONG_PTR)req.size;
                    }
                } else {
                    status = STATUS_INVALID_PARAMETER;
                }
            } else {
                status = STATUS_INVALID_PARAMETER;
            }
        } else if (code == RR_IOCTL_GET_PEB) {
            if (buf && in_len >= sizeof(ULONG) && out_len >= sizeof(UINT64)) {
                ULONG pid = *(ULONG*)buf;
                if (pid) {
                    PEPROCESS proc = NULL;
                    status = PsLookupProcessByProcessId((HANDLE)(ULONG_PTR)pid, &proc);
                    if (NT_SUCCESS(status)) {
                        PVOID peb = PsGetProcessPeb(proc);
                        if (peb) {
                            *(UINT64*)buf = (UINT64)(ULONG_PTR)peb;
                            info = sizeof(UINT64);
                            status = STATUS_SUCCESS;
                        } else {
                            status = STATUS_NOT_FOUND;
                        }
                        ObDereferenceObject(proc);
                    }
                } else {
                    status = STATUS_INVALID_PARAMETER;
                }
            } else {
                status = STATUS_INVALID_PARAMETER;
            }
        }
    }

    return rr_finish(irp, status, info);
}

static VOID rr_unload(PDRIVER_OBJECT drv) {
    UNICODE_STRING sym;
    RtlInitUnicodeString(&sym, g_rr_sym_name);
    IoDeleteSymbolicLink(&sym);
    if (g_rr_device) {
        IoDeleteDevice(g_rr_device);
        g_rr_device = NULL;
    }
    drv->DeviceObject = NULL;
}

NTSTATUS DriverEntry(PDRIVER_OBJECT drv, PUNICODE_STRING reg) {
    UNICODE_STRING dev_name;
    UNICODE_STRING sym_name;
    PDEVICE_OBJECT dev = NULL;
    NTSTATUS status;
    ULONG i;

    UNREFERENCED_PARAMETER(reg);

    RtlInitUnicodeString(&dev_name, g_rr_dev_name);
    RtlInitUnicodeString(&sym_name, g_rr_sym_name);

    status = IoCreateDevice(drv, 0, &dev_name, FILE_DEVICE_UNKNOWN,
        FILE_DEVICE_SECURE_OPEN, FALSE, &dev);
    if (!NT_SUCCESS(status)) return status;

    status = IoCreateSymbolicLink(&sym_name, &dev_name);
    if (!NT_SUCCESS(status)) {
        IoDeleteDevice(dev);
        return status;
    }

    dev->Flags |= DO_BUFFERED_IO;
    dev->Flags &= ~DO_DEVICE_INITIALIZING;
    g_rr_device = dev;

    for (i = 0; i <= IRP_MJ_MAXIMUM_FUNCTION; ++i) {
        drv->MajorFunction[i] = rr_dispatch;
    }
    drv->DriverUnload = rr_unload;
    return STATUS_SUCCESS;
}
