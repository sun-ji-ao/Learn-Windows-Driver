#pragma once
#include<ntddk.h>
#include<fltKernel.h>
#pragma comment(lib,"fltLib.lib")
#pragma comment(lib,"fltmgr.lib")

// 操作注册数组声明（extern）
extern const FLT_OPERATION_REGISTRATION FltCallbacks[];

// 注册结构声明（extern）
extern const FLT_REGISTRATION gFlterRegistration;


typedef enum _FILTER_COMMAND {
	CMD_GET_INFO = 1,
	CMD_SET_OPTION,
	CMD_MAX
}FILTER_COMMAND;

// 内核→用户态的消息结构（主动上报事件）
typedef struct _KERNEL_MESSAGE {
	FILTER_MESSAGE_HEADER Header;   // 标准消息头，必须放在第一位
	ULONG MessageType;              // 消息类型
	ULONG ProcessId;                // 触发事件的进程ID
	WCHAR FileName[260];            // 相关文件名
	WCHAR Message[256];
} KERNEL_MESSAGE, * PKERNEL_MESSAGE;

// 用户态→内核态的请求命令结构
typedef struct _USER_REQUEST {
	FILTER_MESSAGE_HEADER Header;   // 标准消息头，必须放在第一位
	FILTER_COMMAND Command;         // 命令类型
	WCHAR Message[256];
} USER_REQUEST, * PUSER_REQUEST;

// 内核→用户态对请求的回复结构
typedef struct _KERNEL_REPLY {
	FILTER_REPLY_HEADER Header;     // 标准回复头，必须放在第一位
	NTSTATUS Status;                // 执行状态
	ULONG Result;                   // 返回结果
	WCHAR Message[256];             // 附加信息
} KERNEL_REPLY, * PKERNEL_REPLY;

extern PFLT_PORT gServerPort;
extern PFLT_PORT gClientPort;
extern PFLT_FILTER gFilterHandle;
extern PUSER_REQUEST gUserRequest;
#define MINIFILERPORTNAME L"\\MiniFltPort"


NTSTATUS DriverEntry(PDRIVER_OBJECT pDrvObj, PUNICODE_STRING pRegistryPath);
NTSTATUS FltUnload(FLT_FILTER_UNLOAD_FLAGS flags);
NTSTATUS CreateCommunicationPort(PFLT_FILTER filter);
NTSTATUS MiniConnectNotifyCallback(
	__in PFLT_PORT ClientPort,
	__in PVOID ServerPortCookie,
	__in_bcount(SizeOfContext) PVOID ConnectionContext,
	__in ULONG SizeOfContext,
	__deref_out_opt PVOID* ConnectionCookie
);
VOID MiniDisConnectNotifyCallback(
	__in_opt PVOID ConnectionCookie
);
NTSTATUS MiniMessageNotifyCallback(
	__in PVOID ConnectionCookie,
	__in_bcount_opt(InputBufferSize) PVOID InputBuffer,
	__in ULONG InputBufferSize,
	__out_bcount_part_opt(OutputBufferSize, *ReturnOutputBufferLength) PVOID OutputBuffer,
	__in ULONG OutputBufferSize,
	__out PULONG ReturnOutputBufferLength
);

NTSTATUS SendToUserMessage(ULONG MessageType,
	ULONG ProcessId,
	PCWSTR FileName
);

FLT_PREOP_CALLBACK_STATUS FltPreCreate(
	__inout PFLT_CALLBACK_DATA Data,
	__in PCFLT_RELATED_OBJECTS FltObjects,
	__deref_out_opt PVOID* CompletionContext
);
NTSTATUS InstanceSetup(
	__in PCFLT_RELATED_OBJECTS FltObjects,
	__in FLT_INSTANCE_SETUP_FLAGS Flags,
	__in DEVICE_TYPE VolumeDeviceType,
	__in FLT_FILESYSTEM_TYPE VolumeFilesystemType
);