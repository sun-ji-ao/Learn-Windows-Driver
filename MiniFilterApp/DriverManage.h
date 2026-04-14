#pragma once
#include<Windows.h>

BOOL InstallDriver(
	const char* szServiceName,
	const char* szDriverPath
);

BOOL RegisterDriverInstances(
	const char* szServiceName,
	const char* szAltitude
);
BOOL StartDriver(const char* szServiceName);
BOOL StopDriver(const char* szServiceName);
BOOL DeleteDriver(const char* szServiceName);

