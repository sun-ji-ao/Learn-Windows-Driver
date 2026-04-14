#include"DriverManage.h"
#include<stdio.h>

#define REGISTERSERVICE "SYSTEM\\CurrentControlSet\\Services"

// 辅助函数：等待服务进入指定状态（带超时）
static BOOL WaitForServiceState(
	SC_HANDLE hService,
	DWORD dwDesiredState,
	DWORD dwTimeoutMs
) {
	SERVICE_STATUS ss;
	DWORD dwSleepTime;
	ULONGLONG dwWaitTime;
	ULONGLONG dwStartTick = GetTickCount64();

	while (1) {
		if (!QueryServiceStatus(hService, &ss)) {
			printf("[WaitForServiceState] QueryServiceStatus failed, error: %lu\n", GetLastError());
			return FALSE;
		}

		if (ss.dwCurrentState == dwDesiredState)
			return TRUE;

		// 检查是否超时
		dwWaitTime = GetTickCount64() - dwStartTick;
		if (dwWaitTime > dwTimeoutMs) {
			printf("[WaitForServiceState] Timeout waiting for state %lu\n", dwDesiredState);
			return FALSE;
		}

		// 等待一小段时间再检查，避免空转消耗 CPU
		dwSleepTime = min(ss.dwWaitHint, 1000);
		Sleep(dwSleepTime);
	}
}


//安装驱动
BOOL InstallDriver(
	const char* szServiceName,
	const char* szDriverPath
) {

	DWORD dwResult = 0;
	SC_HANDLE hSCManager = NULL;
	SC_HANDLE hService = NULL;
	char szDriverImagePath[MAX_PATH] = { 0 };	


	if(szServiceName == nullptr || szDriverPath == nullptr) {
		printf("[InstallDriver] Invalid parameters.\n");
		return FALSE;
	}

	//得到完整的驱动路径
	dwResult=GetFullPathNameA(szDriverPath, MAX_PATH, szDriverImagePath, NULL);
	if(dwResult == 0 || dwResult >= MAX_PATH) {
		printf("Failed to get full path or buffer too small.\n");
		return FALSE;
	}
	// 校验文件是否存在
	if (GetFileAttributesA(szDriverImagePath) == INVALID_FILE_ATTRIBUTES)
	{
		printf("Driver file not exist: %s\n", szDriverImagePath);
		return FALSE;
	}

	//打开服务控制管理器	
	hSCManager = OpenSCManagerA(NULL, NULL, SC_MANAGER_ALL_ACCESS);
	if(hSCManager == NULL) {
		dwResult = GetLastError();
		printf("OpenSCManagerA failed, error code: %lu\n", dwResult);
		return FALSE;
	}

	//创建驱动对应的服务
	hService=CreateServiceA(
		hSCManager,
		szServiceName,				// 驱动程序的在注册表中的名字
		szServiceName,				// 注册表驱动程序的DisplayName 值
		SERVICE_ALL_ACCESS,			// 访问权限
		SERVICE_FILE_SYSTEM_DRIVER,	// 服务类型
		SERVICE_DEMAND_START,		// 启动类型
		SERVICE_ERROR_NORMAL,		// 错误控制	
		szDriverImagePath,			// 驱动程序的完整路径
		"FSFilter Activity Monitor",// 驱动程序所属的组
		NULL,						// 驱动程序的TagId
		"FltMgr",					// 驱动程序依赖的服务
		NULL,						// 驱动程序运行的账户
		NULL						// 驱动程序运行账户的密码
	); 
	if(hService==NULL) {
		dwResult = GetLastError();
		if(dwResult == ERROR_SERVICE_EXISTS) {
			printf("The service already exists.\n");
			CloseServiceHandle(hSCManager);
			return TRUE;
		} else {
			printf("Failed to create service, error code: %lu\n", dwResult);
		}
		CloseServiceHandle(hSCManager);
		return FALSE;
	}

	CloseServiceHandle(hService);
	CloseServiceHandle(hSCManager);
	printf("InstallDriver success.\n");

	return TRUE;

}


