#include<fltKernel.h>
#include<ntstrsafe.h>
#include"minifilter.h"

PFLT_PORT gServerPort = NULL;
PFLT_PORT gClientPort = NULL;
PFLT_FILTER gFilterHandle = NULL;
PUSER_REQUEST gUserRequest = NULL;

// 定义操作注册数组
const FLT_OPERATION_REGISTRATION FltCallbacks[] = {
	{	IRP_MJ_CREATE,
		0,
		FltPreCreate,
		NULL},
	{	IRP_MJ_OPERATION_END	}// 数组结束标记
};
//微过滤注册信息表
const FLT_REGISTRATION gFlterRegistration = {
	sizeof(FLT_REGISTRATION),
	FLT_REGISTRATION_VERSION,
	0,
	NULL,
	FltCallbacks,
	FltUnload,	//  MiniFilterUnload(卸载例程)

	InstanceSetup,		//  InstanceSetup(实例创建回调)
	NULL,       //  InstanceQueryTeardown(实例销毁查询回调)
	NULL,       //  InstanceTeardownStart(实例销毁开始回调，实例解除绑定时触发)
	NULL,       //  InstanceTeardownComplete(实例销毁完成回调，实例解绑完成时触发)

	NULL,       //  GenerateFileName(生成文件名回调)
	NULL,       //  GenerateDestinationFileName(格式化名字组件回调)
	NULL        //  NormalizeNameComponent(格式化上下文清理回调)
};

// DriverEntry: 驱动入口点
NTSTATUS DriverEntry(PDRIVER_OBJECT DriverObject, PUNICODE_STRING RegistryPath) {

	NTSTATUS status = STATUS_SUCCESS;
	UNREFERENCED_PARAMETER(RegistryPath);

	//1.注册过滤器
	status = FltRegisterFilter(DriverObject, &gFlterRegistration, &gFilterHandle);
	if (!NT_SUCCESS(status)) {
		DbgPrint("FltRegisterFilter failed: 0x%x\n", status);
		return status;
	}
	DbgPrint("FltRegisterFilter success!\n");

	//2.启动过滤器
	status = FltStartFiltering(gFilterHandle);
	if (!NT_SUCCESS(status)) {
		FltUnregisterFilter(gFilterHandle);
		DbgPrint("FltStartFiltering failed: 0x%x\n", status);
		return status;
	}
	DbgPrint("Filter registered and started successfully.\n");

	//3.创建通信端口
	status = CreateCommunicationPort(gFilterHandle);
	if (!NT_SUCCESS(status)) {
		FltUnregisterFilter(gFilterHandle);
		DbgPrint("FltStartFiltering failed: 0x%x\n", status);
		return status;
	}
	DbgPrint("CreateCommunicationPort success!\n");

	return status;
}

// 卸载回调
NTSTATUS FltUnload(FLT_FILTER_UNLOAD_FLAGS flags) {

	UNREFERENCED_PARAMETER(flags);

	PAGED_CODE();
	if (gServerPort) {
		FltCloseCommunicationPort(gServerPort);
		gServerPort = NULL;
	}

	if (gFilterHandle) {
		FltUnregisterFilter(gFilterHandle);
		gFilterHandle = NULL;
	}
	if (gUserRequest) {
		ExFreePoolWithTag(gUserRequest, 'reqM');
		gUserRequest = NULL;
	}

	DbgPrint("Driver unloaded\n");

	return STATUS_SUCCESS;
}


//创建通信端口
NTSTATUS CreateCommunicationPort(PFLT_FILTER filter) {

	OBJECT_ATTRIBUTES oa;
	PSECURITY_DESCRIPTOR sd;
	UNICODE_STRING portName;
	NTSTATUS status = STATUS_SUCCESS;

	//1.构建默认安全描述符（允许所有用户连接）
	status = FltBuildDefaultSecurityDescriptor(&sd, FLT_PORT_ALL_ACCESS);
	if (!NT_SUCCESS(status)) {
		DbgPrint("CommFilter: FltBuildDefaultSecurityDescriptor failed 0x%x\n", status);
		return status;
	}

	//2.初始化端口名称
	RtlInitUnicodeString(&portName, MINIFILERPORTNAME);

	//3.初始化对象属性
	InitializeObjectAttributes(&oa,
		&portName,
		OBJ_KERNEL_HANDLE | OBJ_CASE_INSENSITIVE|OBJ_FORCE_ACCESS_CHECK,
		NULL,
		sd);
	
	//4.创建通信端口
	status = FltCreateCommunicationPort(filter,
		&gServerPort,
		&oa,
		NULL,
		MiniConnectNotifyCallback,
		MiniDisConnectNotifyCallback,
		MiniMessageNotifyCallback,
		1);
	if (!NT_SUCCESS(status)) {
		DbgPrint("FltCreateCommunicationPort failed 0x%x\n", status);
	}
	DbgPrint("FltCreateCommunicationPort success!\n");

	// 5. 释放安全描述符
	FltFreeSecurityDescriptor(sd);

	return status;
}

