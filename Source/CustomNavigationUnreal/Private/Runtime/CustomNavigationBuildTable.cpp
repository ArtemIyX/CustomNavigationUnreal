// Created by Stalker7274

#include "Runtime/CustomNavigationBuildTable.h"

FCustomNavBuildTable::FCustomNavBuildTable(const int32 InMaxRequests)
	: MaxRequests(InMaxRequests)
{
}

void FCustomNavBuildTable::Add(const FRequestId Id, const FCustomNavBuildRecord& Record)
{
	check(!IsFull() && !Records.Contains(Id));
	Records.Add(Id, Record);
}

void FCustomNavBuildTable::Finish(
	const FRequestId Id, const ECustomNavBuildStatus Status, const FCustomNavDiagnostics& Diagnostics)
{
	FCustomNavBuildRecord& Record = Records.FindChecked(Id);
	check(!Record.bIsFinished);
	Record.bIsFinished = true;
	Record.Status = Status;
	Record.Diagnostics = Diagnostics;
}

FCustomNavBuildRecord FCustomNavBuildTable::Take(const FRequestId Id)
{
	FCustomNavBuildRecord Record;
	const bool bIsRemoved = Records.RemoveAndCopyValue(Id, Record);
	check(bIsRemoved && Record.bIsFinished);
	return Record;
}