//注册驱动实例
BOOL RegisterDriverInstances(
	const char* szServiceName,
	const char* szAltitude
) {

	HKEY hKey=NULL;
	LSTATUS status;
	DWORD dwDisposition;
	DWORD dwFlagsValue = 0;     // Flags 值固定为 0
	char szRegisterStr[MAX_PATH] = { 0 };
	char szInstanceName[MAX_PATH] = { 0 };

	if (szServiceName ==nullptr|| szAltitude==nullptr) {
		printf("[RegisterDriverInstances] Invalid parameters.\n");
		return FALSE;
	}

	// ------------------------- 第一部分 -------------------------
	// 创建/打开键：
	// SYSTEM\CurrentControlSet\Services\<DriverName>\Instances

	snprintf(szRegisterStr, MAX_PATH, "%s\\%s\\Instances", REGISTERSERVICE, szServiceName);

	status = RegCreateKeyExA(
		HKEY_LOCAL_MACHINE,			// 根键
		szRegisterStr,				// 子键路径
		0,							// 保留，必须为 0
		NULL,						// 键的类（可为 NULL）
		REG_OPTION_NON_VOLATILE,	// 创建选项（如 REG_OPTION_NON_VOLATILE）
		KEY_ALL_ACCESS,				// 所需访问权限（如 KEY_ALL_ACCESS）
		NULL,						// 安全属性（可为 NULL,表示使用默认安全描述符）
		&hKey,						// 返回打开的键句柄
		(LPDWORD)&dwDisposition		// 返回操作类型：REG_CREATED_NEW_KEY 或 REG_OPENED_EXISTING_KEY
	);
	if (status != ERROR_SUCCESS) {
		printf("[RegisterDriverInstances] RegCreateKeyExA Instances failed, error code: failed: %ld\n", status);
		return FALSE;
	}


	// 设置 DefaultInstance 值：内容为 "<DriverName> Instance"
	snprintf(szInstanceName, MAX_PATH, "%s Instance", szServiceName);
	status = RegSetValueExA(
		hKey,								//已打开的注册表项句柄
		"DefaultInstance",					//要设置的值名称
		0,									//保留参数，必须为 ‌0‌
		REG_SZ,								//数据类型
		(BYTE*)szInstanceName,	//指向要存储的数据的指针
		strlen(szInstanceName)+1		//指向数据的大小（字节数）
	);
	if (status != ERROR_SUCCESS) {
		printf("[RegisterDriverInstances] Set DefaultInstance, error code: failed: %ld\n", status);
		RegCloseKey(hKey);
		return FALSE;
	}
	//RegFlushKey(hKey);// 可选，RegCloseKey 也会刷新
	RegCloseKey(hKey);

	// ------------------------- 第二部分 -------------------------
	// 创建/打开子键：
	// SYSTEM\CurrentControlSet\Services\<DriverName>\Instances\<DriverName> Instance
	snprintf(szRegisterStr, MAX_PATH, "%s\\%s\\Instances\\%s Instance",
		REGISTERSERVICE, szServiceName, szServiceName);

	status = RegCreateKeyExA(
		HKEY_LOCAL_MACHINE,			
		szRegisterStr,			
		0,						
		NULL, 
		REG_OPTION_NON_VOLATILE,
		KEY_ALL_ACCESS,
		NULL,
		&hKey,
		&dwDisposition
		);
	if (status != ERROR_SUCCESS) {
		printf("[RegisterDriverInstances] RegCreateKeyExA InstanceKey, error code: failed: %ld\n", status);
		return FALSE;
	}

	// 设置 Altitude 值
	status = RegSetValueExA(
		hKey,
		"Altitude",
		0,
		REG_SZ,
		(BYTE*)szAltitude,
		strlen(szAltitude)+1
	);
	if (status != ERROR_SUCCESS) {
		printf("[RegisterDriverInstances] Set Altitude failed, error code: failed: %ld\n", status);
		RegCloseKey(hKey);
		return FALSE;
	}
	status = RegSetValueExA(
		hKey,
		"Flags",
		0,
		REG_DWORD,
		(BYTE*)&dwFlagsValue,
		sizeof(DWORD)
	);
	if (status != ERROR_SUCCESS) {
		printf("[RegisterDriverInstances] Set Flags failed, error code: failed: %ld\n", status);
		RegCloseKey(hKey);
		return FALSE;
	}
	RegFlushKey(hKey);
	RegCloseKey(hKey);
	printf("RegisterDriverInstances success.\n");

	return TRUE;
}


