// Created by Stalker7274

#include "Runtime/CustomNavigationWorkerThread.h"
#include "Runtime/CustomNavigationWork.h"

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

uint32 FCustomNavWorkerThread::Run()
{
	while (!bIsStopRequested.load())
	{
		if (!Work.RunNext())
		{
			WakeEvent->Wait();
		}
	}
	return 0;
}

void FCustomNavWorkerThread::Stop()
{
	bIsStopRequested.store(true);
	WakeEvent->Trigger();
}
