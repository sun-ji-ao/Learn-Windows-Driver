#pragma once
#include <windows.h>
#include <fltUser.h>
#include <atomic>
#include <thread>

#ifndef NT_SUCCESS
#define NT_SUCCESS(Status) (((NTSTATUS)(Status)) >= 0)
#endif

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


// FilterCommClient 类：封装与 Minifilter 驱动通信的全部功能
class FilterCommClient {

public:
	// 构造函数：自动连接端口并启动接收线程
	explicit FilterCommClient(const wchar_t* portName);

	// 析构函数：自动关闭连接，停止接收线程，释放资源
	~FilterCommClient();

	// 禁止拷贝和赋值（因为包含线程和句柄资源）
	FilterCommClient(const FilterCommClient&) = delete;
	FilterCommClient& operator=(const FilterCommClient&) = delete;

	// 发送命令到内核驱动，同步等待回复
	bool SendCommand(
		FILTER_COMMAND cmd,
		ULONG* pResult,
		wchar_t* pRequstMsg,
		wchar_t* pReplyMsg
	);

	// 检查当前是否已连接且接收线程正常运行
	bool IsConnected() const;


private:
	HANDLE m_hPort;	// 通信端口句柄
	//HANDLE m_hThread;  // 接收线程句柄
	HANDLE m_hReceiveEvent; // 接收线程事件句柄	
	std::thread m_thread;   // 替代 HANDLE m_hThread
	std::atomic<bool> m_bRunning;	// 线程运行标志

	// 连接到驱动创建的端口，并启动接收线程
	void Connect(const wchar_t* portName);
	// 断开连接，停止接收线程，释放资源
	void DisConnect();

	//静态线程函数，作为CreateThread的入口点
	//static DWORD WINAPI StaticReceiveThreadProc(LPVOID lpParam);

	//接收线程主体：循环调用FilterGetMessage等待内核主动消息
	void ReceiveThread();

};