//启动驱动
BOOL StartDriver(const char* szServiceName) {

	DWORD dwResult = 0;
	SC_HANDLE hSCManager=NULL;
	SC_HANDLE hService = NULL;

	if (szServiceName == nullptr ) {
		printf("[StartDriver] Invalid parameters.\n");
		return FALSE;
	}

	hSCManager = OpenSCManagerA(
		NULL,
		NULL,
		SC_MANAGER_ALL_ACCESS
	);
	if (hSCManager == NULL) {
		dwResult = GetLastError();
		printf("[StartDriver] OpenSCManager failed, error code: %lu\n", dwResult);
		return FALSE;
	}

	hService = OpenServiceA(
		hSCManager,
		szServiceName,
		SERVICE_ALL_ACCESS
	);
	if (hService == NULL)
	{
		dwResult = GetLastError();
		printf("[StartDriver] Failed to open service, error code: %lu\n", dwResult);
		CloseServiceHandle(hSCManager);
		return FALSE;
	}

	if (!StartServiceA(hService, 0, NULL)) {
		
		CloseServiceHandle(hSCManager);
		CloseServiceHandle(hService);
		dwResult = GetLastError();
		if (dwResult== ERROR_SERVICE_ALREADY_RUNNING) {
			printf("[StartDriver] The service has been started!\n");
			return TRUE;
		}
		printf("[StartDriver] Failed to start service, error code: %lu\n", dwResult);
		return FALSE;
	}

	// 等待服务完全启动（超时 30 秒）
	if (!WaitForServiceState(hService, SERVICE_RUNNING, 30000)) {
		printf("[StartDriver] Service did not start in time.\n");
		CloseServiceHandle(hService);
		CloseServiceHandle(hSCManager);
		return FALSE;
	}

	CloseServiceHandle(hSCManager);
	CloseServiceHandle(hService);
	printf("StartDriver success.\n");

	return TRUE;
}


//关闭驱动
BOOL StopDriver(const char* szServiceName) {

	DWORD dwResult = 0;
	SC_HANDLE hSCManager = NULL;
	SC_HANDLE hService = NULL;
	SERVICE_STATUS serviceStatus;

	if (szServiceName == nullptr) {
		printf("[StopDriver] Invalid parameters.\n");
		return FALSE;
	}

	hSCManager = OpenSCManagerA(
		NULL,
		NULL,
		SC_MANAGER_ALL_ACCESS
	);
	if (hSCManager == NULL) {
		dwResult = GetLastError();
		printf("[StopDriver] Failed to open service control manager, error code: %lu\n", dwResult);
		return FALSE;
	}

	hService = OpenServiceA(
		hSCManager,
		szServiceName,
		SERVICE_ALL_ACCESS
	);
	if (hService == NULL)
	{
		dwResult = GetLastError();
		printf("[StopDriver] Failed to open service, error code: %lu\n", dwResult);
		CloseServiceHandle(hSCManager);
		return FALSE;
	}

	// 先查询当前状态
	if (!QueryServiceStatus(hService, &serviceStatus)) {
		dwResult = GetLastError();
		printf("[StopDriver] QueryServiceStatus failed, error: %lu\n", dwResult);
		CloseServiceHandle(hService);
		CloseServiceHandle(hSCManager);
		return FALSE;
	}
	// 若已停止，直接返回成功
	if (serviceStatus.dwCurrentState == SERVICE_STOPPED) {
		printf("[StopDriver] Service already stopped.\n");
		CloseServiceHandle(hService);
		CloseServiceHandle(hSCManager);
		return TRUE;
	}

	if (!ControlService(hService, SERVICE_CONTROL_STOP, &serviceStatus) )
	{
		dwResult = GetLastError();
		// 如果错误是因为服务未激活（即已经停止），则视作成功
		if (dwResult == ERROR_SERVICE_NOT_ACTIVE) {
			printf("[StopDriver] Service not active (already stopped).\n");
			CloseServiceHandle(hService);
			CloseServiceHandle(hSCManager);
			return TRUE;
		}
		printf("[StopDriver] Failed to control service, error code: %lu\n", dwResult);
		CloseServiceHandle(hSCManager);
		CloseServiceHandle(hService);
		return FALSE;
	}

	// 等待服务完全停止（超时 30 秒）
	if (!WaitForServiceState(hService, SERVICE_STOPPED, 30000)) {
		printf("[StopDriver] Service did not stop in time.\n");
		CloseServiceHandle(hService);
		CloseServiceHandle(hSCManager);
		return FALSE;
	}

	CloseServiceHandle(hSCManager);
	CloseServiceHandle(hService);
	printf("[StopDriver] Service stopped successfully.\n");

	return TRUE;
}


