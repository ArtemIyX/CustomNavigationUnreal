// Created by Stalker7274

#include "Runtime/CustomNavigationWorkerThread.h"
#include "Runtime/CustomNavigationWork.h"

thread_local const FCustomNavWorkerThread* FCustomNavWorkerThread::CurrentWorker = nullptr;

FCustomNavWorkerThread::FCustomNavWorkerThread(ICustomNavWork& InWork)
	: Work(InWork)
{
}

FCustomNavWorkerThread::~FCustomNavWorkerThread()
{
	Stop();
	Join();
}

bool FCustomNavWorkerThread::Start(const TCHAR* Name, const EThreadPriority Priority)
{
	check(!Thread.IsValid());
	Thread.Reset(FRunnableThread::Create(this, Name, StackSize, Priority));
	return Thread.IsValid();
}

void FCustomNavWorkerThread::Wake()
{
	WakeEvent->Trigger();
}

void FCustomNavWorkerThread::Join()
{
	if (Thread.IsValid())
	{
		Thread->WaitForCompletion();
		Thread.Reset();
	}
}

bool FCustomNavWorkerThread::IsNavigationWorkerThread()
{
	return FCustomNavWorkerThread::CurrentWorker != nullptr;
}

uint32 FCustomNavWorkerThread::Run()
{
	FCustomNavWorkerThread::CurrentWorker = this;
	while (!bIsStopRequested.load())
	{
		if (!Work.RunNext())
		{
			WakeEvent->Wait();
		}
	}
	FCustomNavWorkerThread::CurrentWorker = nullptr;
	return 0;
}

void FCustomNavWorkerThread::Stop()
{
	bIsStopRequested.store(true);
	WakeEvent->Trigger();
}
