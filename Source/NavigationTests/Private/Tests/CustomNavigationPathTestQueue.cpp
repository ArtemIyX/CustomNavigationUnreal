// Created by Stalker7274

#include "Tests/CustomNavigationPathTestQueue.h"

void FCustomNavPathTestQueue::Add(TUniqueFunction<void()>&& Work)
{
	Workers.Add(MoveTemp(Work));
}

void FCustomNavPathTestQueue::RunWorkers()
{
	while (Workers.Num() > 0)
	{
		TUniqueFunction<void()> Work = MoveTemp(Workers[0]);
		Workers.RemoveAt(0);
		Work();
	}
}
