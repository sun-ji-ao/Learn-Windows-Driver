#include"FilterCommClient.h"
#include<stdio.h>
#include<system_error>  
#pragma comment(lib,"fltLib.lib")

FilterCommClient::FilterCommClient(const wchar_t* portName)
	:m_hPort(INVALID_HANDLE_VALUE)
	, m_bRunning(false) // m_thread 无需显式初始化
{
	Connect(portName);
}

FilterCommClient::~FilterCommClient() {
	DisConnect();
}

void FilterCommClient::Connect(const wchar_t* portName) {

	// 1. 连接到内核通信端口
	HRESULT hr = FilterConnectCommunicationPort(portName,
		0,
		nullptr,
		0,
		nullptr,
		&m_hPort
	);
	if (hr != S_OK) {
		printf("Failed to connect to port %ws,hr=0x%08lx\n",portName,hr);
		return;
	}
	printf("Successfully connected to port '%ws'\n", portName);

	// 2. 启动接收线程
	m_bRunning = true;
	//try {
	//	// 启动线程：注意 &FilterCommClient::ReceiveThread 是成员函数指针，需要传递 this
	//	m_thread = std::thread(&FilterCommClient::ReceiveThread, this);
	//}
	//catch (const std::system_error& e) {
	//	printf("Failed to create receive thread: %s\n", e.what());
	//	CloseHandle(m_hPort);
	//	m_hPort = INVALID_HANDLE_VALUE;
	//	m_bRunning = false;
	//	return;
	//}
	return;
}

void FilterCommClient::DisConnect() {
	// 1. 通知接收线程退出
	m_bRunning = false;

	// 2. 关闭端口句柄，使阻塞的 FilterGetMessage 立即返回错误
	if (m_hPort!=INVALID_HANDLE_VALUE) {
		CloseHandle(m_hPort);
		m_hPort = INVALID_HANDLE_VALUE;
	}

	// 3. 等待接收线程结束
	if (m_thread.joinable()) {
		m_thread.join();
	}
	//if (m_hThread) {
	//	WaitForSingleObject(m_hThread, INFINITE);
	//	CloseHandle(m_hThread);
	//	m_hThread = nullptr;
	//}

}

bool FilterCommClient::SendCommand(
	FILTER_COMMAND cmd,
	ULONG* pResult = nullptr,
	wchar_t* pRequstMsg = nullptr,
	wchar_t* pReplyMsg = nullptr
) {

	if (m_hPort == INVALID_HANDLE_VALUE) {
		return false;
	}

	HRESULT hr;
	DWORD retuReplySize = 0;
	KERNEL_REPLY reply = { 0 };
	USER_REQUEST request = { 0 };


	request.Header.MessageId = 0;
	request.Command = cmd;
	if (pRequstMsg) {
		wcscpy_s(request.Message, 256, pRequstMsg);
	}	

	hr = FilterSendMessage(m_hPort,
		&request,
		sizeof(USER_REQUEST),
		&reply,
		sizeof(KERNEL_REPLY),
		&retuReplySize);
	if (hr!=S_OK) {
		printf("FilterSendMessage failed: hr=0x%08lx\n", hr);
		return false;
	}
	printf("FilterSendMessage success!\n");
	printf("Returned reply size: %lu\n", retuReplySize);

	if (retuReplySize < sizeof(KERNEL_REPLY)) {
		printf("Reply buffer too small\n");
		return false;
	}

	if (!NT_SUCCESS(reply.Status)) {
		printf("Command failed, Status=0x%08lx, Message=%ws\n",reply.Status, reply.Message);
		return false;
	}

	if (pResult)
		*pResult = reply.Result;
	if (pReplyMsg)
		wcscpy_s(pReplyMsg, 256, reply.Message);

	return true;
}

bool FilterCommClient::IsConnected() const
{
	return (m_hPort != INVALID_HANDLE_VALUE) && m_bRunning;
}

void FilterCommClient::ReceiveThread()
{
	printf("[ReceiveThread] Started\n");

	while (m_bRunning) {
		KERNEL_MESSAGE kernelMsg = { 0 };
		DWORD bufferSize = sizeof(KERNEL_MESSAGE);

		// 阻塞等待内核发送消息（当端口被关闭时会立即返回错误）
		HRESULT hr = FilterGetMessage(m_hPort,
			(PFILTER_MESSAGE_HEADER)&kernelMsg,
			bufferSize,
			nullptr);
		if (hr==S_OK)
		{
			// 成功接收到内核消息，打印内容
			printf("[ReceiveThread] Received message from kernel:\n");
			printf("  MessageType: %lu\n", kernelMsg.MessageType);
			printf("  ProcessId:   %lu\n", kernelMsg.ProcessId);
			printf("  FileName:    %ws\n", kernelMsg.FileName);
		}
		else {
			// 发生错误（包括端口被关闭），若循环标志仍为 true 则打印错误
			if (m_bRunning) {
				printf("[ReceiveThread] FilterGetMessage failed, hr=0x%08lx\n", hr);
			}
			break;
		}
	}

	printf("[ReceiveThread] Exited\n");
}