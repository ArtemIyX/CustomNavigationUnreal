// Created by Stalker7274

#include "Tests/CustomNavigationPathTestLauncher.h"
#include "Tests/CustomNavigationPathTestQueue.h"

void FCustomNavPathTestLauncher::operator()(TUniqueFunction<void()>&& Work) const
{
	Queue->Add(MoveTemp(Work));
}
