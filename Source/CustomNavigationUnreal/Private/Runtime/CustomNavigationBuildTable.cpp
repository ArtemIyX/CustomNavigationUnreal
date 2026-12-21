// Created by Stalker7274

#include "Runtime/CustomNavigationBuildTable.h"

FCustomNavBuildTable::FCustomNavBuildTable(const int32 InMaxRequests)
	: MaxRequests(InMaxRequests)
{
}

void FCustomNavBuildTable::Add(const FRequestId Id, const FCustomNavBuildRecord& Record)
{
	check(!Records.Contains(Id));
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

void FCustomNavBuildTable::Finish(const FRequestId Id, const ECustomNavBuildStatus Status,
	const FCustomNavDiagnostics& Diagnostics, const FRevision Revision)
{
	Finish(Id, Status, Diagnostics);
	Records.FindChecked(Id).Revision = Revision;
}

FCustomNavBuildRecord FCustomNavBuildTable::Take(const FRequestId Id)
{
	FCustomNavBuildRecord Record = MoveTemp(Records.FindChecked(Id));
	check(Record.bIsFinished);
	Records.Remove(Id);
	return Record;
}