// 连接通知回调：用户态应用连接时调用
NTSTATUS MiniConnectNotifyCallback(__in PFLT_PORT ClientPort,
	__in PVOID ServerPortCookie,
	__in_bcount(SizeOfContext) PVOID ConnectionContext,
	__in ULONG SizeOfContext,
	__deref_out_opt PVOID* ConnectionCookie
) {

	PAGED_CODE();
	UNREFERENCED_PARAMETER(ServerPortCookie);
	UNREFERENCED_PARAMETER(ConnectionContext);
	UNREFERENCED_PARAMETER(SizeOfContext);
	UNREFERENCED_PARAMETER(ConnectionCookie);

	// 保存客户端端口句柄，用于后续发送消息给用户态
	gClientPort = ClientPort;
	*ConnectionCookie = NULL;
	DbgPrint("ConnectNotifyCallback called (User mode connected)\n");
	//ULONG PID=(ULONG)(HandleToULong(PsGetCurrentProcessId()));
	//SendToUserMessage(0x2, PID, L"Kernel sends test message!");

	return STATUS_SUCCESS;
}

//断开连接通知回调：用户态应用断开时调用
VOID MiniDisConnectNotifyCallback(
	__in_opt PVOID ConnectionCookie
) {
	PAGED_CODE();
	UNREFERENCED_PARAMETER(ConnectionCookie);
	DbgPrint("MiniDisConnectNotifyCallback called (User mode connected)\n");
	if (gClientPort) {
		FltCloseClientPort(gFilterHandle, &gClientPort);
		gClientPort = NULL;
	}
}

// 消息通知回调：用户态通过 FilterSendMessage 发送消息时调用
NTSTATUS MiniMessageNotifyCallback(__in PVOID ConnectionCookie,
	__in_bcount_opt(InputBufferSize) PVOID InputBuffer,
	__in ULONG InputBufferSize,
	__out_bcount_part_opt(OutputBufferSize, *ReturnOutputBufferLength) PVOID OutputBuffer,
	__in ULONG OutputBufferSize,
	__out PULONG ReturnOutputBufferLength
	) {

	PAGED_CODE();
	UNREFERENCED_PARAMETER(ConnectionCookie);

	PKERNEL_REPLY reply = NULL;
	PUSER_REQUEST request = NULL;
	NTSTATUS status = STATUS_SUCCESS;
	DbgPrint("MessageNotifyCallback called, InputBufferSize=%lu\n", InputBufferSize);
	
	// 参数验证
	if (InputBufferSize < sizeof(USER_REQUEST) || !InputBuffer) {
		DbgPrint("Invalid input buffer\n");
		goto Cleanup;
	}
	if (OutputBufferSize < sizeof(KERNEL_REPLY) || !OutputBuffer) {
		DbgPrint("Output buffer too small\n");
		goto Cleanup;
	}

	__try {
		reply = (PKERNEL_REPLY)OutputBuffer;
		request = (PUSER_REQUEST)InputBuffer;
		// 初始化回复
		reply->Header.MessageId = request->Header.MessageId;
		reply->Status = STATUS_SUCCESS;
		reply->Result = 0;
		RtlZeroMemory(reply->Message, sizeof(reply->Message));

		switch (request->Command) {
		case CMD_GET_INFO:
			DbgPrint("Received CMD_GET_INFO\n");
			reply->Result = 1;
			RtlStringCchPrintfW(reply->Message, 256, L"Driver version 1.0.0.0");
			break;
		case CMD_SET_OPTION:
			DbgPrint("Received CMD_SET_OPTION, user message: %ws\n", request->Message);
			reply->Result = 2;
			RtlStringCchPrintfW(reply->Message, 256, L"Option set successfully!");

			gUserRequest = ExAllocatePoolWithTag(POOL_FLAG_PAGED, sizeof(USER_REQUEST), 'reqM');
			if (!gUserRequest) {
				status = STATUS_INSUFFICIENT_RESOURCES;
				DbgPrint("Failed to allocate memory for user request\n");
				reply->Status = STATUS_INSUFFICIENT_RESOURCES;
				RtlStringCchPrintfW(reply->Message, 256, L"Failed to set option");
				break;
			}
			RtlZeroMemory(gUserRequest, sizeof(USER_REQUEST));

			gUserRequest->Command = CMD_SET_OPTION;
			RtlStringCchCopyW(gUserRequest->Message, 256, request->Message);	

			break;
		default:
			DbgPrint("Unknown command %d\n", request->Command);
			reply->Status = STATUS_INVALID_PARAMETER;
			RtlStringCchPrintfW(reply->Message, 256, L"Unknown command");
			break;
		}

		*ReturnOutputBufferLength = sizeof(KERNEL_REPLY);
	}
	__except (EXCEPTION_EXECUTE_HANDLER) {
		DbgPrint("Exception in message callback\n");
		status = STATUS_INVALID_USER_BUFFER;
		goto Cleanup;
	}

	return status;

Cleanup:
	// 出错时，如果输出缓冲区足够，填充错误信息
	if (OutputBuffer && OutputBufferSize >= sizeof(KERNEL_REPLY)) {
		reply = (PKERNEL_REPLY)OutputBuffer;
		reply->Status = status;
		reply->Result = 0;
		RtlZeroMemory(reply->Message, sizeof(reply->Message));
		RtlStringCchPrintfW(reply->Message, 256, L"Internal error");
		*ReturnOutputBufferLength = sizeof(KERNEL_REPLY);
	}
	else {
		*ReturnOutputBufferLength = 0;
	}

	return status;
}

