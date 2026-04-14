#include<stdio.h>
#include<iostream>

#include"DriverManage.h"
#include"FilterCommClient.h"

int main(int argc,char* argv[]) {

	BOOL blResult = FALSE;

    blResult=InstallDriver("MyMiniFilter", "MinifilterDrv.sys");
	if (!blResult) {
        printf("Failed to install driver.\n");
        return 1;
	}

	blResult = RegisterDriverInstances("MyMiniFilter", "370050");
    if (!blResult) {
        printf("Failed to register driver instances.\n");
        return 1;
	}

    blResult = StartDriver("MyMiniFilter");
    if (!blResult) {
        printf("Failed to start driver.\n");
        return 1;
	}

	FilterCommClient fltClient(L"\\MiniFltPort");
	if (!fltClient.IsConnected()) {
		printf("Failed to initialize communication. Please ensure the driver is loaded.\n");
		return 1;
	}

    int choice;
    ULONG result;
    wchar_t requestMsg[256] = { 0 };
	wchar_t replyMsg[256] = { 0 };   

    do {
        printf("\n=== Menu ===\n");
        printf("1. CMD_GET_INFO\n");
        printf("2. CMD_SET_OPTION (param1=10, param2=20)\n");
        printf("3. CMD_PING\n");
        printf("4. Test kernel send (wait for kernel events)\n");
        printf("0. Exit\n");
        printf("Enter your choice: ");
        scanf_s("%d", &choice);

        switch (choice) {
        case 1:
            if (fltClient.SendCommand(CMD_GET_INFO, &result,nullptr, replyMsg)) {
                printf("Result: %lu\n", result);
                printf("Message: %ws\n", replyMsg);
            }
            break;
        case 2:
            wcscpy_s(requestMsg, 256, L"notepad.exe");
            if (fltClient.SendCommand(CMD_SET_OPTION, &result, requestMsg, replyMsg)) {
                printf("Result: %lu\n", result);
                printf("Message: %ws\n", replyMsg);
            }
            break;
        case 0:
            printf("Exiting...\n");
            break;
        default:
            printf("Invalid choice\n");
            break;
        }
    } while (choice != 0);


	//Í£Ö¹Çý¶¯
    blResult=StopDriver("MyMiniFilter");
    if (!blResult) {
        printf("Failed to stop driver.\n");
        return 1;
    }

	//Ð¶ÔØÇý¶¯
    blResult = DeleteDriver("MyMiniFilter");
    if (!blResult) {
        printf("Failed to delete driver.\n");
        return 1;
	}

	return 0;
}