//删除驱动
BOOL DeleteDriver(const char* szServiceName) {

	DWORD dwResult = 0;
	SC_HANDLE hSCManager = NULL;
	SC_HANDLE hService = NULL;
	SERVICE_STATUS serviceStatus;

	if (szServiceName == NULL) {
		printf("[DeleteDriver] Invalid parameter.\n");
		return FALSE;
	}

	// 打开服务控制管理器（需要创建/删除权限）
	hSCManager = OpenSCManagerA(
		NULL,
		NULL,
		SC_MANAGER_ALL_ACCESS
	);
	if (hSCManager == NULL) {
		dwResult = GetLastError();
		printf("[DeleteDriver] Failed to open service control manager, error code: %lu\n", dwResult);
		return FALSE;
	}

	hService = OpenServiceA(
		hSCManager,
		szServiceName,
		SERVICE_ALL_ACCESS
	);
	if (hService == NULL)
	{
		dwResult = GetLastError();
		printf("[DeleteDriver] Failed to open service, error code: %lu\n", dwResult);
		CloseServiceHandle(hSCManager);
		return FALSE;
	}

	// 查询当前状态
	if (!QueryServiceStatus(hService, &serviceStatus)) {
		dwResult = GetLastError();
		printf("[DeleteDriver] QueryServiceStatus failed, error: %lu\n", dwResult);
		CloseServiceHandle(hService);
		CloseServiceHandle(hSCManager);
		return FALSE;
	}

	// 如果服务未停止，先尝试停止它
	if (serviceStatus.dwCurrentState != SERVICE_STOPPED) {
		// 发送停止命令
		if (!ControlService(hService, SERVICE_CONTROL_STOP, &serviceStatus)) {
			dwResult = GetLastError();
			if (dwResult != ERROR_SERVICE_NOT_ACTIVE) {
				printf("[DeleteDriver] ControlService failed, error: %lu\n", dwResult);
				CloseServiceHandle(hService);
				CloseServiceHandle(hSCManager);
				return FALSE;
			}
		}

		// 等待服务完全停止（超时 30 秒）
		if (!WaitForServiceState(hService, SERVICE_STOPPED, 30000)) {
			printf("[DeleteDriver] Service did not stop in time, cannot delete.\n");
			CloseServiceHandle(hService);
			CloseServiceHandle(hSCManager);
			return FALSE;
		}
	}

	if (!DeleteService(hService)) {		//递归删除该服务对应的整个注册表项
		dwResult = GetLastError();
		printf("[DeleteDriver] Failed to delete service, error code: %lu\n", dwResult);
		CloseServiceHandle(hSCManager);
		CloseServiceHandle(hService);
		return FALSE;
	}

	CloseServiceHandle(hSCManager);
	CloseServiceHandle(hService);
	printf("[DeleteDriver] Service deleted successfully.\n");

	return TRUE;
}