//向用户态发送消息
NTSTATUS SendToUserMessage(ULONG MessageType,
	ULONG ProcessId,
	PCWSTR FileName
) {

	KERNEL_MESSAGE kernelMsg;
	NTSTATUS status = STATUS_SUCCESS;

	if (!gClientPort) {
		DbgPrint("CommFilter: No client connected\n");
		return STATUS_PORT_DISCONNECTED;
	}

	RtlZeroMemory(&kernelMsg, sizeof(kernelMsg));
	kernelMsg.Header.MessageId = 0;          // 主动上报不需要 MessageId
	kernelMsg.MessageType = MessageType;
	kernelMsg.ProcessId = ProcessId;

	if (FileName) {
		RtlStringCchCopyW(kernelMsg.FileName, 260, FileName);;
	}
	else {
		kernelMsg.FileName[0] = L'\0';
	}
	
	status = FltSendMessage(gFilterHandle,
		&gClientPort,
		&kernelMsg,
		sizeof(KERNEL_MESSAGE),
		NULL,
		NULL,
		NULL);
	if (status == STATUS_SUCCESS) {
		DbgPrint("Message sent to user mode successfully\n");
	}
	else {
		DbgPrint("FltSendMessage failed 0x%x\n", status);
	}

	return status;
}


FLT_PREOP_CALLBACK_STATUS FltPreCreate(
	__inout PFLT_CALLBACK_DATA Data,
	__in PCFLT_RELATED_OBJECTS FltObjects,
	__deref_out_opt PVOID *CompletionContext
) {

	UNICODE_STRING targetName;
	NTSTATUS status = STATUS_SUCCESS;
	PFLT_FILE_NAME_INFORMATION pNameInfo = NULL;;

	PAGED_CODE();
	UNREFERENCED_PARAMETER(FltObjects);
	*CompletionContext=NULL;


	//RtlInitUnicodeString(&targetName, L"notepad.exe");

	if (gUserRequest&&gUserRequest->Command== CMD_SET_OPTION
		&& gUserRequest->Message&&*gUserRequest->Message!=L'\0') {
		RtlInitUnicodeString(&targetName, gUserRequest->Message);
		__try {
			status = FltGetFileNameInformation(Data,
				FLT_FILE_NAME_NORMALIZED |
				FLT_FILE_NAME_QUERY_DEFAULT,
				&pNameInfo);
			if (NT_SUCCESS(status)) {
				status = FltParseFileNameInformation(pNameInfo);
				if (NT_SUCCESS(status)) {
					// 比较文件名（FinalComponent 是不含路径的文件名）
					if (RtlCompareUnicodeString(&pNameInfo->FinalComponent, &targetName, TRUE) == 0) {
						DbgPrint("Blocking access to %wZ\n",&targetName);
						Data->IoStatus.Status = STATUS_ACCESS_DENIED;
						Data->IoStatus.Information = 0;
						FltReleaseFileNameInformation(pNameInfo);
						return FLT_PREOP_COMPLETE;   // 完成请求，不再向下传递
					}
				}
				else {
					DbgPrint("FltParseFileNameInformation failed: 0x%x\n", status);
				}
				//release resource
				FltReleaseFileNameInformation(pNameInfo);
			}
			else {
				DbgPrint("FltGetFileNameInformation failed: 0x%x\n", status);
				return FLT_PREOP_SUCCESS_NO_CALLBACK;
			}
		}
		__except (EXCEPTION_EXECUTE_HANDLER) {
			DbgPrint("NPPreCreate EXCEPTION_EXECUTE_HANDLER\n");
		}
	}

	//预处理完成，需要执行后操作回调，I/O继续向下传递
	return FLT_PREOP_SUCCESS_NO_CALLBACK;
}


NTSTATUS InstanceSetup(
	__in PCFLT_RELATED_OBJECTS FltObjects,
	__in FLT_INSTANCE_SETUP_FLAGS Flags,
	__in DEVICE_TYPE VolumeDeviceType,
	__in FLT_FILESYSTEM_TYPE VolumeFilesystemType
) {
	UNREFERENCED_PARAMETER(FltObjects);
	UNREFERENCED_PARAMETER(Flags);
	UNREFERENCED_PARAMETER(VolumeDeviceType);
	UNREFERENCED_PARAMETER(VolumeFilesystemType);
	PAGED_CODE();

	// 绑定到所有设备类型
	DbgPrint("InstanceSetup: VolumeDeviceType=%d\n", VolumeDeviceType);
	// 绑定到所有文件系统（NTFS、FAT32 等）
	DbgPrint("InstanceSetup: VolumeFilesystemType=%d\n", VolumeFilesystemType);

	return STATUS_SUCCESS;
}